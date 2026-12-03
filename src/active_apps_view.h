// SPDX-License-Identifier: MIT

#pragma once

#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "active_apps_metrics.h"
#include "base/thread_pool.h"
#include "ui/layout.h"

class AppDetailsDialog;

namespace bayu::ui {
class ComboBox;
class Label;
class ListView;
class TextField;
}

class ActiveAppsView : public bayu::ui::Column
{
public:
    ActiveAppsView();
    ~ActiveAppsView() override;

    void sample(const MonitorCounters& counters, const std::filesystem::path& group,
        const std::filesystem::path& cgroupRoot, const std::string& dataDirectory);
    void reset();

private:
    struct Presentation {
        std::string title;
        std::string icon;
    };

    void updateRows(bool scrollToTop = false);
    void setEmpty(std::string text);
    const Presentation& presentation(const AppGroup& group);
    void showDetails(std::string_view key);

    std::filesystem::path m_dataDirectory;
    std::filesystem::path m_groupPath;
    std::filesystem::path m_cgroupRoot;
    MonitorCounters m_session;
    std::filesystem::path m_launchers;
    std::map<std::string, Presentation> m_presentations;
    std::vector<AppGroup> m_groups;
    std::vector<std::size_t> m_visibleRows;
    ProcessScan m_previous{};
    MonitorClock::time_point m_lastScan{};
    std::uint64_t m_device = 0;
    std::uint64_t m_inode = 0;
    bayu::base::Job m_job;
    std::unique_ptr<AppDetailsDialog> m_dialog;

    bayu::ui::TextField* m_search;
    bayu::ui::ComboBox* m_sort;
    bayu::ui::View* m_table;
    bayu::ui::ListView* m_list;
    bayu::ui::Label* m_empty;
    bayu::ui::Label* m_footer;
};
