// SPDX-License-Identifier: MIT

#pragma once

#include <string>
#include <string_view>
#include <vector>

struct AndroidApp {
    std::string package;
    std::string label;
    std::string versionCode;
};

std::vector<AndroidApp> parseAppCatalog(std::string_view output, bool packages);
bool appMatches(const AndroidApp& app, std::string_view query);
