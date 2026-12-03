// SPDX-License-Identifier: MIT

#include "active_apps_view.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <utility>

#include <unistd.h>

#include "app_catalog.h"
#include "design.h"
#include "ui/combo_box.h"
#include "ui/dialog_window.h"
#include "ui/icon.h"
#include "ui/label.h"
#include "ui/list_view.h"
#include "ui/text_area.h"
#include "ui/text_field.h"

namespace {

using namespace bayu::ui;
using namespace std::chrono_literals;

constexpr double cpuWidth = 97;
constexpr double detailsWidth = 101;

std::string cores(std::optional<double> value)
{
    if (!value)
        return "—";
    char buffer[48];
    std::snprintf(buffer, sizeof(buffer), "%.2f", *value);
    std::string number(buffer);
    std::replace(number.begin(), number.end(), '.', ',');
    return number + " inti";
}

std::string rss(std::optional<std::uint64_t> value)
{
    if (!value)
        return "—";
    char buffer[48];
    std::snprintf(buffer, sizeof(buffer), "%.1f", static_cast<double>(*value) / (1024 * 1024));
    std::string number(buffer);
    std::replace(number.begin(), number.end(), '.', ',');
    return number + " MiB";
}

std::filesystem::path applicationDirectory()
{
    if (const char* root = std::getenv("XDG_DATA_HOME"); root && root[0] == '/')
        return std::filesystem::path(root) / "applications";
    if (const char* home = std::getenv("HOME"); home && home[0] == '/')
        return std::filesystem::path(home) / ".local/share/applications";
    return {};
}

std::string desktopLabel(const std::filesystem::path& directory, const std::string& package)
{
    if (!directory.empty()) {
        std::ifstream file(directory / ("lapis." + package + ".desktop"));
        bool mainSection = false;
        for (std::string line; std::getline(file, line);) {
            if (line == "[Desktop Entry]")
                mainSection = true;
            else if (line.starts_with('[') && mainSection)
                break;
            if (mainSection && line.starts_with("Name=") && line.size() > 5 && line.size() <= 261)
                return line.substr(5);
        }
    }
    return package;
}

class ProcessRow : public Column
{
public:
    ProcessRow()
    {
        auto* row = addChild<Row>();
        row->setLayoutHints(design::fill);
        row->setMargins({design::spaceMedium, 0, design::spaceMedium, 0});
        row->setSpacing(design::spaceSmall);
        icon = row->addChild<ThemeIcon>("application-x-executable-symbolic", 24);

        auto* text = row->addChild<Column>();
        text->setLayoutHints(design::fillWidth);
        text->setSpacing(3);
        title = text->addChild<Label>();
        title->setElide(Label::Elide::Right);
        title->setWeight(650);
        detail = text->addChild<Label>();
        design::style(*detail, design::TextStyle::Secondary);
        detail->setElide(Label::Elide::Middle);
        cpu = row->addChild<Label>();
        cpu->setLayoutHints({.preferredWidth = cpuWidth, .margins = {}});
        cpu->setWeight(650);
        button = design::addButton(*row, "Detail", "document-properties-symbolic");
        button->setLayoutHints({.preferredWidth = detailsWidth, .margins = {}});
        addChild<design::Divider>()->setLayoutHints(design::fillWidth);
    }

    ThemeIcon* icon;
    Label* title;
    Label* detail;
    Label* cpu;
    Button* button;
};

} // namespace

ActiveAppsView::ActiveAppsView() : m_launchers(applicationDirectory())
{
    setMargins({design::pagePadding, design::spaceSmall, design::pagePadding, design::spaceMedium});
    setSpacing(design::spaceSmall);
    auto* tools = addChild<Row>();
    tools->setLayoutHints(design::fillWidth);
    tools->setSpacing(design::spaceSmall);
    m_search = tools->addChild<TextField>();
    m_search->setName("Cari aplikasi aktif");
    m_search->setPlaceholder("Cari aplikasi atau paket");
    m_search->setPlaceholderColor(ColorRecipe(design::Color::SecondaryText));
    m_search->setLayoutHints({.fillWidth = true, .preferredHeight = 42, .margins = {}});
    m_search->setSelectByMouse(true);
    m_search->setMaximumLength(255);
    m_search->onTextChanged = [this] { updateRows(true); };
    m_sort = tools->addChild<ComboBox>(std::vector<std::string>{"CPU tertinggi", "Nama A–Z"});
    m_sort->setName("Urutan aplikasi aktif");
    m_sort->setLayoutHints({.preferredWidth = 147, .preferredHeight = 42, .margins = {}});
    m_sort->onActivated = [this](int) { updateRows(true); };

    auto* table = addChild<design::Surface>();
    m_table = table;
    table->setLayoutHints(design::fill);
    table->setClipsChildren(true);
    table->setChildClipRadius(14);
    auto* headings = table->addChild<Row>();
    headings->setLayoutHints(design::fillWidth);
    headings->setMargins({design::spaceMedium, 9, design::spaceMedium, 9});
    headings->setSpacing(design::spaceSmall);
    auto* appHeading = headings->addChild<Label>("Aplikasi atau kelompok");
    appHeading->setLayoutHints(design::fillWidth);
    design::style(*appHeading, design::TextStyle::Secondary);
    auto* cpuHeading = headings->addChild<Label>("CPU");
    cpuHeading->setLayoutHints({.preferredWidth = cpuWidth, .margins = {}});
    design::style(*cpuHeading, design::TextStyle::Secondary);
    headings->addChild<View>()->setLayoutHints({.preferredWidth = detailsWidth, .margins = {}});
    table->addChild<design::Divider>()->setLayoutHints(design::fillWidth);
    m_list = table->addChild<ListView>();
    m_list->setName("Daftar aplikasi aktif");
    m_list->setLayoutHints(design::fill);
    m_list->setRowHeight(58);
    m_list->createItem = [] { return std::make_unique<ProcessRow>(); };
    m_list->bindItem = [this](View* item, std::size_t index) {
        auto& row = static_cast<ProcessRow&>(*item);
        const auto& group = m_groups[m_visibleRows[index]];
        const auto& app = presentation(group);
        row.icon->setIconName(app.icon);
        row.icon->setColor(app.icon.starts_with('/') ? std::nullopt : std::optional{ColorRecipe(design::Color::SecondaryText)});
        row.title->setText(app.title);
        row.title->setToolTip(app.title);
        const auto count = std::to_string(group.processes.size()) + " proses";
        row.detail->setText(group.kind == ProcessGroupKind::Package ? group.key + " · " + count : count);
        row.cpu->setText(cores(group.cores));
        row.button->setName("Detail " + app.title);
        row.button->onClicked = [this, key = group.key] { showDetails(key); };
    };

    auto* empty = addChild<design::Surface>();
    empty->setMargins(Margins::all(design::spaceMedium));
    m_empty = empty->addChild<Label>();
    m_empty->setWrap(true);
    design::style(*m_empty, design::TextStyle::Body);
    m_footer = addChild<Label>();
    m_footer->setWrap(true);
    design::style(*m_footer, design::TextStyle::Secondary);
    m_footer->setVisible(false);
    setEmpty("Mengukur proses Android…");
}

ActiveAppsView::~ActiveAppsView() = default;

void ActiveAppsView::reset()
{
    m_job.cancel();
    m_previous = {};
    m_groups.clear();
    m_lastScan = {};
    m_inode = 0;
    m_device = 0;
    m_footer->setVisible(false);
    updateRows();
}

void ActiveAppsView::sample(const MonitorCounters& counters, const std::filesystem::path& group,
    const std::filesystem::path& cgroupRoot, const std::string& dataDirectory)
{
    if (counters.state != MonitorState::Running && counters.state != MonitorState::Frozen) {
        if (m_inode || m_job.isPending())
            reset();
        setEmpty(counters.state == MonitorState::Stopped ? "Mulai Android dari Runtime untuk melihat proses aplikasi." :
            "Proses Android belum bisa dibaca.");
        return;
    }

    if (counters.inode != m_inode || counters.device != m_device) {
        reset();
        m_inode = counters.inode;
        m_device = counters.device;
        setEmpty("Mengukur proses Android…");
    }

    if (m_dataDirectory != dataDirectory) {
        m_dataDirectory = dataDirectory;
        m_presentations.clear();
        m_job.cancel();
        m_lastScan = {};
    }
    const auto now = MonitorClock::now();
    if (m_job.isPending() || now - m_lastScan < 1750ms)
        return;
    m_lastScan = now;
    m_job = bayu::base::runInThread([group, cgroupRoot, data = m_dataDirectory] {
        return readAppProcesses(group, cgroupRoot, "/proc", data);
    }, [this](ProcessScan scan) {
        m_groups = summarizeAppProcesses(scan, &m_previous, ::sysconf(_SC_CLK_TCK));
        m_previous = std::move(scan);
        updateRows();
    });
}

const ActiveAppsView::Presentation& ActiveAppsView::presentation(const AppGroup& group)
{
    auto [item, created] = m_presentations.try_emplace(group.key);
    if (!created)
        return item->second;
    auto& app = item->second;
    app.icon = "application-x-executable-symbolic";
    switch (group.kind) {
    case ProcessGroupKind::Package: {
        app.title = desktopLabel(m_launchers, group.key);
        std::error_code error;
        const auto icon = m_dataDirectory / "icons" / (group.key + ".png");
        if (!m_dataDirectory.empty() && std::filesystem::is_regular_file(icon, error))
            app.icon = icon.string();
        break;
    }
    case ProcessGroupKind::System:
        app.title = "Proses sistem Android";
        app.icon = "preferences-system-symbolic";
        break;
    case ProcessGroupKind::Shared:
        app.title = "UID bersama " + group.key.substr(4);
        app.icon = "system-users-symbolic";
        break;
    case ProcessGroupKind::Unknown:
        app.title = "Proses belum dipetakan";
        app.icon = "dialog-information-symbolic";
        break;
    }
    return app;
}

void ActiveAppsView::updateRows(bool scrollToTop)
{
    m_visibleRows.clear();
    for (std::size_t index = 0; index < m_groups.size(); ++index) {
        const auto& group = m_groups[index];
        const auto& app = presentation(group);
        if (appMatches({group.key, app.title, {}}, m_search->text()))
            m_visibleRows.push_back(index);
    }

    std::sort(m_visibleRows.begin(), m_visibleRows.end(), [this](std::size_t left, std::size_t right) {
        const auto& a = m_groups[left];
        const auto& b = m_groups[right];
        if (m_sort->currentIndex() == 0 && a.cores != b.cores)
            return a.cores > b.cores;
        return presentation(a).title < presentation(b).title;
    });

    m_list->setRowCount(m_visibleRows.size());
    if (scrollToTop && !m_visibleRows.empty())
        m_list->scrollToRow(0);
    m_list->reload();
    const auto packages = std::count_if(m_groups.begin(), m_groups.end(),
        [](const AppGroup& group) { return group.kind == ProcessGroupKind::Package; });
    if (!m_groups.empty()) {
        const bool measured = std::any_of(m_groups.begin(), m_groups.end(),
            [](const AppGroup& group) { return group.cores.has_value(); });
        m_footer->setText(std::to_string(packages) + " paket terpetakan · " +
            std::to_string(m_previous.processes.size()) + " proses" +
            (m_previous.hasPackageMap ? "" : " · peta paket belum tersedia") +
            (measured ? "" : " · Mengukur CPU…"));
        m_footer->setVisible(true);
    }
    if (m_visibleRows.empty())
        setEmpty(m_groups.empty() ? "Proses Android belum terdeteksi." : "Pencarian tidak menemukan hasil.");
    else {
        m_empty->parent()->setVisible(false);
        m_table->setVisible(true);
    }
}

void ActiveAppsView::setEmpty(std::string text)
{
    m_empty->setText(std::move(text));
    m_empty->parent()->setVisible(true);
    m_table->setVisible(false);
}

void ActiveAppsView::showDetails(std::string_view key)
{
    const auto group = std::find_if(m_groups.begin(), m_groups.end(),
        [key](const AppGroup& entry) { return entry.key == key; });
    if (group == m_groups.end())
        return;
    // Bayu releases the native window and its content when a dialog closes.
    if (!m_dialog || !m_dialog->window())
        m_dialog = std::make_unique<DialogWindow>(window(), "Detail proses", 470);
    m_dialog->setTitle(presentation(*group).title);
    auto* content = m_dialog->setContent<Column>();
    content->setMargins(Margins::all(design::spaceMedium));
    content->setSpacing(design::spaceSmall);
    if (!group->packages.empty()) {
        std::string ids;
        for (const auto& package : group->packages) {
            if (!ids.empty())
                ids += ", ";
            ids += package;
        }
        auto* names = content->addChild<Label>(std::move(ids));
        names->setWrap(true);
        names->setWrapAnywhere(true);
        design::style(*names, design::TextStyle::Secondary);
    }
    auto* hint = content->addChild<Label>("Sampel saat detail dibuka. RSS per proses mencakup memori bersama.");
    hint->setWrap(true);
    design::style(*hint, design::TextStyle::Secondary);

    auto processes = group->processes;
    std::stable_sort(processes.begin(), processes.end(), [](const ProcessReading& a, const ProcessReading& b) {
        return a.cores > b.cores;
    });
    std::string report;
    for (const auto& reading : processes) {
        const auto& process = reading.process;
        report += process.name + " · PID " + std::to_string(process.pid) + "\n";
        report += "CPU " + cores(reading.cores) + "    RSS " + rss(process.rssBytes) + "\n\n";
    }
    auto* data = content->addChild<TextArea>(std::move(report));
    data->setName("CPU dan RSS setiap proses");
    data->setReadOnly(true);
    data->setFont("monospace", 12, 400);
    data->setWrapMode(TextArea::WrapMode::Wrap);
    data->setLayoutHints({.fillWidth = true, .preferredHeight = 218, .margins = {}});
    m_dialog->show();
}
