// SPDX-License-Identifier: MIT

#include "tray_windows.h"

#include <cstdio>

int main()
{
    constexpr auto windows = R"json([
        {"appId":"waydroid.example.reader","role":"normal","visible":true},
        {"appId":"waydroid.example.media","role":"normal","visible":false,"state":"minimized"},
        {"appId":"Waydroid","role":"normal"},
        {"appId":"waydroid.example.reader","role":"normal","popup":true},
        {"appId":"waydroid.example.reader","role":"normal","dragPreview":true},
        {"appId":"waydroid.example.reader","role":"panel"},
        {"appId":"app.other","role":"normal"}
    ])json";
    if (countTrayAndroidWindows(windows) != 3 || countTrayAndroidWindows("[]") != 0 ||
        countTrayAndroidWindows("{}") || countTrayAndroidWindows("invalid")) {
        std::fputs("Tray must count Android toplevels, including minimized windows\n", stderr);
        return 1;
    }
}
