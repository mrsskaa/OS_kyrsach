#include "graph.h"
#include <cstddef>
#include <fstream>
#include <sstream>
#include <vector>
#include <stdexcept>

static std::string trim(const std::string& s) {
    auto first = s.find_first_not_of(" \t\r");
    if (first == std::string::npos) return "";
    return s.substr(first, s.find_last_not_of(" \t\r") - first + 1);
}

static bool validName(const std::string& s) {
    return !s.empty() && s.find_first_of(" \t,[]=") == std::string::npos;
}

static void checkConnected(const Graph& graph) {
    std::map<std::string, std::set<std::string>> neighbors;
    for (const auto& [name, job] : graph) {
        for (const auto& dep : job.dependencies) {
            if (!graph.count(dep)) throw std::runtime_error("unknown job: " + dep);
            neighbors[name].insert(dep);
            neighbors[dep].insert(name);
        }
    }
    std::set<std::string> seen, pending{graph.begin()->first};
    while (!pending.empty()) {
        std::string name = *pending.begin();
        pending.erase(name);
        if (!seen.insert(name).second) continue;
        pending.insert(neighbors[name].begin(), neighbors[name].end());
    }
    if (seen.size() != graph.size()) throw std::runtime_error("disconnected graph");
}

static void checkOrder(const Graph& graph) {
    std::map<std::string, std::size_t> degree;
    std::map<std::string, std::vector<std::string>> next;
    std::vector<std::string> ready;
    for (const auto& [name, job] : graph) {
        degree[name] = job.dependencies.size();
        if (degree[name] == 0) ready.push_back(name);
        for (const auto& dep : job.dependencies) next[dep].push_back(name);
    }
    if (ready.empty()) throw std::runtime_error("cycle: no start job");
    if (next.size() == graph.size()) throw std::runtime_error("cycle: no finish job");
    std::size_t count = 0;
    while (!ready.empty()) {
        std::string name = ready.back();
        ready.pop_back();
        ++count;
        for (const auto& child : next[name])
            if (--degree[child] == 0) ready.push_back(child);
    }
    if (count != graph.size()) throw std::runtime_error("cycle in dependencies");
}

Graph readGraph(const std::string& path) {
    std::ifstream input(path);
    if (!input) throw std::runtime_error("cannot open " + path);
    Graph graph;
    std::map<std::string, std::set<std::string>> barriers;
    std::string line, section;
    std::set<std::string> keys;
    int number = 0;
    while (std::getline(input, line)) {
        ++number;
        line = trim(line);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        std::string error = "invalid INI line " + std::to_string(number);
        if (line[0] == '[' && line.back() == ']') {
            section = trim(line.substr(1, line.size() - 2));
            if (section.compare(0, 8, "barrier ") == 0) {
                std::string name = trim(section.substr(8));
                if (!validName(name) || !barriers.try_emplace(name).second)
                    throw std::runtime_error(error);
                section.clear();
            } else if (!validName(section) || !graph.try_emplace(section).second) {
                throw std::runtime_error(error);
            }
            keys.clear();
            continue;
        }
        auto pos = line.find('=');
        if (section.empty() || pos == std::string::npos) throw std::runtime_error(error);
        std::string key = trim(line.substr(0, pos));
        std::string value = trim(line.substr(pos + 1));
        if (!keys.insert(key).second || value.empty()) throw std::runtime_error(error);
        Job& job = graph.at(section);
        if (key == "command") job.command = value;
        else if (key == "barrier") job.barrier = value;
        else if (key == "depends") {
            if (value.back() == ',') throw std::runtime_error(error);
            std::istringstream list(value);
            std::string dep;
            while (std::getline(list, dep, ',')) {
                dep = trim(dep);
                if (!validName(dep)) throw std::runtime_error(error);
                job.dependencies.insert(dep);
            }
        } else throw std::runtime_error(error);
    }
    if (input.bad())
        throw std::runtime_error("cannot read " + path);
    if (graph.empty())
        throw std::runtime_error("empty graph");
    for (const auto& [name, job] : graph) {
        if (job.command.empty())
            throw std::runtime_error("missing command: " + name);
        if (job.barrier.empty())
            continue;
        if (!barriers.count(job.barrier))
            throw std::runtime_error("unknown barrier: " + job.barrier);
        barriers.at(job.barrier).insert(name);
    }
    checkConnected(graph);
    for (auto& entry : graph) {
        auto& deps = entry.second.dependencies;
        const auto original = deps;
        for (const auto& dep : original) {
            const std::string& group = graph.at(dep).barrier;
            if (group.empty())
                continue;
            const auto& members = barriers.at(group);
            deps.insert(members.begin(), members.end());
        }
    }
    checkOrder(graph);
    return graph;
}
