// SPDX-License-Identifier: MIT

#include "app_catalog.h"

#include <algorithm>
#include <utility>

namespace {

constexpr std::string_view whitespace = " \t\r\n";

std::string_view trim(std::string_view value)
{
    const auto first = value.find_first_not_of(whitespace);
    if (first == std::string_view::npos)
        return {};
    return value.substr(first, value.find_last_not_of(whitespace) - first + 1);
}

char lowercase(char character)
{
    if (character >= 'A' && character <= 'Z')
        return static_cast<char>(character - 'A' + 'a');
    return character;
}

bool contains(std::string_view value, std::string_view query)
{
    return query.empty() || std::search(value.begin(), value.end(), query.begin(), query.end(),
        [](char a, char b) { return lowercase(a) == lowercase(b); }) != value.end();
}

} // namespace

std::vector<AndroidApp> parseAppCatalog(std::string_view output, bool packages)
{
    std::vector<AndroidApp> apps;
    while (!output.empty()) {
        const auto newline = output.find('\n');
        const auto line = trim(output.substr(0, newline));
        output.remove_prefix(newline == std::string_view::npos ? output.size() : newline + 1);
        if (line.empty())
            continue;

        const auto separator = line.find_first_of(whitespace);
        const auto package = line.substr(0, separator);
        const auto value = separator == std::string_view::npos ? std::string_view{} : trim(line.substr(separator));
        if (package.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.") != std::string_view::npos)
            continue;
        if (packages && (value.empty() || value.find_first_not_of("0123456789") != std::string_view::npos))
            continue;
        apps.push_back({std::string(package), packages ? std::string(package) : std::string(value.empty() ? package : value),
            packages ? std::string(value) : std::string{}});
    }

    // LAPIS can report more than one launchable activity for a package.
    std::stable_sort(apps.begin(), apps.end(), [](const AndroidApp& first, const AndroidApp& second) {
        return first.package < second.package;
    });
    apps.erase(std::unique(apps.begin(), apps.end(), [](const AndroidApp& first, const AndroidApp& second) {
        return first.package == second.package;
    }), apps.end());
    if (!packages) {
        std::stable_sort(apps.begin(), apps.end(), [](const AndroidApp& first, const AndroidApp& second) {
            return std::lexicographical_compare(first.label.begin(), first.label.end(), second.label.begin(), second.label.end(),
                [](char a, char b) { return lowercase(a) < lowercase(b); });
        });
    }
    return apps;
}

bool appMatches(const AndroidApp& app, std::string_view query)
{
    query = trim(query);
    return contains(app.label, query) || contains(app.package, query);
}
