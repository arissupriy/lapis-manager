// SPDX-License-Identifier: MIT

#include "tray_layout.h"

#include <algorithm>
#include <array>
#include <charconv>

#include "base/json.h"

namespace {

using bayu::base::json::Value;

struct Bounds {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;

    int right() const { return x + w; }
    int bottom() const { return y + h; }
    bool has(TrayPoint point) const
    {
        return point.x >= x && point.x < right() && point.y >= y && point.y < bottom();
    }
};

std::optional<Bounds> bounds(const Value& value)
{
    const auto& items = value.toArray();
    if (items.size() != 4)
        return std::nullopt;
    std::array<int, 4> parts{};
    for (std::size_t i = 0; i < parts.size(); ++i) {
        const auto part = items[i].toInt();
        if (!items[i].isNumber() || part < -1'000'000 || part > 1'000'000)
            return std::nullopt;
        parts[i] = static_cast<int>(part);
    }
    if (parts[2] <= 0 || parts[3] <= 0)
        return std::nullopt;
    return Bounds{parts[0], parts[1], parts[2], parts[3]};
}

TrayPoint locate(TrayPoint click, Bounds screen, Bounds panel, Bounds card)
{
    constexpr int gap = 8;
    int x = click.x + 16 - card.w;
    int y;
    if (panel.w >= panel.h) {
        const bool top = panel.y < screen.y + screen.h / 2;
        y = top ? panel.bottom() + gap : panel.y - card.h - gap;
    } else {
        const bool left = panel.x < screen.x + screen.w / 2;
        x = left ? panel.right() + gap : panel.x - card.w - gap;
        y = click.y + 16 - card.h;
    }
    return {
        std::clamp(x, screen.x, std::max(screen.x, screen.right() - card.w)),
        std::clamp(y, screen.y, std::max(screen.y, screen.bottom() - card.h)),
    };
}

} // namespace

std::optional<TraySnapshot> readTraySnapshot(std::string_view json, std::string_view ownId, TrayPoint click)
{
    const auto parsed = Value::parse(json);
    if (!parsed || !parsed->isArray())
        return std::nullopt;
    TraySnapshot snapshot;
    std::optional<Bounds> screen;
    std::optional<Bounds> panel;
    std::optional<Bounds> card;
    std::uint64_t id = 0;
    for (const auto& item : parsed->toArray()) {
        if (item["popup"].toBool() || item["dragPreview"].toBool())
            continue;
        const auto app = item["appId"].toString();
        const auto role = item["role"].toString();
        if (role == "normal" && (app.starts_with("waydroid.") || app == "Waydroid"))
            ++snapshot.androidWindows;
        if (role == "normal" && !ownId.empty() && app == ownId) {
            const auto name = item["id"].toString();
            const auto [end, error] = std::from_chars(name.data(), name.data() + name.size(), id);
            if (error == std::errc{} && end == name.data() + name.size())
                card = bounds(item["bounds"]);
        } else if (role == "desktop" || role == "panel") {
            const auto box = bounds(item["bounds"]);
            if (box && box->has(click)) {
                if (role == "desktop")
                    screen = box;
                else
                    panel = box;
            }
        }
    }
    if (id && card && screen && panel)
        snapshot.placement = TrayPlacement{id, locate(click, *screen, *panel, *card)};
    return snapshot;
}
