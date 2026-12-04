// SPDX-License-Identifier: MIT

#include "window_presets.h"

#include <cstdio>
#include <string_view>

#include "base/file.h"

int main()
{
    const auto windows = parseBayuWindows(R"json([
        {"id":"9007199254740993","appId":"waydroid.org.example.reader","title":"Document",
         "state":"normal","role":"normal","active":true,"visible":true,"bounds":[-640,40,420,700]},
        {"id":"9x","appId":"waydroid.org.example.reader","title":"Other document",
         "state":"minimized","role":"normal","visible":false,"bounds":[-640,40,900,750]},
        {"id":"37","appId":"waydroid.org.example.reader","popup":true},
        {"id":"38","appId":"waydroid.org.example.reader","dragPreview":true},
        {"id":"39","appId":"waydroid.org.example.reader.extra"}
    ])json", "waydroid.org.example.reader");
    if (!windows || windows->size() != 2 || windows->front().id != 9007199254740993ULL ||
        windows->front().bounds[0] != -640 || !windows->front().matches(windowSizePresets[0]) ||
        windows->front().matches(windowSizePresets[1]) || windows->back().id || windows->back().resizable()) {
        std::fputs("Failed to read exact compositor IDs, states or sizes\n", stderr);
        return 1;
    }
    const auto badBounds = parseBayuWindows(R"json([
        {"id":"32","appId":"example","state":"normal","role":"normal","visible":true,
         "bounds":[1,2,420.1,700]}
    ])json", "example");
    if (!badBounds || badBounds->size() != 1 || badBounds->front().resizable() || parseBayuWindows("{}", "example"))
        return 1;

    namespace fs = std::filesystem;
    using bayu::base::file::writeAtomically;
    bayu::base::file::TemporaryDirectory sandbox(fs::temp_directory_path().string(), "lapis-presets");
    if (!sandbox.isValid())
        return 1;
    const fs::path root(sandbox.path());
    const auto group = root / "cgroup";
    const auto proc = root / "proc";
    constexpr char full[] = "/usr/bin/systemd-nspawn\0--machine=lapis\0--bind=/run/user/1000/bayu-0:/run/xdg/wayland-0\0";
    constexpr char fit[] = "/usr/bin/systemd-nspawn\0--machine=lapis\0--bind=/run/user/1000/lapis-wayland:/run/xdg/wayland-0\0";
    const auto command = (proc / "42/cmdline").string();
    if (!writeAtomically((group / "supervisor/cgroup.procs").string(), "42\n") ||
        !writeAtomically(command, std::string_view(full, sizeof full - 1)) ||
        lapisWindowProxyActive(group, proc, "/run/user/1000") ||
        !writeAtomically(command, std::string_view(fit, sizeof fit - 1)) ||
        !lapisWindowProxyActive(group, proc, "/run/user/1000") ||
        lapisWindowProxyActive(group, proc, "/run/user/1001")) {
        std::fputs("The active nspawn mount must identify this user's LAPIS Wayland proxy\n", stderr);
        return 1;
    }
}
