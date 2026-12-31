#include "web/source_view_launch.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/js_math.hpp>
#include <lapilli/text.hpp>

#include <filesystem>
#include <memory>
#include <system_error>
#include <utility>

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <csignal>
#include <cstring>
#endif

namespace anatomia::web {
namespace {
Unexpected<SourceViewFailure> refuse(std::string_view reason, std::string message) {
    return Unexpected(SourceViewFailure{reason, std::move(message)});
}

bool is_file(const std::string& name) {
    std::error_code error;
    return std::filesystem::is_regular_file(lapilli::fs::from_utf8(name), error);
}

#ifdef _WIN32
struct CloseHandleLater {
    void operator()(HANDLE handle) const noexcept { CloseHandle(handle); }
};
using Handle = std::unique_ptr<void, CloseHandleLater>;

std::string error_name(DWORD error) {
    switch (error) {
        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND: return "ENOENT";
        case ERROR_ACCESS_DENIED: return "EPERM";
        case ERROR_ELEVATION_REQUIRED: return "EACCES";
        default: return "UNKNOWN";
    }
}

struct DetachedStart {
    std::optional<std::string> operator()(const std::vector<std::string>& argv) const {
        const auto failed = [&](const std::string& code) {
            return "spawn " + argv.front() + " " + code;
        };
        const auto program = lapilli::process::find_executable(argv.front());
        if (!program) return failed("ENOENT");
        // CreateProcess would hand a script to cmd.exe.
        if (lapilli::process::is_shell_script_name(*program)) return failed("EINVAL");
        auto line = lapilli::fs::from_utf8(lapilli::process::windows_command_line(argv)).wstring();
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION info{};
        if (!CreateProcessW(lapilli::fs::from_utf8(*program).c_str(), line.data(), nullptr, nullptr,
                            FALSE, DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP, nullptr, nullptr,
                            &startup, &info))
            return failed(error_name(GetLastError()));
        const Handle process(info.hProcess);
        const Handle thread(info.hThread);
        return std::nullopt;
    }
};
#else
// Own the spawn settings together so every exit releases them.
struct SpawnSettings {
    SpawnSettings() {
        posix_spawn_file_actions_init(&actions);
        posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDWR, 0);
        posix_spawn_file_actions_adddup2(&actions, STDIN_FILENO, STDOUT_FILENO);
        posix_spawn_file_actions_adddup2(&actions, STDIN_FILENO, STDERR_FILENO);
        // The listening socket must not outlive this server inside the viewer.
        posix_spawn_file_actions_addclosefrom_np(&actions, STDERR_FILENO + 1);
        posix_spawnattr_init(&attributes);
        sigset_t signals;
        sigemptyset(&signals);
        posix_spawnattr_setsigmask(&attributes, &signals);
        sigfillset(&signals);
        posix_spawnattr_setsigdefault(&attributes, &signals);
        constexpr int kFlags = POSIX_SPAWN_SETSID | POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF;
        posix_spawnattr_setflags(&attributes, static_cast<short>(kFlags));
    }
    ~SpawnSettings() {
        posix_spawnattr_destroy(&attributes);
        posix_spawn_file_actions_destroy(&actions);
    }
    SpawnSettings(const SpawnSettings&) = delete;
    SpawnSettings& operator=(const SpawnSettings&) = delete;
    SpawnSettings(SpawnSettings&&) = delete;
    SpawnSettings& operator=(SpawnSettings&&) = delete;

    posix_spawn_file_actions_t actions{};
    posix_spawnattr_t attributes{};
};

struct DetachedStart {
    std::optional<std::string> operator()(const std::vector<std::string>& argv) {
        std::erase_if(running, [](pid_t child) { return waitpid(child, nullptr, WNOHANG) != 0; });
        auto words = argv;
        std::vector<char*> arguments;
        for (auto& word : words) arguments.push_back(word.data());
        arguments.push_back(nullptr);
        const SpawnSettings settings;
        pid_t child = 0;
        const int error = posix_spawnp(&child, words.front().c_str(), &settings.actions,
                                       &settings.attributes, arguments.data(), environ);
        if (error != 0) {
            const char* name = strerrorname_np(error);
            return "spawn " + argv.front() + " " + (name ? name : "UNKNOWN");
        }
        running.push_back(child);
        return std::nullopt;
    }
    std::vector<pid_t> running;
};
#endif
} // namespace

StartViewer SourceViewerHost::start_detached() { return DetachedStart{}; }

SourceViewResult<SourceViewerConfig> load_source_viewer_config(
    const lapilli::process::EnvList& env) {
    const auto setting = [&](std::string_view name) {
        return lapilli::text::js_trim(lapilli::process::env_get(env, name).value_or(""));
    };
    SourceViewerConfig config{.bin = setting("ANATOMIA_TELA_SOURCE_BIN"),
                              .font = setting("ANATOMIA_TELA_FONT"),
                              .font_size = std::nullopt};
    if (config.bin.empty() || config.font.empty()) {
        return refuse("not-configured",
                      "Tela ソースビューアが未構成です。サーバーに ANATOMIA_TELA_SOURCE_BIN "
                      "(tela_source の実行ファイル) と ANATOMIA_TELA_FONT (等幅 TrueType フォント) "
                      "を設定してください。");
    }
    if (!is_file(config.bin)) {
        return refuse("viewer-missing",
                      "設定された tela_source が見つかりません。Tela をビルドするか、"
                      "ANATOMIA_TELA_SOURCE_BIN を確認してください。");
    }
    if (!is_file(config.font)) {
        return refuse(
            "font-missing",
            "設定されたフォントが見つかりません。ANATOMIA_TELA_FONT を確認してください。");
    }
    const auto size = lapilli::js_math::js_to_number(setting("ANATOMIA_TELA_FONT_SIZE"));
    if (lapilli::js_math::js_is_integer(size) && size >= 8 && size <= 48)
        config.font_size = static_cast<int>(size);
    return config;
}

std::vector<std::string> source_viewer_argv(const SourceViewerConfig& config,
                                            const SourceTarget& target) {
    std::vector<std::string> argv{config.bin, "--font", config.font};
    if (config.font_size) {
        argv.emplace_back("--font-size");
        argv.push_back(std::to_string(*config.font_size));
    }
    argv.insert(argv.end(),
                {"--source", target.absolute_path, "--line", std::to_string(target.line)});
    return argv;
}

SourceViewResult<std::monostate> launch_source_viewer(const SourceViewerConfig& config,
                                                      const SourceTarget& target,
                                                      const StartViewer& start) {
    if (const auto error = start(source_viewer_argv(config, target)))
        return refuse("launch-failed", "ビューアを起動できませんでした: " + *error);
    return std::monostate{};
}

} // namespace anatomia::web
