// SPDX-License-Identifier: MIT

#pragma once

#include <string>
#include <vector>

#include "base/process.h"
#include "ui/scroll_view.h"

class RuntimeController;

namespace bayu::ui {
class Button;
class ComboBox;
class Label;
class TextArea;
class TextField;
}

class DebugPage : public bayu::ui::ScrollView
{
public:
    DebugPage(bayu::base::EventLoop& loop, RuntimeController& runtime);
    void enter();
    void updateControls();

private:
    enum class Job { Idle, AppId, Services, Call };

    bool ready() const;
    void start(Job job, const std::vector<std::string>& args, bool privileged);
    void setStatus(bayu::ui::Label& label, std::string text, bool error = false);
    void finished(int code, bool crashed);

    RuntimeController& m_runtime;
    bayu::base::Process m_process;
    Job m_job = Job::Idle;
    bayu::ui::Button* m_shell;
    bayu::ui::Button* m_list;
    bayu::ui::Button* m_appId;
    bayu::ui::Button* m_call;
    bayu::ui::Label* m_runtimeStatus;
    bayu::ui::Label* m_shellStatus;
    bayu::ui::Label* m_appIdResult;
    bayu::ui::Label* m_servicesStatus;
    bayu::ui::Label* m_binderStatus;
    bayu::ui::TextField* m_package;
    bayu::ui::TextField* m_service;
    bayu::ui::TextField* m_interface;
    bayu::ui::TextField* m_code;
    bayu::ui::TextArea* m_args;
    bayu::ui::ComboBox* m_result;
    bayu::ui::TextArea* m_servicesOutput;
    bayu::ui::TextArea* m_output;
};
