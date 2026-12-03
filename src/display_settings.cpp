// SPDX-License-Identifier: MIT

#include "display_settings.h"

#include <charconv>

namespace {

std::string_view trim(std::string_view value)
{
    constexpr std::string_view spaces = " \t\r";
    const auto first = value.find_first_not_of(spaces);
    if (first == std::string_view::npos)
        return {};
    return value.substr(first, value.find_last_not_of(spaces) - first + 1);
}

std::optional<int> positiveNumber(std::string_view text)
{
    if (text.empty())
        return std::nullopt;
    int number = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), number);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size() || number <= 0)
        return std::nullopt;
    return number;
}

} // namespace

std::optional<DisplaySettings> parseDisplaySettings(std::string_view output)
{
    std::string_view mode, density, windows, size;
    while (!output.empty()) {
        const auto newline = output.find('\n');
        const auto line = output.substr(0, newline);
        output.remove_prefix(newline == std::string_view::npos ? output.size() : newline + 1);
        const auto colon = line.find(':');
        if (colon == std::string_view::npos)
            continue;

        const auto name = trim(line.substr(0, colon));
        const auto value = trim(line.substr(colon + 1));
        if (name == "mode")
            mode = value;
        else if (name == "density")
            density = value;
        else if (name == "windows")
            windows = value;
        else if (name == "window size")
            size = value;
    }

    if (!density.ends_with(" dpi"))
        return std::nullopt;
    const auto dpi = positiveNumber(density.substr(0, density.size() - 4));
    if (!dpi || (mode != "tablet" && mode != "phone" && mode != "custom") ||
        (windows != "maximized" && windows != "freeform") ||
        (size != "fit to app" && size != "full display"))
        return std::nullopt;

    DisplayScale scale = DisplayScale::Custom;
    if (mode == "tablet")
        scale = DisplayScale::Tablet;
    else if (mode == "phone")
        scale = DisplayScale::Phone;
    return DisplaySettings{scale, *dpi,
        windows == "freeform" ? DisplayWindows::Freeform : DisplayWindows::Maximized,
        size == "fit to app" ? DisplaySize::Fit : DisplaySize::Full};
}

std::optional<int> displayDpi(std::string_view input)
{
    const auto dpi = positiveNumber(input);
    if (!dpi || *dpi < 80 || *dpi > 640)
        return std::nullopt;
    return dpi;
}

std::string displayArgument(const DisplaySettings& settings, DisplayField field)
{
    switch (field) {
    case DisplayField::Scale:
        if (settings.scale == DisplayScale::Tablet)
            return "tablet";
        if (settings.scale == DisplayScale::Phone)
            return "phone";
        return std::to_string(settings.dpi);
    case DisplayField::Windows:
        return settings.windows == DisplayWindows::Freeform ? "freeform" : "maximized";
    case DisplayField::Size:
        return settings.size == DisplaySize::Fit ? "fit" : "full";
    }
    return {};
}
