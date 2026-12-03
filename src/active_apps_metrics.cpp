// SPDX-License-Identifier: MIT

#include "active_apps_metrics.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <fstream>
#include <iterator>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <string_view>
#include <utility>

#include <unistd.h>

namespace {

template<typename T>
bool parseNumber(std::string_view text, T& value)
{
    if (text.empty())
        return false;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    return result.ec == std::errc{} && result.ptr == text.data() + text.size();
}

bool validPackage(std::string_view name)
{
    constexpr std::string_view letters = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
    constexpr std::string_view allowed = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.";
    return !name.empty() && letters.find(name.front()) != std::string_view::npos &&
        name.find_first_not_of(allowed) == std::string_view::npos;
}

void readPackageMap(const std::filesystem::path& data, ProcessScan& result)
{
    if (data.empty())
        return;
    std::ifstream file(data / "system/packages.list");
    for (std::string line; std::getline(file, line);) {
        std::istringstream fields(line);
        std::string package;
        std::uint32_t uid = 0;
        if (!(fields >> package >> uid) || !validPackage(package))
            continue;
        auto& names = result.packages[uid];
        if (std::find(names.begin(), names.end(), package) == names.end())
            names.push_back(std::move(package));
    }
    result.hasPackageMap = !result.packages.empty();
}

void addPids(const std::filesystem::path& group, std::set<int>& pids)
{
    std::ifstream file(group / "cgroup.procs");
    for (int pid = 0; file >> pid;) {
        if (pid > 0)
            pids.insert(pid);
    }
}

bool belongsToGroup(const std::filesystem::path& process, std::string_view group)
{
    std::ifstream file(process / "cgroup");
    for (std::string line; std::getline(file, line);) {
        if (!line.starts_with("0::"))
            continue;
        const std::string_view path = std::string_view(line).substr(3);
        return path == group || (path.starts_with(group) && path[group.size()] == '/');
    }
    return false;
}

struct ProcStatus {
    std::optional<std::uint32_t> uid;
    std::optional<int> androidPid;
};

ProcStatus readStatus(const std::filesystem::path& process, int hostPid)
{
    ProcStatus status;
    std::ifstream file(process / "status");
    for (std::string line; std::getline(file, line);) {
        if (line.starts_with("Uid:")) {
            std::istringstream values(line.substr(4));
            std::uint32_t uid = 0;
            if (values >> uid)
                status.uid = uid;
        } else if (line.starts_with("NSpid:")) {
            std::istringstream values(line.substr(6));
            int outer = 0;
            int inner = 0;
            std::string extra;
            if ((values >> outer >> inner) && outer == hostPid && inner > 0 && !(values >> extra))
                status.androidPid = inner;
        }
    }
    return status;
}

std::optional<AppProcess> readProcess(const std::filesystem::path& directory, int pid, std::string_view group,
    std::uint64_t pageSize)
{
    if (!belongsToGroup(directory, group))
        return std::nullopt;
    const auto status = readStatus(directory, pid);
    if (!status.uid)
        return std::nullopt;

    std::ifstream stat(directory / "stat");
    const std::string line((std::istreambuf_iterator<char>(stat)), {});
    const auto first = line.find('(');
    const auto last = line.rfind(')');
    if (first == std::string::npos || last == std::string::npos || first >= last)
        return std::nullopt;

    std::istringstream fields(line.substr(last + 1));
    std::string field;
    std::uint64_t user = 0;
    std::uint64_t system = 0;
    std::uint64_t start = 0;
    std::uint64_t pages = 0;
    std::optional<std::uint64_t> rss;
    for (int index = 3; index <= 24; ++index) {
        if (!(fields >> field))
            return std::nullopt;
        if ((index == 14 && !parseNumber(field, user)) ||
            (index == 15 && !parseNumber(field, system)) ||
            (index == 22 && !parseNumber(field, start)))
            return std::nullopt;
        if (index == 24 && pageSize && parseNumber(field, pages) &&
            pages <= std::numeric_limits<std::uint64_t>::max() / pageSize)
            rss = pages * pageSize;
    }
    if (user > std::numeric_limits<std::uint64_t>::max() - system)
        return std::nullopt;

    std::ifstream command(directory / "cmdline");
    std::array<char, 512> firstArgument{};
    command.getline(firstArgument.data(), static_cast<std::streamsize>(firstArgument.size()), '\0');
    std::string name(firstArgument.data());
    if (name.empty())
        name = line.substr(first + 1, last - first - 1);
    if (const auto slash = name.rfind('/'); slash != std::string::npos)
        name.erase(0, slash + 1);
    for (char& character : name)
        if (character >= 0 && character < 32)
            character = ' ';
    if (!belongsToGroup(directory, group))
        return std::nullopt;
    return AppProcess{pid, *status.uid, start, user + system, status.androidPid, rss, std::move(name)};
}

std::string groupName(const std::filesystem::path& group, const std::filesystem::path& cgroupRoot)
{
    const auto relative = group.lexically_relative(cgroupRoot);
    if (relative.empty() || relative == "." || relative.begin()->string() == "..")
        return {};
    return "/" + relative.string();
}

} // namespace

ProcessScan readAppProcesses(const std::filesystem::path& group, const std::filesystem::path& cgroupRoot,
    const std::filesystem::path& proc, const std::filesystem::path& data)
{
    ProcessScan result{.time = MonitorClock::now(), .processes = {}, .packages = {}};
    const auto name = groupName(group, cgroupRoot);
    if (name.empty())
        return result;

    std::set<int> pids;
    addPids(group, pids);
    std::error_code error;
    auto iterator = std::filesystem::recursive_directory_iterator(group,
        std::filesystem::directory_options::skip_permission_denied, error);
    const std::filesystem::recursive_directory_iterator end;
    for (; iterator != end && !error; iterator.increment(error)) {
        if (iterator->is_directory(error) && !error)
            addPids(iterator->path(), pids);
        error.clear();
    }

    readPackageMap(data, result);
    const auto pageSize = static_cast<std::uint64_t>(std::max(0L, ::sysconf(_SC_PAGESIZE)));
    for (const int pid : pids) {
        if (auto process = readProcess(proc / std::to_string(pid), pid, name, pageSize))
            result.processes.push_back(std::move(*process));
    }
    return result;
}

bool stillMatchesAppProcess(const AppProcess& process, const std::filesystem::path& group,
    const std::filesystem::path& cgroupRoot, const std::filesystem::path& proc)
{
    const auto name = groupName(group, cgroupRoot);
    if (name.empty() || !process.androidPid)
        return false;
    const auto current = readProcess(proc / std::to_string(process.pid), process.pid, name, 0);
    return current && current->uid == process.uid && current->startTicks == process.startTicks &&
        current->androidPid == process.androidPid;
}

std::vector<AppGroup> summarizeAppProcesses(const ProcessScan& current, const ProcessScan* previous, long clockTicks)
{
    const auto gap = previous ? current.time - previous->time : MonitorClock::duration::zero();
    const bool comparable = gap > MonitorClock::duration::zero() && gap <= MonitorHistory::maxGap && clockTicks > 0;
    const double ticks = comparable ? std::chrono::duration<double>(gap).count() * static_cast<double>(clockTicks) : 1;

    std::map<int, const AppProcess*> baseline;
    if (comparable)
        for (const auto& process : previous->processes)
            baseline[process.pid] = &process;

    std::map<std::string, std::size_t> indices;
    std::vector<AppGroup> groups;
    for (const auto& process : current.processes) {
        const auto found = current.packages.find(process.uid);
        const auto* packages = found == current.packages.end() ? nullptr : &found->second;
        auto kind = ProcessGroupKind::Unknown;
        std::string key = "unknown";
        if (process.uid < 10000) {
            kind = ProcessGroupKind::System;
            key = "system";
        } else if (packages && packages->size() == 1) {
            kind = ProcessGroupKind::Package;
            key = packages->front();
        } else if (packages && packages->size() > 1) {
            kind = ProcessGroupKind::Shared;
            key = "uid:" + std::to_string(process.uid);
        }
        const auto [position, created] = indices.try_emplace(key, groups.size());
        if (created) {
            groups.push_back({kind, key,
                kind == ProcessGroupKind::Package || kind == ProcessGroupKind::Shared ? *packages : std::vector<std::string>{},
                std::nullopt, {}});
        }

        std::optional<double> cores;
        if (const auto old = baseline.find(process.pid); old != baseline.end()) {
            const auto& before = *old->second;
            if (before.startTicks == process.startTicks && before.uid == process.uid && before.cpuTicks <= process.cpuTicks)
                cores = static_cast<double>(process.cpuTicks - before.cpuTicks) / ticks;
        }
        auto& group = groups[position->second];
        if (cores)
            group.cores = group.cores.value_or(0) + *cores;
        group.processes.push_back({process, cores});
    }
    return groups;
}
