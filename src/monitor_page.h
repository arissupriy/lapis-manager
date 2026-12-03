// SPDX-License-Identifier: MIT

#pragma once

#include <array>
#include <filesystem>

#include "base/dbus.h"
#include "monitor_metrics.h"
#include "ui/scroll_view.h"

class MonitorGraph;

namespace bayu::base {
class EventLoop;
}

namespace bayu::ui {
class Label;
}

namespace design {
class Badge;
}

class MonitorPage : public bayu::ui::ScrollView
{
public:
    explicit MonitorPage(bayu::base::EventLoop& loop);
    ~MonitorPage() override;
    void setMonitoring(bool enabled);

private:
    struct MetricCard {
        bayu::ui::Label* value;
        bayu::ui::Label* range;
        MonitorGraph* graph;
    };

    void resolveCgroup();
    void sample();
    void present(const MonitorCounters& counters);

    bayu::base::EventLoop& m_loop;
    MonitorHistory m_history;
    std::filesystem::path m_group;
    MonitorClock::time_point m_lastLookup{};
    bayu::base::dbus::PendingCall m_lookup;
    int m_timer = 0;
    design::Badge* m_state;
    bayu::ui::Label* m_status;
    bayu::ui::Label* m_since;
    bayu::ui::Label* m_write;
    std::array<MetricCard, 3> m_cards{};
};
