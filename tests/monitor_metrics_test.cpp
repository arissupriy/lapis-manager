// SPDX-License-Identifier: MIT

#include "monitor_metrics.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>

namespace {

using namespace std::chrono_literals;

bool require(bool condition, const char* message)
{
    if (!condition)
        std::fputs(message, stderr);
    return condition;
}

struct Directory {
    std::filesystem::path path;
    ~Directory()
    {
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }
};

} // namespace

int main()
{
    char location[] = "/tmp/lapis-manager-monitor-test.XXXXXX";
    const auto* temporary = ::mkdtemp(location);
    if (!temporary)
        return 1;
    const Directory fixture{temporary};
    const auto group = fixture.path / "lapis-android.service";
    if (!require(readMonitorCounters(group).state == MonitorState::Stopped, "Missing group should be stopped\n"))
        return 1;
    std::filesystem::create_directory(group);
    std::ofstream(group / "cgroup.events") << "populated 1\nfrozen 1\n";
    std::ofstream(group / "cpu.stat") << "usage_usec 400000\nuser_usec 100000\n";
    std::ofstream(group / "memory.current") << "1024\n";
    std::ofstream(group / "io.stat") << "17:1 rbytes=400 wbytes=300 rios=5\n17:2 wbytes=20 rbytes=200\n";

    auto counters = readMonitorCounters(group);
    if (!require(counters.state == MonitorState::Frozen && counters.inode && counters.usageUsec == 400000 &&
            counters.memoryBytes == 1024 && counters.io && counters.io->readBytes == 600 &&
            counters.io->writeBytes == 320, "Unexpected cgroup readings\n"))
        return 1;

    MonitorHistory history;
    const auto start = MonitorClock::time_point{};
    history.record(counters, start);
    if (!require(!history.points().back().values[0] && history.points().back().values[1] == 1024,
            "First sample can only report instantaneous memory\n"))
        return 1;

    counters.state = MonitorState::Running;
    counters.usageUsec = 2'800'000;
    counters.io = IoCounters{1200, 600};
    history.record(counters, start + 2s);
    const auto& rate = history.points().back().values;
    if (!require(rate[0] == 1.2 && rate[2] == 300 && rate[3] == 140, "Unexpected rate normalization\n"))
        return 1;

    history.suspend();
    history.record(counters, start + 3s);
    if (!require(!history.points().back().values[0], "Visibility changes must reset the rate baseline\n"))
        return 1;

    ++counters.inode;
    history.record(counters, start + 4s);
    if (!require(history.points().size() == 1 && !history.points().back().values[0],
            "New cgroup must start a new timeline\n"))
        return 1;

    counters.usageUsec = 100;
    history.record(counters, start + 5s);
    history.record(counters, start + 16min);
    if (!require(history.points().size() == 1 && !history.points().back().values[2],
            "Expired points and interval gaps must not produce a rate\n"))
        return 1;

    history.record({}, start + 16min + 1s);
    if (!require(!history.points().back().values[1], "An unavailable reading must create a gap\n"))
        return 1;

    std::ofstream(group / "cgroup.events") << "populated 0\nfrozen 0\n";
    history.record(readMonitorCounters(group), start + 16min + 2s);
    if (!require(history.points().empty(), "Stopped session must clear plotted values\n"))
        return 1;

    std::ofstream(group / "cgroup.events") << "populated 1\nfrozen 0\n";
    std::ofstream(group / "io.stat") << "17:1 rbytes=invalid\n";
    const auto partial = readMonitorCounters(group);
    return require(partial.state == MonitorState::Running && !partial.io && partial.memoryBytes == 1024,
        "A malformed or missing metric must not hide the rest\n") ? 0 : 1;
}
