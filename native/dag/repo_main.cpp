// Linux adapter for a stationary, explicitly staged C++ source tree.
#include "source.hpp"
#include "merkle.hpp"
#include <algorithm>
#include <cerrno>
#include <dirent.h>
#include <fcntl.h>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <linux/openat2.h>
#include <memory>
#include <set>
#include <sstream>
#include <stdexcept>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace {
using Paths = std::set<std::string>;
using Hashes = std::vector<std::optional<std::string>>;

struct Descriptor {
    int fd;
    explicit Descriptor(int value) : fd(value) {
        if (fd < 0) throw std::runtime_error("open failed");
    }
    Descriptor(const Descriptor&) = delete;
    ~Descriptor() { if (fd >= 0) close(fd); }
};

int beneath(int root, const std::string& path, unsigned flags) {
    open_how how{};
    how.flags = flags | O_CLOEXEC | O_NOFOLLOW;
    how.resolve = RESOLVE_BENEATH | RESOLVE_NO_SYMLINKS | RESOLVE_NO_XDEV;
    return static_cast<int>(syscall(SYS_openat2, root, path.c_str(), &how, sizeof how));
}

struct stat metadata(int fd) {
    struct stat info{};
    if (fstat(fd, &info)) throw std::runtime_error("stat failed");
    return info;
}

void validate(std::string_view path) {
    if (path.find_first_of("\\:") != path.npos ||
        std::ranges::any_of(path, [](unsigned char c) { return c < 32 || c == 127; }))
        throw std::runtime_error("invalid path");
}

std::string relative_source(std::string path) {
    std::ranges::replace(path, '\\', '/');
    validate(path);
    std::filesystem::path p(path);
    if (p.is_absolute() || !p.has_filename() || std::ranges::find(p, "..") != p.end())
        throw std::runtime_error("invalid path");
    return p.lexically_normal().generic_string();
}

// Identical extension partition to fs/source-extensions.ts. A mixed analyzed
// set cannot be represented by a C++-only digest.
bool source(const std::string& name) {
    static const Paths cpp{".c",".cc",".cpp",".cxx",".h",".hh",".hpp",".hxx"};
    static const Paths other{".cs",".js",".jsx",".mjs",".cjs",".ts",".tsx",".mts",".cts"};
    auto ext = std::filesystem::path(name).extension().string();
    for (auto& c : ext) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    if (other.contains(ext)) throw std::runtime_error("unsupported language");
    return cpp.contains(ext);
}

struct CloseDir { void operator()(DIR* d) const { closedir(d); } };

Paths discover(int root, const Paths& selected) {
    Paths files, ancestors;
    for (const auto& path : selected) {
        for (auto slash = path.find('/'); slash != path.npos; slash = path.find('/', slash + 1))
            ancestors.insert(path.substr(0, slash));
    }
    std::vector<std::string> pending{""};
    while (!pending.empty()) {
        auto prefix = std::move(pending.back());
        pending.pop_back();
        Descriptor fd(beneath(root, prefix.empty() ? "." : prefix, O_RDONLY | O_DIRECTORY));
        std::unique_ptr<DIR, CloseDir> dir(fdopendir(fd.fd));
        if (!dir) throw std::runtime_error("directory open failed");
        fd.fd = -1; // owned by DIR
        Paths children;
        for (;;) {
            errno = 0;
            auto entry = readdir(dir.get());
            if (!entry) {
                if (errno) throw std::runtime_error("directory read failed");
                break;
            }
            std::string name(entry->d_name);
            if (name != "." && name != "..") children.insert(name);
        }
        if (children.contains(".git")) {
            Descriptor marker(beneath(root, prefix + ".git", O_PATH));
            if (prefix.empty() || !S_ISDIR(metadata(marker.fd).st_mode))
                throw std::runtime_error("unsupported git policy");
            continue; // nested checkout
        }
        if (children.contains(".gitignore")) throw std::runtime_error("unsupported ignore policy");
        for (const auto& name : children) {
            if (name == "node_modules" || name == "dist" || name == ".anatomia") continue;
            const auto path = prefix + name;
            if (!selected.empty() && !ancestors.contains(path) && !selected.contains(path)) continue;
            Descriptor entry(beneath(root, path, O_PATH));
            const auto mode = metadata(entry.fd).st_mode;
            if (S_ISLNK(mode)) continue;
            if (S_ISDIR(mode)) {
                validate(name);
                pending.push_back(path + "/");
            } else if ((selected.empty() || selected.contains(path)) && source(name)) {
                validate(name);
                if (!S_ISREG(mode)) throw std::runtime_error("not regular");
                files.insert(path);
            }
        }
    }
    if (!selected.empty() && selected != files) throw std::runtime_error("missing or excluded file");
    return files;
}

std::string load(int root, const std::string& path) {
    Descriptor file(beneath(root, path, O_RDONLY | O_NONBLOCK | O_NOCTTY));
    const auto info = metadata(file.fd);
    if (!S_ISREG(info.st_mode) || info.st_nlink != 1 || !(info.st_mode & 0444))
        throw std::runtime_error("unsafe or unreadable file");
    std::string content;
    char buffer[16384];
    for (;;) {
        const auto n = read(file.fd, buffer, sizeof buffer);
        if (n == 0) break;
        if (n < 0) {
            if (errno == EINTR) continue;
            throw std::runtime_error("read failed");
        }
        content.append(buffer, n);
    }
    if (static_cast<off_t>(content.size()) != info.st_size)
        throw std::runtime_error("size changed");
    return content;
}

std::string report(int root, const Paths& paths) {
    Hashes hashes;
    std::ostringstream out;
    for (const auto& path : paths) {
        auto unit = anatomia::dag::anchor_unit(load(root, path), path);
        if (!unit) throw std::runtime_error("source rejected");
        Hashes ids;
        for (const auto& fn : *unit) ids.emplace_back(fn.anchors.id);
        auto hash = anatomia::dag::file_hash(ids);
        if (!hash) throw std::runtime_error("file digest failed");
        hashes.emplace_back(*hash);
        out << "file " << std::quoted(path) << ' ' << *hash << '\n';
        for (const auto& fn : *unit)
            out << "anchor " << fn.start_line << ' ' << std::quoted(fn.normalized.name)
                << ' ' << fn.anchors.id << '\n';
    }
    const auto hash = anatomia::dag::repo_hash(hashes);
    if (!hash) throw std::runtime_error("repo digest failed");
    return out.str() + "repo " + *hash + "\n";
}
}

int main(int argc, char** argv) try {
    Paths selected;
    if (argc >= 3 && std::string_view(argv[1]) == "--files") {
        for (int i = 2; i < argc; ++i) selected.insert(relative_source(argv[i]));
    } else if (argc != 2 || std::string_view(argv[1]) != "--tree") {
        throw std::runtime_error("usage: anatomia_repo --tree | --files relative-source...");
    }
    Descriptor root(open(".", O_DIRECTORY | O_CLOEXEC | O_PATH));
    std::cout << report(root.fd, discover(root.fd, selected));
    return std::cout ? 0 : 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
