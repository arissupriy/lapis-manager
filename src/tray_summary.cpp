// SPDX-License-Identifier: MIT

#include "tray_summary.h"

#include <unistd.h>

#include <charconv>
#include <cstdio>
#include <filesystem>
#include <string_view>

#include "base/dbus.h"
#include "base/event_loop.h"
#include "base/timer.h"
#include "design.h"
#include "monitor_metrics.h"
#include "tray_ids.h"
#include "tray_layout.h"
#include "ui/application.h"
#include "ui/icon.h"
#include "ui/keys.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/window.h"

namespace {

using namespace bayu::ui;
using namespace bayu::base::dbus;
using bayu::base::Timer;
using namespace std::chrono_literals;

constexpr char compositor[] = "org.bayu.WindowDebug1";
constexpr char compositorPath[] = "/org/bayu/WindowDebug1";
constexpr char cgroupRoot[] = "/sys/fs/cgroup";
constexpr char container[] = "lapis-android.service";
constexpr double cardWidth = 368;
constexpr double shadowMargin = 8;

class Card : public design::Surface
{
protected:
    void paint(Painter& painter) override
    {
        painter.drawShadow(localRect(), 14, 5, Color::rgb(0x101820).withAlpha(0.20), {0, 3});
        design::Surface::paint(painter);
    }
};

class MetricsBand : public Row
{
protected:
    void paint(Painter& painter) override
    {
        painter.fillRoundedRect(localRect(), 10, ColorRecipe(design::Color::Canvas).resolve());
    }
};

Label* addMetric(MetricsBand& row, const char* name)
{
    auto* column = row.addChild<Column>();
    column->setLayoutHints({.preferredWidth = 97, .margins = {}});
    column->setSpacing(4);
    design::style(*column->addChild<Label>(name), design::TextStyle::Secondary);
    auto* value = column->addChild<Label>("—");
    value->setFontSize(20);
    value->setWeight(700);
    value->setFontFeatures({{"tnum", 1}});
    value->setElide(Label::Elide::Right);
    return value;
}

class Summary
{
public:
    Summary(Application& app, TrayPoint click)
        : m_app(app), m_click(click), m_refresh(&app.loop()), m_reveal(&app.loop()), m_openTimeout(&app.loop())
    {
        m_window.setTitle("Ringkasan LAPIS");
        m_window.setAlwaysOnTop(true);
        m_window.setSkipTaskbar(true);
        m_window.setBackgroundColor(ColorRecipe(Color::fromArgb(0)));
        m_window.setTranslucentSubpixelText(false);
        m_window.resize({cardWidth + 2 * shadowMargin, 230});
        m_window.setFitsContentHeight(true);

        auto body = std::make_unique<Column>();
        body->setMargins(Margins::all(shadowMargin));
        auto* card = body->addChild<Card>();
        m_card = card;
        m_card->setOpacity(0);
        card->setMargins(Margins::all(design::spaceMedium));
        card->setSpacing(12);
        auto* heading = card->addChild<Row>();
        heading->setLayoutHints(design::fillWidth);
        heading->setSpacing(10);
        auto* mark = heading->addChild<design::Surface>(design::SurfaceType::HeroIcon);
        mark->setLayoutHints({.preferredWidth = 32, .preferredHeight = 32, .margins = {}});
        mark->setMargins(Margins::all(design::spaceSmall));
        mark->addChild<ThemeIcon>("phone-symbolic", 16)->setColor(ColorRecipe(design::Color::HeroText));
        auto* title = heading->addChild<Label>("Lapis Manager");
        title->setFontSize(17);
        title->setWeight(700);
        heading->addStretch();
        m_status = heading->addChild<design::Badge>("Memeriksa Android…");

        auto* stats = card->addChild<MetricsBand>();
        stats->setLayoutHints(design::fillWidth);
        stats->setMargins({12, 10, 12, 10});
        stats->setSpacing(10);
        m_cpu = addMetric(*stats, "CPU");
        m_ram = addMetric(*stats, "RAM");
        m_windows = addMetric(*stats, "Jendela");
        m_hint = card->addChild<Label>();
        design::style(*m_hint, design::TextStyle::Secondary);
        m_hint->setLayoutHints(design::fillWidth);
        m_hint->setWrap(true);
        m_hint->setVisible(false);
        card->addChild<design::Divider>()->setLayoutHints(design::fillWidth);

        auto* footer = card->addChild<Row>();
        footer->setLayoutHints(design::fillWidth);
        footer->setSpacing(design::spaceSmall);
        m_open = design::addButton(*footer, "Buka Lapis Manager", "go-next-symbolic", design::ActionTone::Primary);
        m_open->onClicked = [this] {
            if (m_opening)
                return;
            m_opening = true;
            m_openTimeout.start(600ms);
            m_window.requestActivationToken([this](const std::string& token) { finishOpen(token); });
        };
        footer->addStretch();
        design::addButton(*footer, "Quit App", "application-exit-symbolic")->onClicked = [this] {
            m_app.quit(tray::quitFromSummary);
        };
        m_window.setContentView(std::move(body));
        m_window.addShortcut(0, key::Escape, [this] { m_app.quit(); });
        m_window.onCloseRequested = [this] { m_app.quit(); };
        m_window.onActiveChanged = [this] {
            if (m_window.isActive())
                m_hadFocus = true;
            else if (m_hadFocus && m_shown && !m_opening)
                m_app.quit();
        };

        m_openTimeout.setSingleShot(true);
        m_openTimeout.onTimeout = [this] { finishOpen({}); };
        m_refresh.onTimeout = [this] { refresh(); };
        m_reveal.setSingleShot(true);
        m_reveal.onTimeout = [this] { reveal(); };
    }

    void show()
    {
        m_window.show();
        const auto token = m_app.takeActivationToken();
        if (!token.empty())
            m_window.activate(token);

        Proxy unit(Connection::system(), "org.freedesktop.systemd1",
            "/org/freedesktop/systemd1/unit/lapis_2dandroid_2eservice", "org.freedesktop.systemd1.Service");
        unit.setTimeout(1s);
        m_cgroupRequest = unit.getPropertyAsync("ControlGroup", [this](const Reply& reply) {
            const auto value = reply.value<Variant>();
            if (!value)
                return;
            const std::filesystem::path path(value->value<std::string>());
            if (path.is_absolute() && path.filename() == container && path.lexically_normal() == path)
                m_cgroup = std::filesystem::path(cgroupRoot) / path.relative_path();
        });
        m_refresh.start(125ms);
        m_reveal.start(650ms);
        refresh();
    }

private:
    void reveal()
    {
        if (m_shown)
            return;
        m_shown = true;
        m_reveal.stop();
        m_card->setOpacity(1);
        m_open->setFocus(FocusReason::Keyboard);
        m_refresh.start(1s);
    }

    void finishOpen(const std::string& token)
    {
        if (!m_opening)
            return;
        m_opening = false;
        m_openTimeout.stop();
        std::fputs(token.c_str(), stdout);
        m_app.quit(tray::openFromSummary);
    }

    void refresh()
    {
        const auto counters = readMonitorCounters(m_cgroup);
        m_history.record(counters, MonitorClock::now());
        m_state = counters.state;
        const char* hint = "";
        switch (m_state) {
        case MonitorState::Running:
            m_status->setStatus("Android berjalan", design::Tone::Success);
            break;
        case MonitorState::Frozen:
            m_status->setStatus("Android dijeda", design::Tone::Warning);
            hint = "RAM menunjukkan pemakaian saat Android dijeda.";
            break;
        case MonitorState::Stopped:
            m_status->setStatus("Android berhenti", design::Tone::Neutral);
            hint = "Mulai Android dari Lapis Manager.";
            break;
        case MonitorState::Unavailable:
            m_status->setStatus("Status tidak tersedia", design::Tone::Error);
            hint = "Periksa koneksi LAPIS di Runtime.";
            break;
        }
        m_hint->setText(hint);
        m_hint->setVisible(*hint != '\0');

        const auto cpu = m_history.points().empty() ? std::nullopt :
            m_history.points().back().values[static_cast<std::size_t>(Metric::Cpu)];
        m_cpu->setText(cpu && m_state == MonitorState::Running ? formatMonitorNumber(*cpu, 2) + " inti" : "—");
        m_ram->setText(counters.memoryBytes ? formatMonitorBytes(static_cast<double>(*counters.memoryBytes)) : "—");
        updateWindowCount();
        readWindows();
    }

    void updateWindowCount()
    {
        m_windows->setText(m_state == MonitorState::Stopped ? "0" :
            m_count && m_state != MonitorState::Unavailable ? std::to_string(*m_count) : "—");
    }

    void readWindows()
    {
        if (m_reading)
            return;
        auto* session = m_app.sessionBus();
        if (!session) {
            reveal();
            return;
        }
        Proxy bayu(session, compositor, compositorPath, compositor);
        bayu.setTimeout(800ms);
        m_reading = true;
        m_windowsRequest = bayu.callAsync("ListWindows", [this, session](const Reply& reply) {
            m_reading = false;
            const auto json = reply.value<std::string>();
            const auto snapshot = json ? readTraySnapshot(*json, m_app.applicationId(), m_click) : std::nullopt;
            m_count = snapshot ? std::optional(snapshot->androidWindows) : std::nullopt;
            updateWindowCount();

            if (m_placing || !snapshot || !snapshot->placement || snapshot->placement == m_placement)
                return;
            const auto owner = reply.message().sender();
            if (!owner.starts_with(':'))
                return;
            Proxy window(session, owner, compositorPath, compositor);
            window.setTimeout(500ms);
            const auto place = *snapshot->placement;
            m_placing = true;
            m_move = window.callAsync("MoveWindow", [this, session, owner, place](const Reply& reply) {
                m_placing = false;
                if (reply.value<bool>().value_or(false))
                    m_placement = place;
                reveal();
                if (!m_hadFocus && !m_window.isActive()) {
                    Proxy window(session, owner, compositorPath, compositor);
                    window.send("ActivateWindow", place.window);
                }
            }, place.window, static_cast<std::int32_t>(place.position.x), static_cast<std::int32_t>(place.position.y));
            if (m_move.isNull())
                m_placing = false;
        });
        if (m_windowsRequest.isNull())
            m_reading = false;
    }

    Application& m_app;
    TrayPoint m_click;
    Window m_window;
    Timer m_refresh;
    Timer m_reveal;
    Timer m_openTimeout;
    PendingCall m_cgroupRequest;
    PendingCall m_windowsRequest;
    PendingCall m_move;
    std::filesystem::path m_cgroup = std::filesystem::path(cgroupRoot) / "machine.slice" / container;
    MonitorHistory m_history;
    MonitorState m_state = MonitorState::Unavailable;
    std::optional<std::size_t> m_count;
    std::optional<TrayPlacement> m_placement;
    bool m_reading = false;
    bool m_placing = false;
    bool m_shown = false;
    bool m_hadFocus = false;
    bool m_opening = false;
    Card* m_card = nullptr;
    design::Badge* m_status = nullptr;
    Label* m_cpu = nullptr;
    Label* m_ram = nullptr;
    Label* m_windows = nullptr;
    Label* m_hint = nullptr;
    design::ActionButton* m_open = nullptr;
};

bool parseCoordinate(std::string_view text, int& value)
{
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    return error == std::errc{} && end == text.data() + text.size();
}

} // namespace

int showTraySummary(int argc, char** argv)
{
    TrayPoint click{};
    if (argc != 4 || !parseCoordinate(argv[2], click.x) || !parseCoordinate(argv[3], click.y))
        return 2;
    Application app(argc, argv);
    if (!app.hasConnection())
        return 1;
    app.setApplicationId("lapis-manager.tray-summary." + std::to_string(getpid()));
    design::installTheme();
    Summary summary(app, click);
    summary.show();
    return app.run();
}
