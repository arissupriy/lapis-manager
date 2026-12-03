// SPDX-License-Identifier: MIT

#include "access_details.h"

#include <algorithm>
#include <cstdio>

#include "base/file.h"

int main()
{
    constexpr auto target = "192.168.240.112:5555";
    if (lapisAdbTarget("192.168.240.112") != target || !lapisAdbTarget("192.168.240.112:1234").empty() ||
        lapisAdbState("List of devices attached\nphone\tdevice\n192.168.240.112:5556\tdevice\n", target) !=
            AdbState::Disconnected ||
        lapisAdbState("192.168.240.112:5555\tdevice product:lapis\r\n", target) != AdbState::Connected ||
        lapisAdbState("192.168.240.112:5555\tunauthorized\n", target) != AdbState::Unauthorized ||
        lapisAdbState("192.168.240.112:5555\toffline\n", target) != AdbState::Offline) {
        std::fputs("ADB results must match the exact LAPIS address and transport state\n", stderr);
        return 1;
    }

    namespace fs = std::filesystem;
    using bayu::base::file::writeAtomically;
    bayu::base::file::TemporaryDirectory temporary(fs::temp_directory_path().string(), "lapis-access");
    if (!temporary.isValid())
        return 1;
    const fs::path root(temporary.path());
    const auto config = (root / "mimeapps.list").string();
    const auto applications = root / "applications";
    const auto manager = applications / "lapis-manager.mime.viewer.pdf.desktop";
    const auto elsewhere = applications / "lapis-manager.mime.other.desktop";
    const auto unmarked = applications / "lapis-manager.mime.unmarked.desktop";
    const auto android = applications / "lapis.com.example.viewer.desktop";
    const auto content = "[Desktop Entry]\nType=Application\nName=PDF Viewer\nExec=lapis-manager %f\n"
        "MimeType=application/pdf;\nX-Lapis-Manager-Mime=application/pdf\n";
    const std::string records = "[Default Applications]\r\n"
        "application/pdf=firefox.desktop;lapis.com.example.viewer.desktop;lapis-manager.mime.viewer.pdf.desktop;\n"
        "[Added Associations]\napplication/pdf=lapis.com.example.viewer.desktop;\n"
        "[Removed Associations]\nimage/png=lapis.com.example.viewer.desktop;\n"
        "[Other]\nimage/gif=lapis.com.example.viewer.desktop;\n";
    if (!writeAtomically(config, records) || !writeAtomically(manager.string(), content) ||
        !writeAtomically(unmarked.string(), "[Desktop Entry]\nType=Application\nName=Other\nMimeType=image/gif;\n") ||
        !writeAtomically(android.string(), "[Desktop Entry]\nType=Application\nName=Android Viewer\nExec=lapis\n"))
        return 1;
    fs::create_symlink(manager, elsewhere);

    const auto rows = lapisMimeAssociations({config, config}, applications);
    const auto managed = std::ranges::find_if(rows, [](const auto& row) { return row.managed; });
    const auto upstream = std::ranges::find_if(rows, [](const auto& row) { return row.isDefault; });
    if (rows.size() != 3 || managed == rows.end() || managed->name != "PDF Viewer" ||
        upstream == rows.end() || upstream->name != "Android Viewer" || !upstream->isAdded || upstream->managed ||
        std::ranges::count_if(rows, [](const auto& row) { return row.isExcluded; }) != 1) {
        std::fputs("MIME inventory must show LAPIS references and only verified Manager handlers\n", stderr);
        return 1;
    }
    auto changed = *managed;
    changed.mimeType = "image/png";
    auto symlink = *managed;
    symlink.desktopId = elsewhere.filename().string();
    if (revokeManagedMimeAssociation(applications, changed) || revokeManagedMimeAssociation(applications, symlink) ||
        revokeManagedMimeAssociation(applications, *upstream) || !revokeManagedMimeAssociation(applications, *managed) ||
        revokeManagedMimeAssociation(applications, *managed) || fs::exists(manager) || !fs::exists(android) ||
        bayu::base::file::read(config) != records || lapisMimeAssociations({config}, applications).size() != 2) {
        std::fputs("Revocation must remove only the matching Manager handler and hide its stale registration\n", stderr);
        return 1;
    }
}
