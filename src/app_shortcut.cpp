// SPDX-License-Identifier: MIT

#include "app_shortcut.h"

#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <optional>

#include "base/desktop_entry.h"
#include "base/file.h"
#include "base/hash.h"

namespace {

namespace fs = std::filesystem;
using bayu::base::CryptographicHash;
using bayu::base::DesktopEntry;
constexpr std::string_view identifierChars = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.";
constexpr char lapis[] = "/usr/bin/lapis";

fs::path shortcutPath(const fs::path& applications, const std::string& package)
{
    if (!applications.is_absolute() || package.empty() || package.front() == '.' || package.back() == '.' ||
        package.find('.') == std::string::npos || package.find("..") != std::string::npos ||
        package.find_first_not_of(identifierChars) != std::string::npos)
        return {};
    const auto id = CryptographicHash::hashHex(package, CryptographicHash::Algorithm::Sha256);
    return applications / ("lapis-manager.app." + id + ".desktop");
}

std::string launchCommand(const std::string& package)
{
    return std::string(lapis) + " app launch " + package;
}

std::string escapeString(std::string_view value)
{
    std::string escaped;
    for (const auto c : value) {
        if (c == '\\')
            escaped += '\\';
        if (c == '\t')
            escaped += "\\t";
        else if (c == '\n')
            escaped += "\\n";
        else if (c == '\r')
            escaped += "\\r";
        else
            escaped += c;
    }
    return escaped;
}

AppShortcut readShortcut(const fs::path& path, const std::string& package)
{
    if (path.empty())
        return {ShortcutState::Unavailable, {}};
    struct stat info {};
    if (lstat(path.c_str(), &info) != 0)
        return {errno == ENOENT ? ShortcutState::Missing : ShortcutState::Unavailable, {}};
    if (!S_ISREG(info.st_mode) || info.st_uid != getuid())
        return {ShortcutState::Unavailable, {}};
    const auto text = bayu::base::file::read(path.string());
    if (text && text->find("\nX-Lapis-Manager-Package=" + package + "\n") != std::string::npos) {
        const auto entry = DesktopEntry::parse(path.filename().string(), path.string(), *text);
        if (entry && !entry->hidden && entry->exec == launchCommand(package))
            return {ShortcutState::Managed, entry->name};
    }
    return {ShortcutState::Unavailable, {}};
}

std::string windowClass(const fs::path& applications, const std::string& package)
{
    const auto id = "lapis." + package + ".desktop";
    const auto path = applications / id;
    std::error_code error;
    if (!fs::is_regular_file(path, error))
        return {};
    const auto text = bayu::base::file::read(path.string());
    const auto entry = text ? DesktopEntry::parse(id, path.string(), *text) : std::nullopt;
    if (entry && entry->startupWMClass.find_first_not_of(identifierChars) == std::string::npos)
        return entry->startupWMClass;
    return {};
}

} // namespace

AppShortcut readAppShortcut(const fs::path& applications, const std::string& package)
{
    return readShortcut(shortcutPath(applications, package), package);
}

bool saveAppShortcut(const fs::path& applications, const std::string& package, std::string_view name,
    const std::string& icon)
{
    const auto first = name.find_first_not_of(" ");
    if (first == std::string_view::npos || name.size() > 512)
        return false;
    name = name.substr(first, name.find_last_not_of(" ") - first + 1);
    for (const unsigned char c : name) {
        if (c < 32 || c == 127)
            return false;
    }

    const auto path = shortcutPath(applications, package);
    const auto state = readShortcut(path, package).state;
    if (state == ShortcutState::Unavailable)
        return false;
    std::error_code error;
    fs::create_directories(applications, error);
    if (error)
        return false;

    const auto wmClass = windowClass(applications, package);
    const std::string content = "[Desktop Entry]\nType=Application\nName=" + escapeString(name) +
        "\nExec=" + launchCommand(package) + "\nTryExec=" + lapis + "\nIcon=" +
        escapeString(icon.empty() ? "package-x-generic" : icon) +
        "\nTerminal=false\nCategories=X-Lapis-App;Utility;\nX-Lapis-Manager-Package=" + package + "\n" +
        (wmClass.empty() ? "" : "StartupWMClass=" + wmClass + "\n");
    bayu::base::file::TemporaryFile staged(applications.string(), ".lapis-shortcut.");
    if (!staged.isValid() || !staged.write(content))
        return false;
    if (state == ShortcutState::Missing)
        return link(staged.path().c_str(), path.c_str()) == 0;
    return readShortcut(path, package).state == ShortcutState::Managed && rename(staged.path().c_str(), path.c_str()) == 0;
}

bool removeAppShortcut(const fs::path& applications, const std::string& package)
{
    const auto path = shortcutPath(applications, package);
    return readShortcut(path, package).state == ShortcutState::Managed && unlink(path.c_str()) == 0;
}
