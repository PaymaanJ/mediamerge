// MediaMerge CLI - Author: Paymaan Jafari
#include "core_v2.hpp"
#include <iostream>
#include <unistd.h>
int main(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--version") { std::cout << MM_VERSION "\n"; return 0; }
        else if (a == "--dry-run") o.dry = true;
        else if (a == "--all") o.all = true;
        else if (a == "-o" && i+1 < argc) o.dest = argv[++i];
        else if (a[0] == '-') { o.sources.clear(); break; }
        else o.sources.push_back(a);
    }
    if (o.sources.empty() || o.dest.empty()) {
        std::cerr << MM_VERSION "\nUsage: mediamerge_v2 [--dry-run] [--all] SOURCE... -o DEST\n";
        return 2;
    }
    std::atomic<bool> cancel{false};
    bool tty = isatty(2);
    int r = run(o, [tty](const std::string& m){ if (tty) std::cerr << "\r\033[K"; std::cout << m << std::endl; },
        [tty](double, const std::string& m){ if (tty) std::cerr << "\r\033[K" << m.substr(0, m.find('\n')) << std::flush; }, cancel);
    if (tty) std::cerr << "\r\033[K";
    return r == 0 ? 0 : 1;
}
