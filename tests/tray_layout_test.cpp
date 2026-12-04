// SPDX-License-Identifier: MIT

#include "tray_layout.h"

#include <cstdio>

int main()
{
    constexpr auto windows = R"json([
        {"appId":"lapis-manager.tray-summary.13","role":"normal","id":"9007199254740993","bounds":[100,100,384,244]},
        {"appId":"app.other","role":"normal","bounds":[100,100,384,244]},
        {"appId":"waydroid.example.reader","role":"normal","visible":true},
        {"appId":"waydroid.example.media","role":"normal","visible":false,"state":"minimized"},
        {"appId":"Waydroid","role":"normal"},
        {"appId":"waydroid.example.reader","role":"normal","popup":true},
        {"appId":"waydroid.example.reader","role":"normal","dragPreview":true},
        {"role":"desktop","bounds":[-1280,0,1280,720]},
        {"role":"panel","bounds":[-1280,688,1280,32]},
        {"role":"desktop","bounds":[0,0,1920,1080]},
        {"role":"panel","bounds":[0,0,1920,32]}
    ])json";
    constexpr auto own = "lapis-manager.tray-summary.13";
    const auto top = readTraySnapshot(windows, own, {1918, 16});
    const auto bottom = readTraySnapshot(windows, own, {-3, 704});
    const auto foreign = readTraySnapshot(windows, "lapis-manager.tray-summary.99", {1918, 16});
    const auto away = readTraySnapshot(windows, own, {500, 400});
    if (!top || top->androidWindows != 3 || !top->placement || top->placement->window != 9007199254740993ULL ||
        top->placement->position.x != 1536 || top->placement->position.y != 40 ||
        !bottom || !bottom->placement || bottom->placement->position.x != -384 ||
        bottom->placement->position.y != 436 ||
        !foreign || foreign->placement || !away || away->placement || readTraySnapshot("{}", own, {0, 0})) {
        std::fputs("Tray must count Android toplevels and place only its own card on the clicked output\n", stderr);
        return 1;
    }
}
