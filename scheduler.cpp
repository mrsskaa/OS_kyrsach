#include "graph.h"
#include <cerrno>
#include <csignal>
#include <cstddef>
#include <cstdio>
#include <iostream>
#include <stdexcept>
#include <system_error>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

struct Process {
    pid_t pid;
    const std::string* name;
};

static pid_t startJob(const std::string& command) {
    pid_t pid = fork();
    if (pid < 0) throw std::system_error(errno, std::generic_category(), "fork");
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

static const std::string& removeFinished(std::vector<Process>& running, pid_t pid) {
    for (auto it = running.begin(); it != running.end(); ++it) {
        if (it->pid == pid) {
            const std::string& name = *it->name;
            running.erase(it);
            return name;
        }
    }
    throw std::runtime_error("unknown process");
}

static void stopGroup(pid_t pid) {
    if (kill(-pid, SIGKILL) == -1 && errno != ESRCH) perror("kill group");
}

static void stopAll(const std::vector<Process>& running) {
    for (const auto& proc : running) stopGroup(proc.pid);
    for (const auto& proc : running) {
        int status;
        if (waitFor(proc.pid, status) == -1) perror("waitpid");
        else std::cout << "STOP " << *proc.name << " pid=" << proc.pid << std::endl;
    }
}

void run(const Graph& graph, int limit) {
    std::vector<Process> running;
    running.reserve(graph.size());
    std::set<std::string> started, done;
    try {
        while (done.size() < graph.size()) {
            for (const auto& [name, job] : graph) {
                if (running.size() >= static_cast<std::size_t>(limit)) break;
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
                    throw std::system_error(error, std::generic_category(), "setpgid");
                }
                std::cout << "START " << name << " pid=" << pid << std::endl;
            }
            if (running.empty()) throw std::runtime_error("no ready jobs");
            int status;
            pid_t pid = waitFor(-1, status);
            if (pid < 0) throw std::system_error(errno, std::generic_category(), "waitpid");
            const std::string& name = removeFinished(running, pid);
            if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
                stopGroup(pid);
                std::cout << "FAIL " << name << " pid=" << pid;
                if (WIFEXITED(status)) std::cout << " exit=" << WEXITSTATUS(status);
                else if (WIFSIGNALED(status)) std::cout << " signal=" << WTERMSIG(status);
                std::cout << std::endl;
                throw std::runtime_error("job failed: " + name);
            }
            done.insert(name);
            std::cout << "DONE " << name << " pid=" << pid << std::endl;
        }
    } catch (...) {
        stopAll(running);
        throw;
    }
}
