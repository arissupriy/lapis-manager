// SPDX-License-Identifier: MIT

#include "window_presets.h"

#include <charconv>
#include <cmath>
#include <fstream>
#include <limits>

#include "base/json.h"

bool BayuWindow::resizable() const
{
    return id && visible && normal && bounds[2] > 0 && bounds[3] > 0;
}

bool BayuWindow::matches(WindowSizePreset preset) const
{
    return resizable() && std::abs(bounds[2] - preset.width) <= 8 && std::abs(bounds[3] - preset.height) <= 8;
}

std::optional<std::vector<BayuWindow>> parseBayuWindows(std::string_view json, std::string_view appId)
{
    const auto list = bayu::base::json::Value::parse(json);
    if (!list || !list->isArray() || appId.empty())
        return std::nullopt;

    std::vector<BayuWindow> windows;
    for (const auto& item : list->toArray()) {
        if (item["appId"].toString() != appId || item["popup"].toBool() || item["dragPreview"].toBool())
            continue;
        auto& window = windows.emplace_back();
        const auto id = item["id"].toString();
        const auto [end, error] = std::from_chars(id.data(), id.data() + id.size(), window.id);
        if (error != std::errc{} || end != id.data() + id.size())
            window.id = 0;
        window.title = item["title"].toString();
        window.active = item["active"].toBool();
        window.visible = item["visible"].toBool();
        window.normal = item["role"].toString() == "normal" && item["state"].toString() == "normal";

        const auto& bounds = item["bounds"].toArray();
        if (bounds.size() != window.bounds.size())
            continue;
        for (std::size_t i = 0; i < bounds.size(); ++i) {
            const auto value = bounds[i].toDouble(std::numeric_limits<double>::quiet_NaN());
            if (!std::isfinite(value) || std::trunc(value) != value ||
                value < std::numeric_limits<std::int32_t>::min() || value > std::numeric_limits<std::int32_t>::max()) {
                window.bounds = {};
                break;
            }
            window.bounds[i] = static_cast<std::int32_t>(value);
        }
    }
    return windows;
}

bool lapisWindowProxyActive(const std::filesystem::path& group, const std::filesystem::path& proc,
    std::string_view runtimeDirectory)
{
    if (group.empty() || runtimeDirectory.empty() || runtimeDirectory.front() != '/')
        return false;
    // LAPIS 0.6 binds its proxy into nspawn only when Ikuti aplikasi is applied.
    const auto socket = (std::filesystem::path(runtimeDirectory) / "lapis-wayland").string();
    const auto proxyBind = "--bind=" + socket + ":/run/xdg/wayland-0";
    for (const auto* relative : {"supervisor/cgroup.procs", "cgroup.procs"}) {
        std::ifstream processes(group / relative);
        for (int pid = 0; processes >> pid && pid > 1;) {
            std::ifstream command(proc / std::to_string(pid) / "cmdline", std::ios::binary);
            std::string argument;
            if (!std::getline(command, argument, '\0') ||
                std::filesystem::path(argument).filename() != "systemd-nspawn")
                continue;
            bool lapis = false;
            bool proxy = false;
            while (std::getline(command, argument, '\0')) {
                lapis |= argument == "--machine=lapis";
                proxy |= argument == proxyBind;
            }
            if (lapis && proxy)
                return true;
        }
    }
    return false;
}
