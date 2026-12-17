// Linux adapter for a stationary, explicitly staged C++ source tree.
#include "source.hpp"
#ifdef ANATOMIA_TS_REPO
#include "typescript.hpp"
#endif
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

// Keep the two experimental adapters separate. Never silently hash a mixed set.
bool source(const std::string& name) {
    static const Paths cpp{".c",".cc",".cpp",".cxx",".h",".hh",".hpp",".hxx"};
    static const Paths other{".cs",".js",".jsx",".mjs",".cjs",".ts",".tsx",".mts",".cts"};
    auto ext = std::filesystem::path(name).extension().string();
    for (auto& c : ext) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
#ifdef ANATOMIA_TS_REPO
#ifdef ANATOMIA_TSX
    if (ext == ".tsx" || ext == ".jsx") return true;
#endif
    if (ext == ".ts") {
        auto suffix = name.substr(name.size() > 5 ? name.size() - 5 : 0);
        for (auto& c : suffix) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        return suffix != ".d.ts";
    }
    if (cpp.contains(ext)) throw std::runtime_error("unsupported language");
#else
    if (cpp.contains(ext)) return true;
#endif
    if (other.contains(ext)) throw std::runtime_error("unsupported language");
    return false;
}

std::string load(int root, const std::string& path);

// Consume a successful git ls-files -z stream, terminated by one additional
// NUL from the trusted caller. EOF alone could mean a failed producer.
struct Ignore {
    Paths files, dirs;
};

Ignore read_ignore() {
    Ignore result;
    std::string entry;
    constexpr std::size_t limit = 64 * 1024 * 1024;
    for (std::size_t count = 0; count <= limit; ++count) {
        char c;
        if (!std::cin.get(c)) break;
        if (c) {
            entry += c;
            continue;
        }
        if (entry.empty()) {
            if (std::cin.peek() != EOF || std::cin.bad()) break;
            return result;
        }
        const bool dir = entry.back() == '/';
        if (dir) entry.pop_back();
        if (entry.empty() || entry == "." || relative_source(entry) != entry)
            throw std::runtime_error("invalid git path");
        (dir ? result.dirs : result.files).insert(entry);
        entry.clear();
    }
    throw std::runtime_error("incomplete or oversized git stream");
}

// Classify the marker text only. Never resolve its target, including when
// the linked worktree's administration directory lives outside this root.
bool prune_checkout(int root, const std::string& prefix, bool git) {
    const auto path = prefix + ".git";
    Descriptor marker(beneath(root, path, O_PATH));
    const auto info = metadata(marker.fd);
    if (S_ISDIR(info.st_mode) && (git || !prefix.empty())) return !prefix.empty();
    if (!git || !S_ISREG(info.st_mode) || info.st_size > 65536)
        throw std::runtime_error("unsupported git policy");
    auto text = load(root, path);
    if (text.ends_with('\n')) text.pop_back();
    if (text.ends_with('\r')) text.pop_back();
    if (!text.starts_with("gitdir: ") || text.find_first_of("\n\r\0", 0, 3) != text.npos)
        throw std::runtime_error("invalid git marker");
    std::ranges::replace(text, '\\', '/');
    if (text.contains("/worktrees/") && !text.ends_with('/')) return !prefix.empty();
    if (!prefix.empty() && text.contains("/modules/") && !text.ends_with('/')) return false;
    throw std::runtime_error("unknown git marker");
}

struct CloseDir { void operator()(DIR* d) const { closedir(d); } };

Paths discover(int root, const Paths& selected, const Ignore* ignore,
               std::vector<std::string>* walk_order = nullptr) {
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
            if (prune_checkout(root, prefix, ignore != nullptr)) continue;
        } else if (ignore && prefix.empty()) {
            throw std::runtime_error("missing git root");
        }
        if (children.contains(".gitignore")) {
            if (!ignore) throw std::runtime_error("unsupported ignore policy");
            Descriptor policy(beneath(root, prefix + ".gitignore", O_PATH));
            auto info = metadata(policy.fd);
            if (!S_ISREG(info.st_mode) || info.st_nlink != 1 || !(info.st_mode & 0444))
                throw std::runtime_error("unsafe ignore file");
        }
        for (const auto& name : children) {
            if (name == ".git" || name == "node_modules" || name == "dist" || name == ".anatomia") continue;
            const auto path = prefix + name;
            if (!selected.empty() && !ancestors.contains(path) && !selected.contains(path)) continue;
            Descriptor entry(beneath(root, path, O_PATH));
            const auto mode = metadata(entry.fd).st_mode;
            if (S_ISLNK(mode)) continue;
            if (S_ISDIR(mode)) {
                validate(name);
                if (ignore && ignore->dirs.contains(path)) continue;
                pending.push_back(path + "/");
            } else if ((!ignore || !ignore->files.contains(path)) &&
                       (selected.empty() || selected.contains(path)) && source(name)) {
                validate(name);
                if (!S_ISREG(mode)) throw std::runtime_error("not regular");
                files.insert(path);
                if (walk_order) walk_order->push_back(path);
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

#ifdef ANATOMIA_TS_REPO
std::string hierarchy(int root, const char* owner = nullptr, const char* method = nullptr) {
    // TypeRegistry sees the original walk order. The Merkle report separately
    // sorts paths, which would reorder same-name definitions across directories.
    std::vector<std::string> paths;
    discover(root, {}, nullptr, &paths);
    anatomia::dag::TypeScriptRegistry registry;
    std::ostringstream out;
    for (const auto& path : paths) {
        auto file = anatomia::dag::typescript_file(load(root, path), path);
        if (!file) throw std::runtime_error("source rejected");
        if (owner) registry.add(*file);
        else {
            for (const auto& decl : file->classes) {
                out << std::quoted(path) << ' ' << decl.name;
                for (const auto& base : decl.bases) out << ' ' << base;
                out << '\n';
            }
        }
    }
    if (owner) {
        for (const auto& id : registry.resolve_method(owner, method)) out << id << '\n';
    }
    return out.str();
}
#endif

std::string report(int root, const Paths& paths) {
    Hashes hashes;
    std::ostringstream out;
    for (const auto& path : paths) {
#ifdef ANATOMIA_TS_REPO
        auto unit = anatomia::dag::typescript_unit(load(root, path), path);
#else
        auto unit = anatomia::dag::anchor_unit(load(root, path), path);
#endif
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
    const std::string_view command = argc > 1 ? argv[1] : "";
#ifdef ANATOMIA_TS_REPO
    if ((command == "--bases" && argc == 2) ||
        (command == "--resolve-method" && argc == 4 && *argv[2] && *argv[3])) {
        Descriptor root(open(".", O_DIRECTORY | O_CLOEXEC | O_PATH));
        std::cout << (argc == 4 ? hierarchy(root.fd, argv[2], argv[3]) : hierarchy(root.fd));
        return std::cout ? 0 : 1;
    }
#endif
    if (argc >= 3 && (command == "--files" || command == "--git-files")) {
        for (int i = 2; i < argc; ++i) selected.insert(relative_source(argv[i]));
    } else if (argc != 2 || (command != "--tree" && command != "--git-tree")) {
#ifdef ANATOMIA_TS_REPO
        throw std::runtime_error("usage: anatomia_ts_repo --bases | --resolve-method TYPE NAME | "
                                 "--[git-]tree | --[git-]files relative-source...");
#else
        throw std::runtime_error("usage: anatomia_repo --[git-]tree | --[git-]files relative-source...");
#endif
    }
    Descriptor root(open(".", O_DIRECTORY | O_CLOEXEC | O_PATH));
    std::optional<Ignore> ignore;
    if (command.starts_with("--git-")) ignore = read_ignore();
    std::cout << report(root.fd, discover(root.fd, selected, ignore ? &*ignore : nullptr));
    return std::cout ? 0 : 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
