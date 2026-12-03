// SPDX-License-Identifier: MIT

#include "display_settings.h"

#include <cstdio>

int main()
{
    const auto tablet = parseDisplaySettings(
        "mode: tablet\ndensity: 160 dpi\nwindows: maximized\nwindow size: fit to app\n");
    const auto phone = parseDisplaySettings(
        "window size: full display\r\nmode: phone\r\nwindows: freeform\r\ndensity: 320 dpi\r\n");
    const auto custom = parseDisplaySettings(
        "mode: custom\ndensity: 271 dpi\nwindows: freeform\nwindow size: fit to app");
    if (!tablet || !phone || !custom || tablet->dpi != 160 || phone->dpi != 320 ||
        displayArgument(*tablet, DisplayField::Scale) != "tablet" ||
        displayArgument(*tablet, DisplayField::Windows) != "maximized" ||
        displayArgument(*phone, DisplayField::Scale) != "phone" ||
        displayArgument(*phone, DisplayField::Windows) != "freeform" ||
        displayArgument(*phone, DisplayField::Size) != "full" ||
        displayArgument(*custom, DisplayField::Scale) != "271" ||
        displayArgument(*custom, DisplayField::Size) != "fit") {
        std::fputs("Unexpected display configuration\n", stderr);
        return 1;
    }

    if (displayDpi("80") != 80 || displayDpi("640") != 640 || displayDpi("00320") != 320 ||
        displayDpi("") || displayDpi("79") || displayDpi("641") || displayDpi("160 DPI") ||
        displayDpi("999999999999") || parseDisplaySettings("mode: phone\ndensity: 320 dpi\n") ||
        parseDisplaySettings("mode: custom\ndensity: -3 dpi\nwindows: freeform\nwindow size: full display\n")) {
        std::fputs("Unexpected display validation result\n", stderr);
        return 1;
    }
}
