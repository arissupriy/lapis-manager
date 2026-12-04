// SPDX-License-Identifier: MIT

#include "app_shortcut.h"

#include <cstdio>

#include "base/desktop_entry.h"
#include "base/file.h"
#include "base/hash.h"

int main()
{
    namespace fs = std::filesystem;
    using bayu::base::file::read;
    using bayu::base::file::writeAtomically;
    using bayu::base::CryptographicHash;
    bayu::base::file::TemporaryDirectory fixture(fs::temp_directory_path().string(), "lapis-shortcut");
    if (!fixture.isValid())
        return 1;
    const auto applications = fs::path(fixture.path()) / "applications";
    const std::string package = "com.example.viewer";
    const auto upstream = applications / ("lapis." + package + ".desktop");
    const auto id = "lapis-manager.app." + CryptographicHash::hashHex(package, CryptographicHash::Algorithm::Sha256) + ".desktop";
    const auto shortcut = applications / id;
    const std::string original = "[Desktop Entry]\nType=Application\nName=Viewer\n"
        "Exec=/usr/bin/lapis app launch com.example.viewer\nStartupWMClass=waydroid.com.example.viewer\nNoDisplay=true\n";
    if (!writeAtomically(upstream.string(), original) ||
        readAppShortcut(applications, package).state != ShortcutState::Missing ||
        saveAppShortcut(applications, package, " ", {}) ||
        saveAppShortcut(applications, package, "Injected\nExec=/usr/bin/false", {}) ||
        saveAppShortcut(applications, "../viewer", "Viewer", {}) ||
        !saveAppShortcut(applications, package, "  Pembaca \\ PDF  ", "/home/demo/Icon files/viewer.png")) {
        std::fputs("Could not safely create the shortcut in its own namespace\n", stderr);
        return 1;
    }

    const auto saved = readAppShortcut(applications, package);
    const auto raw = read(shortcut.string());
    const auto entry = raw ? bayu::base::DesktopEntry::parse(id, shortcut.string(), *raw) : std::nullopt;
    if (saved.state != ShortcutState::Managed || saved.name != "Pembaca \\ PDF" || !entry ||
        entry->command() != std::vector<std::string>{"/usr/bin/lapis", "app", "launch", package} ||
        entry->startupWMClass != "waydroid.com.example.viewer" || entry->icon != "/home/demo/Icon files/viewer.png" ||
        !saveAppShortcut(applications, package, "Pembaca baru", {}) ||
        readAppShortcut(applications, package).name != "Pembaca baru" || !removeAppShortcut(applications, package) ||
        readAppShortcut(applications, package).state != ShortcutState::Missing) {
        std::fputs("Shortcut metadata, update, or removal incorrect\n", stderr);
        return 1;
    }

    if (!writeAtomically(shortcut.string(), original) ||
        saveAppShortcut(applications, package, "Viewer", {}) || removeAppShortcut(applications, package) ||
        read(shortcut.string()) != original || !fs::remove(shortcut))
        return 1;
    fs::create_symlink(upstream, shortcut);
    if (saveAppShortcut(applications, package, "Viewer", {}) || removeAppShortcut(applications, package) ||
        read(upstream.string()) != original) {
        std::fputs("An unmanaged desktop entry was changed\n", stderr);
        return 1;
    }
}
