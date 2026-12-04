// SPDX-License-Identifier: MIT

#pragma once

#include <cstddef>
#include <optional>
#include <string_view>

std::optional<std::size_t> countTrayAndroidWindows(std::string_view json);
