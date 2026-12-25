// MediaMerge engine - Author: Paymaan Jafari. Sources are opened read-only.
#include "core_v2.hpp"
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <glib.h>
#include <map>
#include <set>
#include <sys/stat.h>
#include <unistd.h>
namespace fs = std::filesystem;
namespace {
struct File { fs::path abs, rel; size_t src; struct stat st; std::string hash; };
struct Dir { fs::path abs, rel; };
// Live status, sent at most four times a second.
struct Meter {
    using Clock = std::chrono::steady_clock;
    Progress cb; std::string phase, name; uintmax_t done = 0, total = 0; size_t i = 0, count = 0;
    Clock::time_point start = Clock::now(), last{};
    void begin(const std::string& p, uintmax_t t, size_t c) { phase = p; total = t; count = c; done = 0; i = 0; start = Clock::now(); last = {}; }
    void tick(uintmax_t n) {
        done += n;
        auto now = Clock::now();
        if (now - last < std::chrono::milliseconds(250)) return;
        last = now;
        double s = std::chrono::duration<double>(now - start).count();
        std::string m = phase + ": file " + std::to_string(i) + " of " + std::to_string(count)
            + ", " + std::to_string(done/1000000) + " of " + std::to_string(total/1000000) + " MB";
        if (s > 3 && done && total > done) {
            long eta = s * (total - done) / done;
            m += ", " + std::to_string(long(done/s/1000000)) + " MB/s, about "
               + std::to_string(eta/60) + " min " + std::to_string(eta%60) + " s left in this step";
        }
        cb(total ? std::min(1.0, double(done)/total) : -1, m + "\n" + name);
    }
};

bool isMedia(const fs::path& p) {
    static const std::set<std::string> ext = {"jpg","jpeg","jpe","png","gif","bmp","tif","tiff","webp","heic","heif","avif","jxl","svg","psd","raw","dng","cr2","cr3","nef","nrw","arw","srf","sr2","orf","rw2","raf","pef","srw",
        "mp4","m4v","mov","avi","mkv","webm","wmv","flv","mpg","mpeg","mts","m2ts","ts","3gp","3g2","vob","ogv","mxf","insv","insp"};
    std::string e = p.extension().string();
    if (!e.empty()) e.erase(0,1);
    for (char& c : e) c = g_ascii_tolower(c);
    return ext.count(e);
}
bool inside(const fs::path& child, const fs::path& parent) {
    auto r = child.lexically_relative(parent);
    return !r.empty() && *r.begin() != "..";
}
// Hash a file; if out >= 0, copy it there at the same time.
std::string hashFd(const fs::path& p, int out, std::atomic<bool>& cancel, Meter& meter) {
    int fd = open(p.c_str(), O_RDONLY | O_NOATIME);
    if (fd < 0) fd = open(p.c_str(), O_RDONLY);
    if (fd < 0) return "";
    GChecksum* c = g_checksum_new(G_CHECKSUM_SHA256);
    std::vector<unsigned char> buf(1<<20);
    ssize_t n = 0; bool ok = true;
    while (ok && !cancel && (n = read(fd, buf.data(), buf.size())) > 0) {
        g_checksum_update(c, buf.data(), n);
        meter.tick(n);
        for (ssize_t off = 0; out >= 0 && off < n;) {
            ssize_t w = write(out, buf.data()+off, n-off);
            if (w <= 0) { ok = false; break; }
            off += w;
        }
    }
    std::string h = (ok && n == 0 && !cancel) ? g_checksum_get_string(c) : "";
    g_checksum_free(c); close(fd);
    return h;
}
void setTimes(const fs::path& to, const struct stat& st) {
    timespec t[2] = {st.st_atim, st.st_mtim};
    if (utimensat(AT_FDCWD, to.c_str(), t, 0)) throw std::runtime_error("cannot set time: " + to.string());
}
}

int run(const Options& o, Log log, Progress progress, std::atomic<bool>& cancel) try {
    if (o.sources.empty() || o.dest.empty()) { log("Choose at least one source and a destination."); return -1; }
    fs::path dest = fs::weakly_canonical(fs::absolute(o.dest));
    if (!dest.has_filename()) dest = dest.parent_path();
    std::vector<fs::path> roots;
    for (auto& s : o.sources) {
        if (!fs::is_directory(s)) { log("Not a folder: " + s); return -1; }
        fs::path r = fs::canonical(s);
        if (dest == r || inside(dest, r) || inside(r, dest)) { log("Refused: destination and source overlap: " + s); return -1; }
        roots.push_back(r);
    }
    if (fs::exists(dest) && (!fs::is_directory(dest) || !fs::is_empty(dest))) { log("Refused: destination must be new or empty."); return -1; }

    int errors = 0;
    Meter meter{progress}; size_t found = 0;
    std::vector<File> files; std::vector<Dir> dirs; std::string report = MM_VERSION "\nAuthor: Paymaan Jafari\n\n";
    auto note = [&](const std::string& m) { report += m + "\n"; log(m); };
    for (size_t i = 0; i < roots.size(); ++i) {
        log("Scanning " + roots[i].string());
        std::vector<fs::path> stack = {roots[i]};
        while (!stack.empty() && !cancel) {
            fs::path d = stack.back(); stack.pop_back();
            dirs.push_back({d, d.lexically_relative(roots[i])});
            std::error_code ec;
            for (fs::directory_iterator it(d, ec), end; !ec && it != end; it.increment(ec)) {
                File f{it->path(), it->path().lexically_relative(roots[i]), i, {}, ""};
                if (lstat(f.abs.c_str(), &f.st)) { ++errors; note("ERROR cannot stat " + f.abs.string()); }
                else if (S_ISDIR(f.st.st_mode)) stack.push_back(f.abs);
                else if (!S_ISREG(f.st.st_mode)) note("Skipped link/special: " + f.abs.string());
                else if (o.all || isMedia(f.abs)) files.push_back(f);
                if (++found % 100 == 0) { meter.name = d.string(); auto now = Meter::Clock::now(); if (now - meter.last > std::chrono::milliseconds(250)) { meter.last = now; progress(-1, "Scanning: " + std::to_string(found) + " items seen\n" + meter.name); } }
            }
            if (ec) { ++errors; note("ERROR reading " + d.string() + ": " + ec.message()); }
        }
    }
    // Priority: source order, then oldest modification time, then shortest path.
    std::sort(files.begin(), files.end(), [](const File& a, const File& b) {
        if (a.src != b.src) return a.src < b.src;
        if (a.st.st_mtim.tv_sec != b.st.st_mtim.tv_sec) return a.st.st_mtim.tv_sec < b.st.st_mtim.tv_sec;
        if (a.rel.native().size() != b.rel.native().size()) return a.rel.native().size() < b.rel.native().size();
        return a.rel < b.rel;
    });
    std::map<off_t,int> sizes;
    for (auto& f : files) sizes[f.st.st_size]++;
    std::map<std::string, fs::path> seen; std::set<fs::path> taken;
    std::vector<std::pair<File*, fs::path>> plan;
    uintmax_t need = 0; size_t dups = 0, n = 0;
    uintmax_t toRead = 0; size_t toCheck = 0;
    for (auto& f : files) if (sizes[f.st.st_size] > 1) { toRead += f.st.st_size; ++toCheck; }
    meter.begin("Comparing", toRead, toCheck);
    // A folder path must never be taken by a file.
    for (auto& d : dirs) taken.insert(d.rel);
    for (auto& f : files) {
        if (cancel) return -1;
        if (sizes[f.st.st_size] > 1) {
            ++meter.i; meter.name = f.abs.string(); meter.tick(0);
            f.hash = hashFd(f.abs, -1, cancel, meter);
            if (f.hash.empty()) { if (cancel) return -1; ++errors; note("ERROR cannot read " + f.abs.string()); continue; }
            auto [it, fresh] = seen.emplace(f.hash, f.abs);
            if (!fresh) { ++dups; report += "Duplicate: " + f.abs.string() + "  =  " + it->second.string() + "\n"; continue; }
        }
        fs::path to = f.rel;
        for (int k = 1; !taken.insert(to).second; ++k)
            to = fs::path("_conflicts") / ("source" + std::to_string(f.src+1) + (k > 1 ? "_" + std::to_string(k) : "")) / f.rel;
        if (to != f.rel) note("Same name, different content: " + f.abs.string() + " -> " + to.string());
        plan.push_back({&f, to}); need += f.st.st_size;
    }
    note("Found " + std::to_string(files.size()) + " files: " + std::to_string(plan.size()) + " unique, " + std::to_string(dups) + " duplicates, " + std::to_string(need/1000000) + " MB to copy.");
    if (o.dry) { log("Preview only. Nothing was written."); progress(1, "Preview finished"); return errors; }

    fs::path probe = dest;
    while (!fs::exists(probe)) probe = probe.parent_path();
    if (fs::space(probe).available < need) { log("Refused: not enough free space."); return -1; }
    fs::create_directories(dest);
    for (auto& d : dirs) fs::create_directories(dest / d.rel);
    n = 0;
    meter.begin("Copying and verifying", need * 2, plan.size());
    for (auto& [f, rel] : plan) {
        if (cancel) break;
        fs::path to = dest / rel;
        fs::create_directories(to.parent_path());
        int out = open(to.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
        if (out < 0) { ++errors; note("ERROR cannot create " + to.string() + ": " + strerror(errno)); continue; }
        std::string h = (++meter.i, meter.name = f->abs.string(), meter.tick(0), hashFd(f->abs, out, cancel, meter));
        bool ok = !h.empty() && fsync(out) == 0;
        fchmod(out, f->st.st_mode & 0777);
        ok = close(out) == 0 && ok;
        ok = ok && (f->hash.empty() || h == f->hash) && hashFd(to, -1, cancel, meter) == h;
        if (!ok) { fs::remove(to); if (!cancel) { ++errors; note("ERROR copy failed: " + f->abs.string()); } continue; }
        try { setTimes(to, f->st); } catch (std::exception& e) { ++errors; note(e.what()); }
        ++n;
    }
    // Folder times last, deepest first; the first source wins.
    std::map<fs::path, fs::path> times;
    for (auto& d : dirs) times.emplace(d.rel == "." ? dest : dest / d.rel, d.abs);
    for (auto it = times.rbegin(); it != times.rend(); ++it) {
        struct stat st;
        if (!stat(it->second.c_str(), &st)) try { setTimes(it->first, st); } catch (std::exception& e) { ++errors; note(e.what()); }
    }
    if (cancel) { log("Cancelled. The destination is incomplete."); return -1; }
    note("Copied and verified " + std::to_string(n) + " files. Errors: " + std::to_string(errors));
    std::string rp = dest.string() + ".report_v2_" + std::to_string(time(nullptr)) + ".txt";
    std::ofstream(rp) << report;
    log("Report: " + rp);
    progress(1, "Finished");
    return errors;
} catch (std::exception& e) { log(std::string("ERROR: ") + e.what()); return -1; }
