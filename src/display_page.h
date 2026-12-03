// SPDX-License-Identifier: MIT

#pragma once

#include <array>
#include <functional>
#include <optional>
#include <string>

#include "base/process.h"
#include "display_settings.h"
#include "ui/scroll_view.h"

namespace bayu::ui {
class Button;
class ComboBox;
class Label;
class TextField;
}

class DisplayPage : public bayu::ui::ScrollView
{
public:
    explicit DisplayPage(bayu::base::EventLoop& loop);
    void refresh();
    std::function<void()> onRuntimeRequested;

private:
    enum class Job { Idle, Read, Save };

    struct Change {
        DisplayField field;
        std::string argument;
    };

    void readSettings();
    void save(DisplayField field);
    void finished(int exitCode, bool crashed);
    std::string selectedArgument(DisplayField field) const;
    bool hasDraft(DisplayField field) const;
    void updateControls();
    void showStatus(std::string message, bool error = false);

    bayu::base::Process m_process;
    Job m_job = Job::Idle;
    std::optional<DisplaySettings> m_saved;
    std::optional<Change> m_change;
    std::array<bool, 3> m_keepDraft{};
    bool m_restartNeeded = false;

    std::array<bayu::ui::ComboBox*, 3> m_choices{};
    std::array<bayu::ui::Button*, 3> m_save{};
    bayu::ui::View* m_settings;
    bayu::ui::View* m_dpiRow;
    bayu::ui::View* m_feedback;
    bayu::ui::TextField* m_dpi;
    bayu::ui::Label* m_scaleDetail;
    bayu::ui::Label* m_status;
    bayu::ui::Button* m_refresh;
    bayu::ui::Button* m_runtimeLink;
};
