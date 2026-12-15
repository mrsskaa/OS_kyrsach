#pragma once
#include <map>
#include <set>
#include <string>

struct Job {
    std::string command;
    std::string barrier;
    std::set<std::string> dependencies;
};

using Graph = std::map<std::string, Job>;
Graph readGraph(const std::string& path);
void run(const Graph& graph, int limit);
