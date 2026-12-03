// SPDX-License-Identifier: MIT

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>

#include "base/event_loop.h"
#include "runtime_controller.h"

namespace {

namespace fs = std::filesystem;
using namespace std::chrono_literals;

void require(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

struct Fixture {
    Fixture()
    {
        auto pattern = (fs::temp_directory_path() / "lapis-manager-runtime.XXXXXX").string();
        const char* directory = mkdtemp(pattern.data());
        require(directory != nullptr, "could not create fixture directory");
        path = directory;
    }

    ~Fixture()
    {
        std::error_code error;
        fs::remove_all(path, error);
    }

    void write(const char* file, std::string_view value) const
    {
        std::ofstream stream(path / file);
        stream << value;
        stream.close();
        require(stream.good(), "could not write fixture file");
    }

    void command(const char* file, std::string_view source) const
    {
        write(file, source);
        fs::permissions(path / file, fs::perms::owner_exec, fs::perm_options::add);
    }

    fs::path path;
};

constexpr auto fakeLapis = R"SH(#!/bin/sh
set -eu
dir=$LAPIS_MANAGER_RUNTIME_FIXTURE
if [ "$1" = status ]; then
    IFS= read -r state < "$dir/state"
    if [ "$state" = UNAVAILABLE ]; then
        echo 'Layanan uji tidak tersedia' >&2
        exit 1
    fi
    printf 'container: %s\n' "$state"
    if [ "$state" != STOPPED ]; then
        printf '%s\n' 'user:     demo' 'data:     /home/demo/Lapis Data' 'ip:       192.168.240.112'
    elif [ -f "$dir/restart-pending" ]; then
        rm "$dir/restart-pending"
        echo RUNNING > "$dir/state"
    fi
    exit 0
fi
printf 'lapis %s\n' "$*" >> "$dir/mutations"
case "$*" in
    freeze)
        if [ -f "$dir/fail-freeze" ]; then
            echo 'Gagal menjeda kontainer uji' >&2
            exit 1
        fi
        echo FROZEN > "$dir/state" ;;
    unfreeze) echo RUNNING > "$dir/state" ;;
    restart) echo STOPPED > "$dir/state"; : > "$dir/restart-pending" ;;
    'session stop') echo STOPPED > "$dir/state" ;;
    *) exit 2 ;;
esac
)SH";

constexpr auto fakeSystemctl = R"SH(#!/bin/sh
set -eu
dir=$LAPIS_MANAGER_RUNTIME_FIXTURE
test "$1" = --user
test "$3" = lapis-session.service
printf 'systemctl %s\n' "$2" >> "$dir/mutations"
case "$2" in
    start) echo RUNNING > "$dir/state" ;;
    stop) : ;; # No user unit to stop when the container was started manually.
    *) exit 2 ;;
esac
)SH";

void testRuntimeLifecycle()
{
    const Fixture fixture;
    fixture.command("lapis", fakeLapis);
    fixture.command("systemctl", fakeSystemctl);
    fixture.write("state", "STOPPED\n");

    const char* currentPath = std::getenv("PATH");
    const std::string testPath = fixture.path.string() + ":" + (currentPath ? currentPath : "/usr/bin");
    require(setenv("PATH", testPath.c_str(), 1) == 0, "could not set test PATH");
    require(setenv("LAPIS_MANAGER_RUNTIME_FIXTURE", fixture.path.c_str(), 1) == 0, "could not set fixture path");

    bayu::base::EventLoop loop;
    RuntimeController runtime(loop);
    int step = 0;
    runtime.onChanged = [&] {
        if (runtime.busy()) {
            require(!runtime.canPerform(RuntimeAction::Start), "start enabled during operation");
            require(!runtime.canPerform(RuntimeAction::Stop), "stop enabled during operation");
            return;
        }

        const auto& status = runtime.status();
        switch (step++) {
        case 0:
            require(status.state == RuntimeState::Running, "start from importer did not reach Running");
            require(status.desktopUser == "demo" && status.ipAddress == "192.168.240.112", "status fields were lost");
            require(status.dataDirectory == "/home/demo/Lapis Data", "data directory spaces were lost");
            require(!runtime.canPerform(RuntimeAction::Resume), "resume enabled while running");
            runtime.perform(RuntimeAction::Freeze);
            break;
        case 1:
            require(status.state == RuntimeState::Frozen, "freeze did not reach Frozen");
            require(!runtime.canPerform(RuntimeAction::Freeze), "freeze enabled while paused");
            runtime.perform(RuntimeAction::Resume);
            break;
        case 2:
            require(status.state == RuntimeState::Running, "resume did not reach Running");
            runtime.perform(RuntimeAction::Restart);
            break;
        case 3:
            require(status.state == RuntimeState::Running, "restart did not wait for Running");
            runtime.perform(RuntimeAction::Stop);
            break;
        case 4:
            require(status.state == RuntimeState::Stopped, "stop did not handle a manually started container");
            require(!runtime.canPerform(RuntimeAction::Stop), "stop enabled while stopped");
            runtime.perform(RuntimeAction::Start);
            break;
        case 5:
            require(status.state == RuntimeState::Running, "start did not reach Running");
            fixture.write("fail-freeze", "");
            runtime.perform(RuntimeAction::Freeze);
            break;
        case 6:
            require(status.state == RuntimeState::Running, "failed freeze lost the confirmed state");
            require(runtime.hasError() && runtime.message() == "Gagal menjeda kontainer uji", "command error was lost");
            fixture.write("state", "UNAVAILABLE\n");
            runtime.refresh();
            break;
        case 7:
            require(status.state == RuntimeState::Unknown, "unavailable status was not reported");
            require(!runtime.canPerform(RuntimeAction::Restart), "restart enabled without status");
            require(runtime.hasError() && runtime.message() == "Layanan uji tidak tersedia", "status error was lost");
            loop.quit();
            break;
        default:
            throw std::runtime_error("unexpected extra runtime update");
        }
    };

    loop.startTimer(7s, false, [] { throw std::runtime_error("runtime lifecycle test timed out"); });
    runtime.startAfterImport();
    runtime.perform(RuntimeAction::Start);
    loop.run();

    std::ifstream mutations(fixture.path / "mutations");
    const std::string commands{std::istreambuf_iterator<char>(mutations), std::istreambuf_iterator<char>()};
    require(commands == "systemctl start\nlapis freeze\nlapis unfreeze\nlapis restart\n"
                        "systemctl stop\nlapis session stop\nsystemctl start\nlapis freeze\n",
            "unexpected order or duplicate session command");
}

} // namespace

int main()
{
    try {
        testRuntimeLifecycle();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
