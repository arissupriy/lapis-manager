// SPDX-License-Identifier: MIT

#include "monitor_page.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

#include "active_apps_view.h"
#include "base/event_loop.h"
#include "design.h"
#include "runtime_controller.h"
#include "ui/color_provider.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/scroll_view.h"
#include "ui/segmented_control.h"

namespace {

using namespace bayu::ui;
using namespace std::chrono_literals;

constexpr char cgroupRoot[] = "/sys/fs/cgroup";
constexpr char service[] = "lapis-android.service";
constexpr char defaultCgroup[] = "machine.slice/lapis-android.service";
constexpr double kiB = 1024.0;
constexpr double giB = kiB * kiB * kiB;
constexpr auto primary = design::Color::ActionPrimaryFill;
constexpr auto secondary = design::Color::SuccessText;

const std::optional<double>& valueFor(const MonitorPoint& point, Metric metric)
{
    return point.values[static_cast<std::size_t>(metric)];
}

std::string decimal(double value, int precision)
{
    char text[48];
    std::snprintf(text, sizeof(text), "%.*f", precision, value);
    std::string formatted(text);
    std::replace(formatted.begin(), formatted.end(), '.', ',');
    return formatted;
}

std::string bytes(double value)
{
    constexpr std::array units{"B", "KiB", "MiB", "GiB", "TiB"};
    std::size_t unit = 0;
    while (value >= kiB && unit + 1 < units.size()) {
        value /= kiB;
        ++unit;
    }
    return decimal(value, unit && value < 10.0 ? 1 : 0) + " " + units[unit];
}

std::string timeLabel(std::chrono::seconds elapsed)
{
    const auto minutes = std::chrono::duration_cast<std::chrono::minutes>(elapsed);
    const auto seconds = elapsed - minutes;
    if (minutes == 0min)
        return std::to_string(seconds.count()) + " dtk lalu";
    if (seconds == 0s)
        return std::to_string(minutes.count()) + " mnt lalu";
    return std::to_string(minutes.count()) + " mnt " + std::to_string(seconds.count()) + " dtk lalu";
}

} // namespace

class MonitorGraph : public View
{
public:
    MonitorGraph(const MonitorHistory& history, Metric first, double floor, std::optional<Metric> second = {})
        : m_history(history), m_first(first), m_second(second), m_floor(floor), m_ceiling(floor)
    {
    }

    SizeF sizeHint() const override { return {0, 56}; }

    double updateScale()
    {
        double peak = m_floor;
        for (const auto& point : m_history.points()) {
            peak = std::max(peak, valueFor(point, m_first).value_or(0));
            if (m_second)
                peak = std::max(peak, valueFor(point, *m_second).value_or(0));
        }
        m_ceiling = m_floor * std::exp2(std::ceil(std::log2(peak / m_floor)));
        requestPaint();
        return m_ceiling;
    }

protected:
    void paint(Painter& painter) override
    {
        const auto size = localRect();
        const RectF plot{2, 3, size.width - 4, size.height - 6};
        if (plot.width <= 0 || plot.height <= 0)
            return;
        for (const double fraction : {0.0, 0.5, 1.0})
            painter.drawHorizontalLine(plot.x, plot.y + fraction * plot.height, plot.width, color(design::Color::Border));

        const auto& points = m_history.points();
        if (points.empty())
            return;
        const auto first = points.front().time;
        const auto span = std::max(1.0, std::chrono::duration<double>(points.back().time - first).count());

        const auto drawSeries = [&](Metric metric, Color stroke) {
            Path path;
            std::optional<MonitorClock::time_point> previous;
            std::optional<PointF> lastPoint;
            for (const auto& point : points) {
                const auto& value = valueFor(point, metric);
                if (!value) {
                    previous.reset();
                    continue;
                }
                const double elapsed = std::chrono::duration<double>(point.time - first).count();
                const PointF position{plot.x + plot.width * elapsed / span,
                    plot.bottom() - plot.height * *value / m_ceiling};
                if (previous && point.time - *previous <= MonitorHistory::maxGap)
                    path.lineTo(position);
                else
                    path.moveTo(position);
                previous = point.time;
                lastPoint = position;
            }
            painter.strokePath(path, stroke, 1.8);
            if (lastPoint && previous == points.back().time)
                painter.fillEllipse({lastPoint->x - 2, lastPoint->y - 2, 4, 4}, stroke);
        };

        drawSeries(m_first, color(primary));
        if (m_second)
            drawSeries(*m_second, color(secondary));
    }

private:
    const MonitorHistory& m_history;
    Metric m_first;
    std::optional<Metric> m_second;
    double m_floor;
    double m_ceiling;
};

MonitorPage::MonitorPage(bayu::base::EventLoop& loop, RuntimeController& runtime)
    : m_loop(loop), m_runtime(runtime), m_group(std::filesystem::path(cgroupRoot) / defaultCgroup)
{
    auto* headings = addChild<Column>();
    headings->setLayoutHints(design::fillWidth);
    headings->setMargins({design::pagePadding, design::spaceLarge, design::pagePadding, design::spaceSmall});
    headings->setSpacing(4);
    auto* header = headings->addChild<Row>();
    header->setLayoutHints(design::fillWidth);
    header->setSpacing(design::spaceSmall);
    auto* title = header->addChild<Label>("Monitor");
    title->setFontSize(28);
    title->setWeight(700);
    header->addStretch();
    auto* tabs = header->addChild<SegmentedControl>(std::vector<std::string>{"Kontainer", "Aplikasi Aktif"});
    tabs->setName("Tab Monitor");
    tabs->setContentHeight(33);
    tabs->setLayoutHints({.preferredWidth = 218, .margins = {}});
    m_state = header->addChild<design::Badge>("Belum tersedia");
    m_status = headings->addChild<Label>();
    m_status->setWrap(true);
    design::style(*m_status, design::TextStyle::Secondary);

    m_overview = addChild<ScrollView>();
    m_overview->setLayoutHints(design::fill);
    auto* body = m_overview->setContent<Column>();
    body->setMargins({design::pagePadding, 4, design::pagePadding, design::spaceMedium});
    body->setSpacing(12);

    const auto addMetric = [&](View& parent, std::size_t index, const char* name, Metric metric,
                               double floor, std::optional<Metric> second = {}) {
        auto* card = parent.addChild<design::Surface>();
        card->setLayoutHints({.fillWidth = true, .preferredWidth = 0, .margins = {}});
        card->setMargins({design::spaceMedium, 12, design::spaceMedium, 12});
        card->setSpacing(design::spaceSmall);
        auto* titleRow = card->addChild<Row>();
        titleRow->setLayoutHints(design::fillWidth);
        titleRow->setSpacing(design::spaceSmall);
        design::style(*titleRow->addChild<Label>(name), design::TextStyle::Section);
        titleRow->addStretch();
        auto* scale = titleRow->addChild<Label>();
        design::style(*scale, design::TextStyle::Secondary);

        auto* values = card->addChild<Row>();
        values->setLayoutHints(design::fillWidth);
        values->setSpacing(design::spaceMedium);
        auto* value = values->addChild<Label>("—");
        value->setFontSize(21);
        value->setWeight(650);
        if (second) {
            value->setFontSize(14);
            value->setColor(ColorRecipe(primary));
            m_write = values->addChild<Label>();
            m_write->setFontSize(14);
            m_write->setWeight(650);
            m_write->setColor(ColorRecipe(secondary));
        }

        auto* graph = card->addChild<MonitorGraph>(m_history, metric, floor, second);
        graph->setLayoutHints(design::fillWidth);
        m_cards[index] = {value, scale, graph};
    };

    auto* top = body->addChild<Row>();
    top->setSpacing(design::spaceMedium);
    top->setLayoutHints(design::fillWidth);
    addMetric(*top, 0, "CPU", Metric::Cpu, 1);
    addMetric(*top, 1, "RAM", Metric::Memory, giB);
    addMetric(*body, 2, "I/O disk", Metric::Read, kiB, Metric::Write);

    auto* time = body->addChild<Row>();
    time->setLayoutHints(design::fillWidth);
    m_since = time->addChild<Label>();
    design::style(*m_since, design::TextStyle::Secondary);
    time->addStretch();
    design::style(*time->addChild<Label>("Sekarang"), design::TextStyle::Secondary);
    m_activeApps = addChild<ActiveAppsView>();
    m_activeApps->setLayoutHints(design::fill);
    m_activeApps->setVisible(false);
    tabs->onCurrentChanged = [this](int index) {
        m_overview->setVisible(index == 0);
        m_activeApps->setVisible(index == 1);
        m_history.suspend();
        m_activeApps->reset();
        m_activeInode = 0;
        if (m_timer)
            sample();
    };
    showStatus(MonitorState::Unavailable);
    present({});
}

MonitorPage::~MonitorPage()
{
    setMonitoring(false);
}

void MonitorPage::setMonitoring(bool enabled)
{
    if (!enabled) {
        if (m_timer)
            m_loop.stopTimer(std::exchange(m_timer, 0));
        m_lookup.reset();
        m_history.suspend();
        m_activeApps->reset();
        m_activeInode = 0;
        return;
    }
    if (m_timer)
        return;
    m_timer = m_loop.startTimer(1s, true, [this] { sample(); });
    resolveCgroup();
    sample();
}

void MonitorPage::resolveCgroup()
{
    using namespace bayu::base::dbus;
    m_lastLookup = MonitorClock::now();
    auto* bus = Connection::system(&m_loop);
    if (!bus)
        return;
    Proxy unit(bus, "org.freedesktop.systemd1", "/org/freedesktop/systemd1/unit/lapis_2dandroid_2eservice",
        "org.freedesktop.systemd1.Service");
    unit.setTimeout(2s);
    m_lookup = unit.getPropertyAsync("ControlGroup", [this](const Reply& reply) {
        const auto value = reply.value<Variant>();
        if (!value)
            return;
        const auto path = std::filesystem::path(value->value<std::string>());
        if (!path.is_absolute() || path.filename() != service || path.lexically_normal() != path)
            return;
        const auto group = std::filesystem::path(cgroupRoot) / path.relative_path();
        if (m_group != group) {
            m_group = group;
            sample();
        }
    });
}

void MonitorPage::sample()
{
    const auto now = MonitorClock::now();
    std::error_code error;
    const auto counters = std::filesystem::exists(std::filesystem::path(cgroupRoot) / "cgroup.controllers", error)
        ? readMonitorCounters(m_group) : MonitorCounters{};
    if ((counters.state == MonitorState::Stopped || counters.state == MonitorState::Unavailable) &&
        now - m_lastLookup >= 5s)
        resolveCgroup();
    showStatus(counters.state);
    if (m_activeApps->isVisible()) {
        const bool changed = counters.inode != m_activeInode || counters.device != m_activeDevice;
        const bool missingData = m_runtime.status().dataDirectory.empty() && now - m_lastActiveLookup >= 5s;
        if (counters.inode && !m_runtime.busy() && (changed || missingData)) {
            m_lastActiveLookup = now;
            m_activeInode = counters.inode;
            m_activeDevice = counters.device;
            m_runtime.refresh();
        } else if (!counters.inode) {
            m_activeInode = 0;
        }
        const auto& status = m_runtime.status();
        const bool dataReady = !m_runtime.busy() &&
            (status.state == RuntimeState::Running || status.state == RuntimeState::Frozen);
        m_activeApps->sample(counters, m_group, cgroupRoot, dataReady ? status.dataDirectory : std::string{});
    } else {
        m_history.record(counters, now);
        present(counters);
    }
}

void MonitorPage::showStatus(MonitorState state)
{
    switch (state) {
    case MonitorState::Running:
        m_state->setStatus("Berjalan", design::Tone::Success);
        m_status->setText(m_activeApps->isVisible() ? "Penggunaan CPU per paket dan kelompok proses." :
            "Penggunaan sumber daya kontainer Android.");
        break;
    case MonitorState::Frozen:
        m_state->setStatus("Dijeda", design::Tone::Warning);
        m_status->setText("Android dijeda. Memori yang dipakai tetap tercatat.");
        break;
    case MonitorState::Stopped:
        m_state->setStatus("Berhenti", design::Tone::Neutral);
        m_status->setText("Grafik akan terisi saat Android dimulai dari Runtime.");
        break;
    case MonitorState::Unavailable:
        m_state->setStatus("Belum tersedia", design::Tone::Warning);
        m_status->setText("Data cgroup Android belum bisa dibaca.");
        break;
    }
}

void MonitorPage::present(const MonitorCounters& counters)
{
    const auto& points = m_history.points();
    const auto value = [&](Metric metric) -> std::optional<double> {
        if (points.empty() || counters.state == MonitorState::Unavailable)
            return std::nullopt;
        return valueFor(points.back(), metric);
    };
    const auto cpu = value(Metric::Cpu);
    const auto ram = value(Metric::Memory);
    const auto read = value(Metric::Read);
    const auto write = value(Metric::Write);

    m_cards[0].value->setText(cpu ? decimal(*cpu, 2) + " inti" : counters.usageUsec ? "Mengukur…" : "—");
    m_cards[1].value->setText(ram ? bytes(*ram) : "—");
    m_cards[2].value->setText(read ? "Baca " + bytes(*read) + "/dtk" : "Baca —");
    m_write->setText(write ? "Tulis " + bytes(*write) + "/dtk" : "Tulis —");

    m_cards[0].range->setText("0–" + decimal(m_cards[0].graph->updateScale(), 0) + " inti");
    m_cards[1].range->setText("0–" + bytes(m_cards[1].graph->updateScale()));
    m_cards[2].range->setText("0–" + bytes(m_cards[2].graph->updateScale()) + "/dtk");

    const auto span = points.size() < 2 ? 0s :
        std::chrono::duration_cast<std::chrono::seconds>(points.back().time - points.front().time);
    m_since->setText(span == 0s ? "Riwayat hingga 10 menit" : timeLabel(span));
}
