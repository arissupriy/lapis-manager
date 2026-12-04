// SPDX-License-Identifier: MIT

#include "tray_windows.h"

#include <algorithm>

#include "base/json.h"

std::optional<std::size_t> countTrayAndroidWindows(std::string_view json)
{
    const auto parsed = bayu::base::json::Value::parse(json);
    if (!parsed || !parsed->isArray())
        return std::nullopt;
    const auto& windows = parsed->toArray();
    return std::count_if(windows.begin(), windows.end(), [](const auto& window) {
        const auto app = window["appId"].toString();
        return (app.starts_with("waydroid.") || app == "Waydroid") &&
            window["role"].toString() == "normal" && !window["popup"].toBool() && !window["dragPreview"].toBool();
    });
}
