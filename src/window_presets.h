// SPDX-License-Identifier: MIT

#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct WindowSizePreset {
    const char* label;
    std::int32_t width;
    std::int32_t height;
};

inline constexpr std::array windowSizePresets{
    WindowSizePreset{"Ponsel", 420, 700},
    WindowSizePreset{"Tablet", 800, 600},
    WindowSizePreset{"Lanskap", 960, 540},
};

struct BayuWindow {
    std::uint64_t id = 0;
    std::string title;
    bool active = false;
    bool visible = false;
    bool normal = false;
    std::array<std::int32_t, 4> bounds{};

    bool resizable() const;
    bool matches(WindowSizePreset preset) const;
};

std::optional<std::vector<BayuWindow>> parseBayuWindows(std::string_view json, std::string_view appId);
bool lapisWindowProxyActive(const std::filesystem::path& group, const std::filesystem::path& proc,
    std::string_view runtimeDirectory);
