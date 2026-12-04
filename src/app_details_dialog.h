// SPDX-License-Identifier: MIT

#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "active_apps_metrics.h"
#include "base/dbus.h"
#include "base/process.h"
#include "base/timer.h"
#include "ui/dialog_window.h"
#include "window_presets.h"

namespace bayu::ui {
class Button;
class ComboBox;
class Label;
class TextArea;
}

struct AppDetailsTarget {
    AppGroup group;
    std::string title;
    std::string processReport;
    std::filesystem::path cgroup;
    std::filesystem::path cgroupRoot;
    MonitorCounters session;
};

class AppDetailsDialog
{
public:
    AppDetailsDialog(bayu::ui::Window& parent, AppDetailsTarget target);
    void show();
    void setSession(const MonitorCounters& session);

private:
    enum class Command { Idle, Open, Permissions, WindowId, Logs };

    struct ResizeRequest {
        std::uint64_t id;
        std::string owner;
        WindowSizePreset preset;
        int checks = 0;
    };

    void start(Command command, const char* program, const std::vector<std::string>& arguments);
    void finished(int exitCode, bool crashed);
    void reloadWindows();
    void fetchWindows();
    void applyPreset();
    void resizeWindow(const BayuWindow& window);
    void finishResize(std::string message, bool error = false);
    void collectLogs();
    void updateActions();
    bool runningSession() const;
    void status(bayu::ui::Label& label, std::string text, bool error = false);

    AppDetailsTarget m_target;
    bayu::ui::DialogWindow m_dialog;
    bayu::base::Process m_process;
    bayu::base::dbus::PendingCall m_windowRequest;
    bayu::base::Timer m_resizeTimer;
    Command m_command = Command::Idle;
    bool m_readingWindows = false;
    bool m_loadedWindows = false;
    std::string m_appId;
    std::string m_windowOwner;
    std::vector<BayuWindow> m_openWindows;
    std::optional<ResizeRequest> m_resize;
    bool m_windowProxy = false;
    std::vector<AppProcess> m_logChoices;
    std::optional<AppProcess> m_logTarget;

    bayu::ui::View* m_processPane;
    bayu::ui::View* m_windowsPane;
    bayu::ui::View* m_logsPane;
    bayu::ui::Button* m_open;
    bayu::ui::Button* m_permissions;
    bayu::ui::Button* m_reloadWindows;
    bayu::ui::Button* m_applyPreset;
    bayu::ui::Button* m_readLog;
    bayu::ui::Button* m_copyLog;
    bayu::ui::Label* m_runtimeStatus;
    bayu::ui::Label* m_actionStatus;
    bayu::ui::Label* m_windowStatus;
    bayu::ui::Label* m_logStatus;
    bayu::ui::ComboBox* m_logProcess;
    bayu::ui::ComboBox* m_preset;
    bayu::ui::TextArea* m_windows;
    bayu::ui::TextArea* m_logs;
};
