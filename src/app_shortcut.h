// SPDX-License-Identifier: MIT

#pragma once

#include <filesystem>
#include <string>
#include <string_view>

enum class ShortcutState { Missing, Managed, Unavailable };

struct AppShortcut {
    ShortcutState state;
    std::string name;
};

AppShortcut readAppShortcut(const std::filesystem::path& applications, const std::string& package);
bool saveAppShortcut(const std::filesystem::path& applications, const std::string& package,
    std::string_view name, const std::string& icon);
bool removeAppShortcut(const std::filesystem::path& applications, const std::string& package);
