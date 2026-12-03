// SPDX-License-Identifier: MIT

#pragma once

#include <optional>
#include <string>
#include <string_view>

enum class DisplayField { Scale, Windows, Size };
enum class DisplayScale { Tablet, Phone, Custom };
enum class DisplayWindows { Freeform, Maximized };
enum class DisplaySize { Fit, Full };

struct DisplaySettings {
    DisplayScale scale;
    int dpi;
    DisplayWindows windows;
    DisplaySize size;
};

std::optional<DisplaySettings> parseDisplaySettings(std::string_view output);
std::optional<int> displayDpi(std::string_view input);
std::string displayArgument(const DisplaySettings& settings, DisplayField field);
