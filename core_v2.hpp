// MediaMerge - Author: Paymaan Jafari
#pragma once
#include <atomic>
#include <functional>
#include <string>
#include <vector>
#define MM_VERSION "MediaMerge v2 (built " __DATE__ ")"
struct Options { std::vector<std::string> sources; std::string dest; bool all=false, dry=false; };
using Log = std::function<void(const std::string&)>;
using Progress = std::function<void(double, const std::string&)>; // fraction < 0: unknown
// returns number of errors, -1 if refused or cancelled
int run(const Options&, Log, Progress, std::atomic<bool>& cancel);
