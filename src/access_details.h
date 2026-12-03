// SPDX-License-Identifier: MIT

#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

enum class AdbState { Disconnected, Connected, Unauthorized, Offline, Unavailable };

std::string findAdb();
std::string lapisAdbTarget(const std::string& address);
AdbState lapisAdbState(std::string_view devices, std::string_view target);

struct MimeAssociation {
    std::string mimeType;
    std::string desktopId;
    std::string name;
    bool isDefault = false;
    bool isAdded = false;
    bool isExcluded = false;
    bool managed = false;
};

std::filesystem::path userApplicationsDirectory();
std::vector<std::string> desktopMimePaths();
std::vector<MimeAssociation> lapisMimeAssociations(const std::vector<std::string>& files,
    const std::filesystem::path& applications);
bool revokeManagedMimeAssociation(const std::filesystem::path& applications,
    const MimeAssociation& association);
