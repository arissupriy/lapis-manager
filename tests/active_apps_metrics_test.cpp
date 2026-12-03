// SPDX-License-Identifier: MIT

#include "active_apps_metrics.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string_view>

#include <unistd.h>

namespace {

using namespace std::chrono_literals;

struct Fixture {
    std::filesystem::path path;
    ~Fixture()
    {
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }
};

bool check(bool condition, const char* message)
{
    if (!condition)
        std::fputs(message, stderr);
    return condition;
}

void writeProcess(const std::filesystem::path& proc, int pid, unsigned uid, const char* cgroup, const char* command)
{
    const auto dir = proc / std::to_string(pid);
    std::filesystem::create_directories(dir);
    std::ofstream(dir / "cgroup") << "0::" << cgroup << '\n';
    std::ofstream(dir / "status") << "Name:\ttest\nUid:\t" << uid << "\t" << uid << "\nNSpid:\t" << pid << "\t" << pid + 100 << "\n";
    std::ofstream(dir / "cmdline", std::ios::binary) << command << '\0' << "ignored argument" << '\0';
    std::ofstream stat(dir / "stat");
    stat << pid << " (name) with spaces) R";
    for (int field = 4; field <= 24; ++field)
        stat << ' ' << (field == 14 ? 50 : field == 15 ? 7 : field == 22 ? 200 : field == 24 ? 8 : 1);
}

const AppGroup& groupWithKey(const std::vector<AppGroup>& groups, std::string_view key)
{
    const auto group = std::find_if(groups.begin(), groups.end(), [&key](const AppGroup& next) { return next.key == key; });
    if (group == groups.end()) {
        std::fprintf(stderr, "Missing group %.*s\n", static_cast<int>(key.size()), key.data());
        std::exit(1);
    }
    return *group;
}

} // namespace

int main()
{
    char name[] = "/tmp/lapis-active-apps-test.XXXXXX";
    const char* location = ::mkdtemp(name);
    if (!location)
        return 1;
    const Fixture fixture{location};
    const auto root = fixture.path / "cgroup";
    const auto group = root / "lapis-android.service";
    const auto proc = fixture.path / "proc";
    const auto data = fixture.path / "data";

    std::filesystem::create_directories(group / "uid_10101");
    std::filesystem::create_directories(data / "system");
    std::ofstream(group / "cgroup.procs") << "1\n2\n3\n4\n5\n";
    std::ofstream(group / "uid_10101/cgroup.procs") << "2\n6\n";
    std::ofstream(data / "system/packages.list") <<
        "org.example.app 10101 0 /data/user/0/org.example.app\n"
        "org.example.app 10101 0 /data/user/0/org.example.app\n"
        "org.example.shared 10102 0 -\norg.example.other 10102 0 -\n";

    writeProcess(proc, 1, 1000, "/lapis-android.service", "/system/bin/system_server");
    writeProcess(proc, 2, 10101, "/lapis-android.service/uid_10101", "org.example.app");
    writeProcess(proc, 3, 10102, "/lapis-android.service", "org.example.shared");
    writeProcess(proc, 4, 10103, "/lapis-android.service", "unknown");
    writeProcess(proc, 5, 10101, "/lapis-android.service-extra", "outside scope");
    writeProcess(proc, 6, 10101, "/lapis-android.service/uid_10101", "org.example.app:worker");

    auto previous = readAppProcesses(group, root, proc, data);
    if (!check(previous.processes.size() == 5 && previous.hasPackageMap &&
            previous.packages.at(10101).size() == 1 && previous.packages.at(10102).size() == 2,
            "Unexpected process enumeration or UID map\n"))
        return 1;

    auto current = previous;
    current.time += 2s;
    for (auto& process : current.processes) {
        if (process.pid == 2)
            process.cpuTicks += 50;
        if (process.pid == 6) {
            process.cpuTicks += 75;
            ++process.startTicks;
        }
    }
    const auto groups = summarizeAppProcesses(current, &previous, 100);
    const auto& app = groupWithKey(groups, "org.example.app");
    if (!check(app.processes.size() == 2 && app.cores == 0.25 &&
            app.processes[0].process.androidPid == 102 &&
            app.processes[0].process.rssBytes == 8 * static_cast<unsigned long>(::sysconf(_SC_PAGESIZE)) &&
            !app.processes[1].cores && app.processes[1].process.name == "org.example.app:worker",
            "Incorrect CPU/RSS math, PID reuse, or cmdline parsing\n"))
        return 1;

    if (!check(stillMatchesAppProcess(app.processes[0].process, group, root, proc) &&
            !stillMatchesAppProcess(app.processes[1].process, group, root, proc),
            "Only a matching PID generation can be used for logs\n"))
        return 1;

    std::ofstream(proc / "2/status") << "Uid:\t10101\t10101\nNSpid:\t2\t102\t1\n";
    if (!check(!stillMatchesAppProcess(app.processes[0].process, group, root, proc),
            "An unexpected namespace depth must not produce a guest PID\n"))
        return 1;
    if (!check(groupWithKey(groups, "uid:10102").kind == ProcessGroupKind::Shared &&
            groupWithKey(groups, "unknown").kind == ProcessGroupKind::Unknown &&
            groupWithKey(groups, "system").kind == ProcessGroupKind::System,
            "Shared, system and unknown processes should stay separate\n"))
        return 1;

    current.time += 5s;
    const auto expired = summarizeAppProcesses(current, &previous, 100);
    return check(!groupWithKey(expired, "org.example.app").cores, "Long gaps should not produce a rate\n") ? 0 : 1;
}
