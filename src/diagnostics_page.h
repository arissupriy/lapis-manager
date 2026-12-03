// SPDX-License-Identifier: MIT

#pragma once

#include <functional>
#include <string>
#include <vector>

#include "base/process.h"
#include "ui/scroll_view.h"

class RuntimeController;

namespace bayu::ui {
class Button;
class Label;
class TextArea;
class TextField;
}

class DiagnosticsPage : public bayu::ui::ScrollView
{
public:
    DiagnosticsPage(bayu::base::EventLoop& loop, RuntimeController& runtime);
    void enter();
    void updateControls();
    std::function<void()> onRuntimeRequested;

private:
    enum class Job { Idle, Version, Property, Adb, Log };

    void start(Job job, const char* program, const std::vector<std::string>& args);
    void finished(int code, bool crashed);
    void showStatus(bayu::ui::Label& label, std::string text, bool error = false);
    bool ready() const;

    RuntimeController& m_runtime;
    bayu::base::Process m_process;
    Job m_job = Job::Idle;

    bayu::ui::Label* m_version;
    bayu::ui::Label* m_runtimeStatus;
    bayu::ui::Button* m_runtimeLink;
    bayu::ui::TextField* m_property;
    bayu::ui::Button* m_read;
    bayu::ui::Label* m_propertyResult;
    bayu::ui::Button* m_connect;
    bayu::ui::Label* m_adbResult;
    bayu::ui::Button* m_readLog;
    bayu::ui::Button* m_copyLog;
    bayu::ui::TextArea* m_logs;
    bayu::ui::Label* m_logResult;
};
