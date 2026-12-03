// SPDX-License-Identifier: MIT

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

enum class BinderResult { None, String, Integer };

std::optional<std::vector<std::string>> binderArguments(std::string_view service, std::string_view interface,
    std::string_view code, std::string_view arguments, BinderResult result);
