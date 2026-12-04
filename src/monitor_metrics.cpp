// SPDX-License-Identifier: MIT

#include "monitor_metrics.h"

#include <algorithm>
#include <cstdio>

#include <array>
#include <cerrno>
#include <charconv>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

struct File {
    explicit File(int fd) : descriptor(fd) {}
    ~File() { if (descriptor >= 0) ::close(descriptor); }
    File(const File&) = delete;
    File& operator=(const File&) = delete;
    int descriptor;
};

std::optional<std::string> readFile(int directory, const char* name)
{
    const File file(::openat(directory, name, O_RDONLY | O_CLOEXEC | O_NOFOLLOW));
    if (file.descriptor < 0)
        return std::nullopt;
    std::string text;
    std::array<char, 4096> buffer{};
    while (true) {
        const auto length = ::read(file.descriptor, buffer.data(), buffer.size());
        if (length == 0)
            return text;
        if (length < 0) {
            if (errno == EINTR)
                continue;
            return std::nullopt;
        }
        text.append(buffer.data(), static_cast<std::size_t>(length));
        if (text.size() > 256 * 1024)
            return std::nullopt;
    }
}

std::optional<std::uint64_t> number(std::string_view text)
{
    constexpr std::string_view whitespace = " \t\r\n";
    const auto first = text.find_first_not_of(whitespace);
    if (first == std::string_view::npos)
        return std::nullopt;
    text = text.substr(first, text.find_last_not_of(whitespace) - first + 1);
    std::uint64_t value = 0;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size())
        return std::nullopt;
    return value;
}

std::optional<std::uint64_t> keyedNumber(std::string_view text, std::string_view key)
{
    while (!text.empty()) {
        const auto newline = text.find('\n');
        const auto line = text.substr(0, newline);
        const auto separator = line.find_first_of(" \t");
        if (separator != std::string_view::npos && line.substr(0, separator) == key)
            return number(line.substr(separator + 1));
        text.remove_prefix(newline == std::string_view::npos ? text.size() : newline + 1);
    }
    return std::nullopt;
}

std::optional<IoCounters> ioCounters(const std::string& text)
{
    IoCounters result;
    std::istringstream input(text);
    for (std::string token; input >> token;) {
        auto* total = token.starts_with("rbytes=") ? &result.readBytes :
            token.starts_with("wbytes=") ? &result.writeBytes : nullptr;
        if (!total)
            continue;
        const auto value = number(std::string_view(token).substr(7));
        if (!value || *value > std::numeric_limits<std::uint64_t>::max() - *total)
            return std::nullopt;
        *total += *value;
    }
    return result;
}

std::optional<double> rate(std::uint64_t value, std::uint64_t previous, double seconds)
{
    if (value < previous)
        return std::nullopt;
    return static_cast<double>(value - previous) / seconds;
}

} // namespace

MonitorCounters readMonitorCounters(const std::filesystem::path& group)
{
    MonitorCounters result;
    const File directory(::open(group.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW));
    if (directory.descriptor < 0) {
        if (errno == ENOENT)
            result.state = MonitorState::Stopped;
        return result;
    }

    struct stat identity{};
    if (::fstat(directory.descriptor, &identity) < 0)
        return result;
    const auto events = readFile(directory.descriptor, "cgroup.events");
    if (!events)
        return result;
    const auto populated = keyedNumber(*events, "populated");
    const auto frozen = keyedNumber(*events, "frozen");
    if (!populated || !frozen)
        return result;
    if (*populated == 0) {
        result.state = MonitorState::Stopped;
        return result;
    }

    result.state = *frozen ? MonitorState::Frozen : MonitorState::Running;
    result.inode = identity.st_ino;
    result.device = identity.st_dev;
    if (const auto cpu = readFile(directory.descriptor, "cpu.stat"))
        result.usageUsec = keyedNumber(*cpu, "usage_usec");
    if (const auto memory = readFile(directory.descriptor, "memory.current"))
        result.memoryBytes = number(*memory);
    if (const auto io = readFile(directory.descriptor, "io.stat"))
        result.io = ioCounters(*io);
    return result;
}

std::string formatMonitorNumber(double value, int precision)
{
    char text[48];
    std::snprintf(text, sizeof(text), "%.*f", precision, value);
    std::string formatted(text);
    std::replace(formatted.begin(), formatted.end(), '.', ',');
    return formatted;
}

std::string formatMonitorBytes(double value)
{
    constexpr double kiB = 1024.0;
    constexpr std::array units{"B", "KiB", "MiB", "GiB", "TiB"};
    std::size_t unit = 0;
    while (value >= kiB && unit + 1 < units.size()) {
        value /= kiB;
        ++unit;
    }
    return formatMonitorNumber(value, unit && value < 10.0 ? 1 : 0) + " " + units[unit];
}

void MonitorHistory::record(const MonitorCounters& counters, MonitorClock::time_point now)
{
    if (counters.state == MonitorState::Stopped) {
        m_points.clear();
        m_previous = {};
        m_haveBaseline = false;
        return;
    }

    while (!m_points.empty() && now - m_points.front().time > window)
        m_points.pop_front();

    if (counters.state == MonitorState::Unavailable) {
        if (!m_points.empty())
            m_points.push_back(MonitorPoint{.time = now});
        m_haveBaseline = false;
        return;
    }

    const bool replaced = counters.device != m_previous.device || counters.inode != m_previous.inode;
    const bool cpuReset = counters.usageUsec && m_previous.usageUsec && *counters.usageUsec < *m_previous.usageUsec;
    if (replaced || cpuReset)
        m_points.clear();

    MonitorPoint point{.time = now};
    if (counters.memoryBytes)
        point.values[static_cast<std::size_t>(Metric::Memory)] = static_cast<double>(*counters.memoryBytes);
    const auto elapsed = now - m_previousTime;
    if (m_haveBaseline && !replaced && !cpuReset && elapsed > MonitorClock::duration::zero() && elapsed <= maxGap) {
        const double seconds = std::chrono::duration<double>(elapsed).count();
        if (counters.usageUsec && m_previous.usageUsec)
            point.values[static_cast<std::size_t>(Metric::Cpu)] = static_cast<double>(*counters.usageUsec - *m_previous.usageUsec) / (seconds * 1'000'000);
        if (counters.io && m_previous.io) {
            point.values[static_cast<std::size_t>(Metric::Read)] = rate(counters.io->readBytes, m_previous.io->readBytes, seconds);
            point.values[static_cast<std::size_t>(Metric::Write)] = rate(counters.io->writeBytes, m_previous.io->writeBytes, seconds);
        }
    }

    m_points.push_back(point);
    m_previous = counters;
    m_previousTime = now;
    m_haveBaseline = true;
}
