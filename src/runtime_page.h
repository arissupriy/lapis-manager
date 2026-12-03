// SPDX-License-Identifier: MIT

#pragma once

#include <array>

#include "ui/scroll_view.h"

class RuntimeController;

namespace bayu::ui {
class Button;
class Column;
class Label;
}

namespace design {
class ActionButton;
class Badge;
}

class RuntimePage : public bayu::ui::ScrollView
{
public:
    explicit RuntimePage(RuntimeController& runtime);
    void update();

private:
    RuntimeController& m_runtime;
    bayu::ui::Label* m_summary;
    design::Badge* m_state;
    bayu::ui::Label* m_feedback;
    bayu::ui::Button* m_refresh;
    bayu::ui::Button* m_start;
    design::ActionButton* m_pause;
    bayu::ui::Button* m_restart;
    bayu::ui::Button* m_stop;
    bayu::ui::Column* m_properties;
    std::array<bayu::ui::Label*, 3> m_values{};
};
