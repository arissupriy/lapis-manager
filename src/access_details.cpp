// SPDX-License-Identifier: MIT

#include "access_details.h"

#include <arpa/inet.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdlib>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <utility>

#include "base/desktop_entry.h"
#include "base/file.h"
#include "base/mime_apps.h"
#include "base/paths.h"

namespace {

namespace fs = std::filesystem;

constexpr std::string_view managedPrefix = "lapis-manager.mime.";

std::string_view trim(std::string_view value)
{
    const auto first = value.find_first_not_of(" \t\r");
    if (first == std::string_view::npos)
        return {};
    return value.substr(first, value.find_last_not_of(" \t\r") - first + 1);
}

bool lapisDesktopId(std::string_view id)
{
    return (id.starts_with("lapis.") || id.starts_with(managedPrefix)) && id.ends_with(".desktop") &&
        id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-") == std::string_view::npos;
}

std::optional<bayu::base::DesktopEntry> readEntry(const fs::path& directory, const std::string& id,
    bool managedOnly)
{
    if (directory.empty() || !lapisDesktopId(id) || (managedOnly && !id.starts_with(managedPrefix)))
        return std::nullopt;
    const auto path = directory / id;
    struct stat info {};
    if (lstat(path.c_str(), &info) != 0 || !S_ISREG(info.st_mode) || (managedOnly && info.st_uid != getuid()))
        return std::nullopt;
    const auto data = bayu::base::file::read(path.string());
    if (!data)
        return std::nullopt;
    auto entry = bayu::base::DesktopEntry::parse(id, path.string(), *data);
    if (!managedOnly || !entry)
        return entry;
    if (entry->hidden || entry->mimeTypes.size() != 1)
        return std::nullopt;

    std::istringstream contents(*data);
    bool desktopEntry = false;
    for (std::string line; std::getline(contents, line);) {
        const auto value = trim(line);
        if (value.starts_with('['))
            desktopEntry = value == "[Desktop Entry]";
        // Each Manager handler represents one file type, so removing it revokes only that type.
        if (desktopEntry && value == "X-Lapis-Manager-Mime=" + entry->mimeTypes.front())
            return entry;
    }
    return std::nullopt;
}

} // namespace

std::string findAdb()
{
    const char* path = std::getenv("PATH");
    std::istringstream directories(path ? path : "");
    for (std::string directory; std::getline(directories, directory, ':');) {
        if (directory.empty() || directory.front() != '/')
            continue;
        const auto executable = fs::path(directory) / "adb";
        struct stat info {};
        if (stat(executable.c_str(), &info) == 0 && S_ISREG(info.st_mode) && access(executable.c_str(), X_OK) == 0)
            return executable.string();
    }
    return {};
}

std::string lapisAdbTarget(const std::string& address)
{
    in_addr ipv4{};
    if (inet_pton(AF_INET, address.c_str(), &ipv4) != 1)
        return {};
    return address + ":5555";
}

AdbState lapisAdbState(std::string_view devices, std::string_view target)
{
    if (target.empty())
        return AdbState::Unavailable;
    std::istringstream lines{std::string(devices)};
    for (std::string line; std::getline(lines, line);) {
        std::istringstream fields(line);
        std::string serial, state;
        if (!(fields >> serial >> state) || serial != target)
            continue;
        if (state == "device")
            return AdbState::Connected;
        if (state == "unauthorized")
            return AdbState::Unauthorized;
        return state == "offline" ? AdbState::Offline : AdbState::Unavailable;
    }
    return AdbState::Disconnected;
}

std::filesystem::path userApplicationsDirectory()
{
    if (const char* data = std::getenv("XDG_DATA_HOME"); data && data[0] == '/')
        return fs::path(data) / "applications";
    if (const char* home = std::getenv("HOME"); home && home[0] == '/')
        return fs::path(home) / ".local/share/applications";
    return {};
}

std::vector<std::string> desktopMimePaths()
{
    auto paths = bayu::base::mimeapps::listPaths();
    const fs::path nativeConfig(bayu::base::paths::configHome());
    const auto nativeApps = fs::path(bayu::base::paths::dataHome()) / "applications";
    const auto applications = userApplicationsDirectory();
    const char* config = std::getenv("XDG_CONFIG_HOME");
    for (auto& path : paths) {
        const fs::path file(path);
        if (config && config[0] == '/' && file.parent_path() == nativeConfig)
            path = (fs::path(config) / file.filename()).string();
        else if (!applications.empty() && file.parent_path() == nativeApps)
            path = (applications / file.filename()).string();
    }
    return paths;
}

std::vector<MimeAssociation> lapisMimeAssociations(const std::vector<std::string>& files,
    const std::filesystem::path& applications)
{
    std::map<std::pair<std::string, std::string>, MimeAssociation> associations;
    for (const auto& path : files) {
        std::ifstream file(path);
        bool MimeAssociation::* flag = nullptr;
        for (std::string line; std::getline(file, line);) {
            const auto value = trim(line);
            if (value.starts_with('[')) {
                flag = value == "[Default Applications]" ? &MimeAssociation::isDefault :
                    value == "[Added Associations]" ? &MimeAssociation::isAdded :
                    value == "[Removed Associations]" ? &MimeAssociation::isExcluded : nullptr;
                continue;
            }
            const auto equals = value.find('=');
            if (!flag || equals == std::string_view::npos || value.starts_with('#'))
                continue;
            const std::string mime(trim(value.substr(0, equals)));
            if (mime.find('/') == std::string::npos)
                continue;
            auto ids = value.substr(equals + 1);
            while (!ids.empty()) {
                const auto end = ids.find(';');
                const std::string id(trim(ids.substr(0, end)));
                if (lapisDesktopId(id) && !id.starts_with(managedPrefix))
                    associations[{mime, id}].*flag = true;
                ids.remove_prefix(end == std::string_view::npos ? ids.size() : end + 1);
            }
        }
    }

    std::error_code error;
    for (fs::directory_iterator entries(applications, error), end; !error && entries != end; entries.increment(error)) {
        const auto id = entries->path().filename().string();
        if (auto entry = readEntry(applications, id, true))
            associations[{entry->mimeTypes.front(), id}].managed = true;
    }

    std::vector<MimeAssociation> result;
    for (auto& [key, association] : associations) {
        const auto& [mime, id] = key;
        association.mimeType = mime;
        association.desktopId = id;
        if (auto entry = readEntry(applications, id, association.managed))
            association.name = entry->name;
        result.push_back(std::move(association));
    }
    return result;
}

bool revokeManagedMimeAssociation(const std::filesystem::path& applications,
    const MimeAssociation& association)
{
    const auto entry = readEntry(applications, association.desktopId, true);
    return association.managed && entry && entry->mimeTypes.front() == association.mimeType &&
        unlink(entry->path.c_str()) == 0;
}
