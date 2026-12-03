// SPDX-License-Identifier: MIT

#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "monitor_metrics.h"

enum class ProcessGroupKind { Package, System, Shared, Unknown };

struct AppProcess {
    int pid;
    std::uint32_t uid;
    std::uint64_t startTicks;
    std::uint64_t cpuTicks;
    std::optional<int> androidPid;
    std::optional<std::uint64_t> rssBytes;
    std::string name;
};

struct ProcessScan {
    MonitorClock::time_point time;
    std::vector<AppProcess> processes;
    std::map<std::uint32_t, std::vector<std::string>> packages;
    bool hasPackageMap = false;
};

struct ProcessReading {
    AppProcess process;
    std::optional<double> cores;
};

struct AppGroup {
    ProcessGroupKind kind;
    std::string key;
    std::vector<std::string> packages;
    std::optional<double> cores;
    std::vector<ProcessReading> processes;
};

ProcessScan readAppProcesses(const std::filesystem::path& group, const std::filesystem::path& cgroupRoot,
    const std::filesystem::path& proc, const std::filesystem::path& data);

bool stillMatchesAppProcess(const AppProcess& process, const std::filesystem::path& group,
    const std::filesystem::path& cgroupRoot, const std::filesystem::path& proc);

std::vector<AppGroup> summarizeAppProcesses(const ProcessScan& current, const ProcessScan* previous, long clockTicks);
