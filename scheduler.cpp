#include "graph.h"
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <iostream>
#include <stdexcept>
#include <system_error>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

using namespace std;

struct Process {
    pid_t pid;
    const string* name;
};

static pid_t startJob(const string& command) {
    pid_t pid = fork();
    if (pid < 0) throw system_error(errno, generic_category(), "fork");
    if (pid == 0) {
        if (setpgid(0, 0) == -1) {
            perror("setpgid");
            _exit(126);
        }
        execl("/bin/sh", "sh", "-c", command.c_str(), (char*)nullptr);
        perror("execl");
        _exit(127);
    }
    return pid;
}

static pid_t waitFor(pid_t pid, int& status) {
    pid_t result;
    do {
        result = waitpid(pid, &status, 0);
    } while (result == -1 && errno == EINTR);
    return result;
}

static const string& removeFinished(vector<Process>& running, pid_t pid) {
    for (auto it = running.begin(); it != running.end(); ++it) {
        if (it->pid == pid) {
            const string& name = *it->name;
            running.erase(it);
            return name;
        }
    }
    throw runtime_error("unknown process");
}

static void stopGroup(pid_t pid) {
    if (kill(-pid, SIGKILL) == -1 && errno != ESRCH) perror("kill group");
}

static void stopAll(const vector<Process>& running) {
    for (const auto& proc : running) stopGroup(proc.pid);
    for (const auto& proc : running) {
        int status;
        if (waitFor(proc.pid, status) == -1) perror("waitpid");
        else cout << "STOP " << *proc.name << " pid=" << proc.pid << endl;
    }
}

void run(const Graph& graph, int limit) {
    vector<Process> running;
    running.reserve(graph.size());
    set<string> started, done;
    try {
        while (done.size() < graph.size()) {
            for (const auto& [name, job] : graph) {
                if (running.size() >= static_cast<size_t>(limit)) break;
                if (started.count(name)) continue;
                bool ready = true;
                for (const auto& dep : job.dependencies)
                    if (!done.count(dep)) ready = false;
                if (!ready) continue;
                started.insert(name);
                pid_t pid = startJob(job.command);
                running.push_back({pid, &name});
                if (setpgid(pid, pid) == -1 && errno != EACCES && errno != ESRCH) {
                    int error = errno;
                    if (kill(pid, SIGKILL) == -1 && errno != ESRCH) perror("kill");
                    throw system_error(error, generic_category(), "setpgid");
                }
                cout << "START " << name << " pid=" << pid << endl;
            }
            if (running.empty()) throw runtime_error("no ready jobs");
            int status;
            pid_t pid = waitFor(-1, status);
            if (pid < 0) throw system_error(errno, generic_category(), "waitpid");
            const string& name = removeFinished(running, pid);
            if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
                stopGroup(pid);
                cout << "FAIL " << name << " pid=" << pid;
                if (WIFEXITED(status)) cout << " exit=" << WEXITSTATUS(status);
                else if (WIFSIGNALED(status)) cout << " signal=" << WTERMSIG(status);
                cout << endl;
                throw runtime_error("job failed: " + name);
            }
            done.insert(name);
            cout << "DONE " << name << " pid=" << pid << endl;
        }
    } catch (...) {
        stopAll(running);
        throw;
    }
}
