// SPDX-License-Identifier: MIT

#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include "access_details.h"
#include "base/process.h"
#include "ui/dialog_window.h"
#include "ui/scroll_view.h"

class RuntimeController;

namespace bayu::ui {
class Button;
class Column;
class Label;
}

class AccessPage : public bayu::ui::ScrollView
{
public:
    AccessPage(bayu::base::EventLoop& loop, RuntimeController& runtime);
    void enter();
    void updateRuntime();

private:
    enum class Job { Idle, Check, Connect, Disconnect };

    void start(Job job);
    void finished(int exitCode, bool crashed);
    void reloadAssociations();
    void confirmRevoke(const MimeAssociation& association);

    RuntimeController& m_runtime;
    bayu::base::Process m_process;
    std::unique_ptr<bayu::ui::DialogWindow> m_revokeDialog;
    Job m_job = Job::Idle;
    AdbState m_adbState = AdbState::Unavailable;
    bool m_checked = false;
    std::string m_adbProgram;
    std::string m_target;
    std::string m_jobTarget;
    std::string m_adbFeedback;
    std::filesystem::path m_applications;
    bayu::ui::Label* m_adbStatus;
    bayu::ui::Label* m_adbHint;
    bayu::ui::Button* m_check;
    bayu::ui::Button* m_connect;
    bayu::ui::Button* m_disconnect;
    bayu::ui::Label* m_folder;
    bayu::ui::Label* m_mimeStatus;
    bayu::ui::Column* m_mimeRows;
};
