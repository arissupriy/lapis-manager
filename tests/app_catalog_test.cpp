// SPDX-License-Identifier: MIT

#include "app_catalog.h"

#include <cstdio>

int main()
{
    const auto apps = parseAppCatalog(
        "com.example.recorder                           Perekam Suara\r\n"
        "org.example.package_with_a_name_longer_than_the_column Browser Web\n"
        "com.example.recorder                           Aktivitas Lain\n"
        "com.example.unlabelled                         \n", false);
    if (apps.size() != 3 || apps[2].label != "Perekam Suara" ||
        apps[1].label != apps[1].package || apps[0].label != "Browser Web" ||
        !appMatches(apps[2], "  PEREKAM ") || !appMatches(apps[0], "PACKAGE_WITH") ||
        appMatches(apps[2], "Browser")) {
        std::fputs("Unexpected launchable catalog or search result\n", stderr);
        return 1;
    }

    const auto packages = parseAppCatalog(
        "com.example.camera                            34\n"
        "com.example.recorder                          9000000000\n"
        "lapis: invalid package response\n"
        "com.example.no_version\n"
        "com.example.non_numeric                       version\n", true);
    if (packages.size() != 2 || packages[0].package != "com.example.camera" ||
        packages[1].versionCode != "9000000000") {
        std::fputs("Unexpected installed package catalog\n", stderr);
        return 1;
    }
}
