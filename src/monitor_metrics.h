// SPDX-License-Identifier: MIT

#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <optional>
#include <string>

enum class MonitorState { Unavailable, Stopped, Running, Frozen };
enum class Metric { Cpu, Memory, Read, Write };

struct IoCounters {
    std::uint64_t readBytes = 0;
    std::uint64_t writeBytes = 0;
};

struct MonitorCounters {
    MonitorState state = MonitorState::Unavailable;
    std::uint64_t device = 0;
    std::uint64_t inode = 0;
    std::optional<std::uint64_t> usageUsec;
    std::optional<std::uint64_t> memoryBytes;
    std::optional<IoCounters> io;
};

MonitorCounters readMonitorCounters(const std::filesystem::path& group);
std::string formatMonitorNumber(double value, int precision);
std::string formatMonitorBytes(double value);

using MonitorClock = std::chrono::steady_clock;

struct MonitorPoint {
    MonitorClock::time_point time;
    std::array<std::optional<double>, 4> values{};
};

class MonitorHistory
{
public:
    static constexpr auto window = std::chrono::minutes(10);
    static constexpr auto maxGap = std::chrono::seconds(4);

    void record(const MonitorCounters& counters, MonitorClock::time_point now);
    void suspend() { m_haveBaseline = false; }
    const std::deque<MonitorPoint>& points() const { return m_points; }

private:
    std::deque<MonitorPoint> m_points;
    MonitorCounters m_previous;
    MonitorClock::time_point m_previousTime{};
    bool m_haveBaseline = false;
};
