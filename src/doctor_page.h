// SPDX-License-Identifier: MIT

#pragma once

#include <functional>

#include "base/process.h"
#include "ui/layout.h"

class DiagnosticsPage;
class DebugPage;
class RuntimeController;

namespace bayu::ui {
class Button;
class Label;
}

class DoctorPage : public bayu::ui::Column
{
public:
    DoctorPage(bayu::base::EventLoop& loop, RuntimeController& runtime);
    void enter();
    void run();
    void updateRuntime();
    std::function<void()> onImportRequested;
    std::function<void()> onRuntimeRequested;
    std::function<void()> onAccessRequested;

private:
    void showResults(int exitCode, bool crashed);

    bayu::ui::Button* m_run;
    bayu::ui::Button* m_import;
    bayu::ui::Label* m_summary;
    bayu::ui::Column* m_results;
    DiagnosticsPage* m_diagnostics;
    DebugPage* m_debug;
    bayu::base::Process m_doctor;
};
