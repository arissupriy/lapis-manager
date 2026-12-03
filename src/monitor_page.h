// SPDX-License-Identifier: MIT

#pragma once

#include <array>
#include <filesystem>

#include "base/dbus.h"
#include "monitor_metrics.h"
#include "ui/layout.h"

class ActiveAppsView;
class MonitorGraph;
class RuntimeController;

namespace bayu::base {
class EventLoop;
}

namespace bayu::ui {
class Label;
class ScrollView;
}

namespace design {
class Badge;
}

class MonitorPage : public bayu::ui::Column
{
public:
    MonitorPage(bayu::base::EventLoop& loop, RuntimeController& runtime);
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
    void showStatus(MonitorState state);
    void present(const MonitorCounters& counters);

    bayu::base::EventLoop& m_loop;
    RuntimeController& m_runtime;
    MonitorHistory m_history;
    std::filesystem::path m_group;
    MonitorClock::time_point m_lastLookup{};
    MonitorClock::time_point m_lastActiveLookup{};
    bayu::base::dbus::PendingCall m_lookup;
    int m_timer = 0;
    std::uint64_t m_activeInode = 0;
    std::uint64_t m_activeDevice = 0;
    bayu::ui::ScrollView* m_overview;
    ActiveAppsView* m_activeApps;
    design::Badge* m_state;
    bayu::ui::Label* m_status;
    bayu::ui::Label* m_since;
    bayu::ui::Label* m_write;
    std::array<MetricCard, 3> m_cards{};
};
