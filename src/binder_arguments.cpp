// SPDX-License-Identifier: MIT

#include "binder_arguments.h"

#include <charconv>
#include <cstdint>

namespace {

std::string_view trim(std::string_view value)
{
    constexpr std::string_view whitespace = " \t\r";
    const auto first = value.find_first_not_of(whitespace);
    if (first == std::string_view::npos)
        return {};
    return value.substr(first, value.find_last_not_of(whitespace) - first + 1);
}

template<typename T>
bool parseInteger(std::string_view value, T& number)
{
    if (value.empty())
        return false;
    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), number);
    return parsed.ec == std::errc{} && parsed.ptr == value.data() + value.size();
}

} // namespace

std::optional<std::vector<std::string>> binderArguments(std::string_view service, std::string_view interface,
    std::string_view code, std::string_view arguments, BinderResult result)
{
    service = trim(service);
    interface = trim(interface);
    code = trim(code);
    uint32_t transaction = 0;
    if (service.empty() || interface.empty() || !parseInteger(code, transaction) || transaction == 0 ||
        service.find('\0') != std::string_view::npos || interface.find('\0') != std::string_view::npos ||
        service.find_first_of(" \t\r\n") != std::string_view::npos ||
        interface.find_first_of(" \t\r\n") != std::string_view::npos || arguments.size() > 4096)
        return std::nullopt;

    std::vector<std::string> command{"debug", "call", std::string(service), std::string(interface), std::to_string(transaction)};
    while (!arguments.empty()) {
        const auto newline = arguments.find('\n');
        auto line = arguments.substr(0, newline);
        arguments.remove_prefix(newline == std::string_view::npos ? arguments.size() : newline + 1);
        if (line.ends_with('\r'))
            line.remove_suffix(1);
        if (trim(line).empty())
            continue;
        if (line.size() < 2 || line[1] != ':' || line.find('\0') != std::string_view::npos)
            return std::nullopt;
        const auto value = line.substr(2);
        int32_t integer = 0;
        if (line[0] != 's' && !(line[0] == 'i' && parseInteger(value, integer)) &&
            !(line[0] == 'b' && (value == "true" || value == "false")))
            return std::nullopt;
        command.emplace_back(line);
    }
    if (result != BinderResult::None) {
        command.emplace_back("->");
        command.emplace_back(result == BinderResult::String ? "s" : "i");
    }
    return command;
}
