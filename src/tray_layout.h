// SPDX-License-Identifier: MIT

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

struct TrayPoint {
    int x;
    int y;

    bool operator==(const TrayPoint&) const = default;
};

struct TrayPlacement {
    std::uint64_t window;
    TrayPoint position;

    bool operator==(const TrayPlacement&) const = default;
};

struct TraySnapshot {
    std::size_t androidWindows = 0;
    std::optional<TrayPlacement> placement;
};

std::optional<TraySnapshot> readTraySnapshot(std::string_view json, std::string_view ownId, TrayPoint click);
