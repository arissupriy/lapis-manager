// SPDX-License-Identifier: MIT

#pragma once

namespace tray {

inline constexpr char service[] = "org.lapis_manager.Tray";
inline constexpr char windowService[] = "org.lapis_manager.Window";
inline constexpr char windowPath[] = "/org/lapis_manager/Window";
inline constexpr char executable[] = "lapis-manager-tray";
inline constexpr char summaryArgument[] = "--tray-summary";
inline constexpr int openFromSummary = 40;
inline constexpr int quitFromSummary = 41;

} // namespace tray
