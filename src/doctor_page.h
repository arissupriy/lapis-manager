// SPDX-License-Identifier: MIT

#pragma once

#include <functional>

#include "base/process.h"
#include "ui/layout.h"

namespace bayu::ui {
class Button;
class Label;
}

class DoctorPage : public bayu::ui::Column
{
public:
    explicit DoctorPage(bayu::base::EventLoop& loop);
    void run();
    std::function<void()> onImportRequested;

private:
    void showResults(int exitCode, bool crashed);

    bayu::ui::Button* m_run;
    bayu::ui::Button* m_import;
    bayu::ui::Label* m_summary;
    bayu::ui::Column* m_results;
    bayu::base::Process m_doctor;
};
