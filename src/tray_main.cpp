// SPDX-License-Identifier: MIT

#include "tray_ids.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <utility>

#include "base/dbus.h"
#include "base/event_loop.h"
#include "base/process.h"
#include "base/timer.h"
#include "monitor_metrics.h"
#include "runtime_controller.h"
#include "tray_notification.h"
#include "tray_windows.h"

namespace {

using namespace bayu::base;
using namespace bayu::base::dbus;
using namespace std::chrono_literals;

constexpr char watcherService[] = "org.kde.StatusNotifierWatcher";
constexpr char watcherPath[] = "/StatusNotifierWatcher";
constexpr char itemInterface[] = "org.kde.StatusNotifierItem";
constexpr char itemPath[] = "/StatusNotifierItem";
constexpr char menuInterface[] = "com.canonical.dbusmenu";
constexpr char menuPath[] = "/Menu";
constexpr char systemd[] = "org.freedesktop.systemd1";
constexpr char androidUnit[] = "/org/freedesktop/systemd1/unit/lapis_2dandroid_2eservice";
constexpr char androidService[] = "lapis-android.service";
constexpr char cgroupRoot[] = "/sys/fs/cgroup";
constexpr char windowDebug[] = "org.bayu.WindowDebug1";
constexpr char summaryTitle[] = "x-bayu-summary-title";
constexpr char summaryRole[] = "x-bayu-summary-role";
constexpr char summaryReading[] = "x-bayu-summary-value";
constexpr char summaryTone[] = "x-bayu-summary-tone";

using Icon = std::tuple<int32_t, int32_t, std::vector<uint8_t>>;
using ToolTip = std::tuple<std::string, std::vector<Icon>, std::string, std::string>;
using Layout = std::tuple<int32_t, VariantMap, std::vector<Variant>>;
using MenuEvent = std::tuple<int32_t, std::string, Variant, uint32_t>;
using UpdatedMenuItems = std::vector<std::tuple<int32_t, VariantMap>>;
using RemovedMenuProperties = std::vector<std::tuple<int32_t, std::vector<std::string>>>;

enum MenuId : int32_t {
    Root, State, Cpu, Memory, Windows, Separator, LiveMonitor, Start, Pause, Resume, Open, Quit,
};

constexpr std::array summaryRows{State, Cpu, Memory, Windows};
constexpr auto monitorDuration = 30s;

class Tray
{
public:
    Tray(EventLoop& loop, Connection& session, std::string program)
        : m_loop(loop), m_session(session), m_program(std::move(program)), m_runtime(loop),
          m_summaryTimer(&loop), m_liveTimer(&loop), m_notification(session),
          m_item(&session, itemPath, itemInterface), m_menu(&session, menuPath, menuInterface)
    {
        m_runtime.onChanged = [this] {
            m_item.emitPropertiesChanged({"Status", "ToolTip"});
            m_item.emitSignal("NewToolTip");
            m_item.emitSignal("NewStatus", status());
            m_menu.emitSignal("LayoutUpdated", ++m_revision, int32_t{Root});
            publishSummaryChanges();
        };
        m_summaryTimer.setSingleShot(true);
        m_summaryTimer.onTimeout = [this] { finishSummary(); };
        m_liveTimer.onTimeout = [this] {
            if (m_notification.isShowing() && MonitorClock::now() >= m_monitorDeadline)
                m_notification.close();
            if (m_liveHost.empty() && !m_notification.isShowing())
                return;
            sampleCounters();
            readWindows();
            publishSummaryChanges();
        };
        m_notification.onChanged = [this] {
            updateSampling();
            m_menu.emitSignal("LayoutUpdated", ++m_revision, int32_t{Root});
        };
        m_notification.onOpen = [this] { openWindow(); };
    }

    bool start()
    {
        if (!publishItem() || !publishMenu())
            return false;

        m_notification.watch();
        m_watcher = m_session.watchName(watcherService, [this](const std::string& owner) {
            if (owner.empty())
                return;
            Proxy watcher(&m_session, watcherService, watcherPath, watcherService);
            watcher.setTimeout(2s);
            if (!watcher.call("RegisterStatusNotifierItem", std::string(itemPath)))
                std::fputs("Lapis Manager: tray registration failed\n", stderr);
        });
        m_sessionChanges = systemdChanges(m_session, "/org/freedesktop/systemd1/unit/lapis_2dsession_2eservice");
        m_sessionSubscription = subscribeSystemd(m_session);
        if (auto* system = Connection::system(&m_loop)) {
            m_systemChanges = systemdChanges(*system, androidUnit);
            m_systemSubscription = subscribeSystemd(*system);
            Proxy unit(system, systemd, androidUnit, "org.freedesktop.systemd1.Service");
            unit.setTimeout(1s);
            m_cgroupRequest = unit.getPropertyAsync("ControlGroup", [this](const Reply& reply) {
                const auto value = reply.value<Variant>();
                if (!value)
                    return;
                const std::filesystem::path path(value->value<std::string>());
                if (path.is_absolute() && path.filename() == androidService && path.lexically_normal() == path)
                    m_cgroup = std::filesystem::path(cgroupRoot) / path.relative_path();
            });
        }
        m_runtime.refresh();
        return true;
    }

private:
    PendingCall subscribeSystemd(Connection& connection)
    {
        Proxy manager(&connection, systemd, "/org/freedesktop/systemd1", "org.freedesktop.systemd1.Manager");
        manager.setTimeout(2s);
        return manager.callAsync("Subscribe", [](const Reply&) {});
    }

    Match systemdChanges(Connection& connection, const char* path)
    {
        return connection.subscribe({.sender = systemd, .path = path, .pathNamespace = {},
                .interface = "org.freedesktop.DBus.Properties", .member = "PropertiesChanged", .arg0 = {}},
            [this](const Message&) {
                if (m_refreshTimer)
                    return;
                m_refreshTimer = m_loop.startTimer(200ms, false, [this] {
                    m_refreshTimer = 0;
                    m_runtime.refresh();
                });
            });
    }

    bool publishItem()
    {
        m_item.addProperty("Category", [] { return std::string("SystemServices"); });
        m_item.addProperty("Id", [] { return std::string("lapis-manager"); });
        m_item.addProperty("Title", [] { return std::string("Lapis Manager"); });
        m_item.addProperty("Status", [this] { return status(); });
        m_item.addProperty("IconName", [] { return std::string("phone-symbolic"); });
        m_item.addProperty("AttentionIconName", [] { return std::string("dialog-warning-symbolic"); });
        m_item.addProperty("ItemIsMenu", [] { return true; });
        m_item.addProperty("Menu", [] { return ObjectPath{menuPath}; });
        m_item.addProperty("ToolTip", [this] {
            return ToolTip{"phone-symbolic", {}, "Lapis Manager", stateLabel()};
        });
        m_item.addMethod("Activate", [](int32_t, int32_t) {});
        m_item.addMethod("SecondaryActivate", [this](int32_t, int32_t) { openWindow(); });
        m_item.addMethod("ProvideXdgActivationToken", [this](std::string token) { m_token = std::move(token); });
        m_item.addSignal("NewStatus", "s");
        m_item.addSignal("NewToolTip", "");
        return m_item.publish();
    }

    bool publishMenu()
    {
        m_menu.addProperty("Version", [] { return uint32_t{4}; });
        m_menu.addProperty("TextDirection", [] { return std::string("ltr"); });
        m_menu.addProperty("Status", [] { return std::string("normal"); });
        m_menu.addProperty("IconThemePath", [] { return std::vector<std::string>{}; });
        m_menu.addMethod("GetLayout", [this](int32_t parent, int32_t depth, const std::vector<std::string>& names) {
            std::vector<Variant> children;
            if (parent == Root && depth != 0)
                for (int32_t id = State; id <= Quit; ++id)
                    children.emplace_back(Layout{id, menuProperties(id, names), {}});
            return std::tuple{m_revision, Layout{parent, menuProperties(parent, names), std::move(children)}};
        });
        m_menu.addMethod("GetGroupProperties", [this](const std::vector<int32_t>& ids, const std::vector<std::string>& names) {
            std::vector<std::tuple<int32_t, VariantMap>> result;
            for (const auto id : ids)
                result.emplace_back(id, menuProperties(id, names));
            return result;
        });
        m_menu.addMethod("GetProperty", [this](int32_t id, const std::string& key) {
            const auto properties = menuProperties(id, {});
            const auto found = properties.find(key);
            return found == properties.end() ? Variant(std::string{}) : found->second;
        });
        m_menu.addMethod("AboutToShow", "i", "b", [this](MethodCall& call) { prepareSummary(call); });
        m_menu.addMethod("Event", "isvu", "", [this](MethodCall& call) {
            MenuEvent event;
            if (std::apply([&](auto&... args) { return call.read(args...); }, event))
                menuEvent(event, call.message().sender());
            call.reply();
        });
        m_menu.addMethod("EventGroup", "a(isvu)", "ai", [this](MethodCall& call) {
            std::vector<MenuEvent> events;
            if (call.read(events)) {
                const auto sender = call.message().sender();
                for (const auto& event : events)
                    menuEvent(event, sender);
            }
            call.reply(std::vector<int32_t>{});
        });
        m_menu.addSignal("LayoutUpdated", "ui");
        m_menu.addSignal("ItemsPropertiesUpdated", "a(ia{sv})a(ias)");
        return m_menu.publish();
    }

    void menuEvent(const MenuEvent& event, const std::string& sender)
    {
        const auto& [id, name, data, timestamp] = event;
        if (name == "clicked") {
            activate(id);
        } else if (id == Root && sender.starts_with(':')) {
            if (name == "opened" && sender != m_liveHost) {
                m_liveHost = sender;
                m_liveHostWatch = m_session.watchName(sender, [this](const std::string& owner) {
                    if (owner.empty())
                        stopLiveSummary();
                });
                if (!m_liveHost.empty()) {
                    for (std::size_t i = 0; i < summaryRows.size(); ++i)
                        m_liveValues[i] = summaryValue(summaryRows[i]);
                    updateSampling();
                }
            } else if (name == "closed" && sender == m_liveHost) {
                stopLiveSummary();
            }
        }
    }

    void stopLiveSummary()
    {
        m_liveHost.clear();
        m_liveHostWatch = {};
        updateSampling();
    }

    void updateSampling()
    {
        if (!m_liveHost.empty() || m_notification.isShowing()) {
            if (!m_liveTimer.isActive())
                m_liveTimer.start(1s);
            return;
        }
        m_liveTimer.stop();
        if (!m_prepare)
            m_windowsRequest.reset();
    }

    void prepareSummary(MethodCall& call)
    {
        int32_t id{};
        if (!call.read(id) || id != Root || m_prepare) {
            call.reply(false);
            return;
        }
        m_prepare = call;
        m_history.suspend();
        m_history.record(readMonitorCounters(m_cgroup), MonitorClock::now());
        readWindows();
        // Bayu waits up to 250 ms for the menu. Sample CPU once within that window.
        m_summaryTimer.start(110ms);
    }

    void readWindows()
    {
        Proxy windows(&m_session, windowDebug, "/org/bayu/WindowDebug1", windowDebug);
        windows.setTimeout(80ms);
        m_windowsRequest = windows.callAsync("ListWindows", [this](const Reply& reply) {
            const auto json = reply.value<std::string>();
            m_androidWindows = json ? countTrayAndroidWindows(*json) : std::nullopt;
            publishSummaryChanges();
            if (m_notification.isShowing())
                showMonitorReading();
        });
        if (m_windowsRequest.isNull()) {
            m_androidWindows.reset();
            if (m_notification.isShowing())
                showMonitorReading();
        }
    }

    void finishSummary()
    {
        sampleCounters();
        m_prepare->reply(true);
        m_prepare.reset();
    }

    void sampleCounters()
    {
        m_counters = readMonitorCounters(m_cgroup);
        m_history.record(m_counters, MonitorClock::now());
        m_cpu = m_history.points().empty() ? std::nullopt :
            m_history.points().back().values[static_cast<std::size_t>(Metric::Cpu)];
    }

    void toggleLiveMonitor()
    {
        if (m_notification.isShowing()) {
            m_notification.close();
            return;
        }
        m_monitorDeadline = MonitorClock::now() + monitorDuration;
        sampleCounters();
        showMonitorReading();
        if (m_notification.isShowing())
            readWindows();
    }

    void showMonitorReading()
    {
        const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(m_monitorDeadline - MonitorClock::now());
        if (remaining <= 0ms) {
            m_notification.close();
            return;
        }
        const auto state = m_runtime.hasError() ? "Status Android tidak tersedia" :
            m_runtime.busy() ? "Memeriksa Android…" : stateLabel();
        m_notification.show(state + "\nCPU " + summaryValue(Cpu) + " · RAM " +
            summaryValue(Memory) + "\nJendela Android " + summaryValue(Windows),
            static_cast<std::int32_t>(remaining.count()));
    }

    std::string summaryValue(int32_t id) const
    {
        switch (id) {
        case State: return stateLabel();
        case Cpu: return m_cpu && m_counters.state == MonitorState::Running ?
            formatMonitorNumber(*m_cpu, 2) + " inti" : "—";
        case Memory: return m_counters.memoryBytes ?
            formatMonitorBytes(static_cast<double>(*m_counters.memoryBytes)) : "—";
        case Windows: return m_runtime.status().state == RuntimeState::Stopped ? "0" :
            m_androidWindows ? std::to_string(*m_androidWindows) : "—";
        default: return {};
        }
    }

    VariantMap summaryProperties(int32_t id, const std::string& value) const
    {
        switch (id) {
        case State: {
            const auto state = m_runtime.status().state;
            const auto tone = m_runtime.busy() ? "neutral" : m_runtime.hasError() ? "error" :
                state == RuntimeState::Running ? "active" : state == RuntimeState::Frozen ? "paused" : "neutral";
            return {{"label", value}, {summaryTone, std::string(tone)}};
        }
        case Cpu: return {{"label", "CPU · " + value}, {summaryReading, value}};
        case Memory: return {{"label", "RAM · " + value}, {summaryReading, value}};
        case Windows: return {{"label", "Jendela Android · " + value}, {summaryReading, value}};
        default: return {};
        }
    }

    void publishSummaryChanges()
    {
        if (m_liveHost.empty())
            return;
        UpdatedMenuItems updated;
        for (std::size_t i = 0; i < summaryRows.size(); ++i) {
            const auto value = summaryValue(summaryRows[i]);
            if (value == m_liveValues[i])
                continue;
            m_liveValues[i] = value;
            updated.emplace_back(summaryRows[i], summaryProperties(summaryRows[i], value));
        }
        if (!updated.empty())
            m_menu.emitSignal("ItemsPropertiesUpdated", updated, RemovedMenuProperties{});
    }

    std::string status() const
    {
        return m_runtime.hasError() ? "NeedsAttention" : "Active";
    }

    std::string stateLabel() const
    {
        if (m_runtime.busy())
            return m_runtime.message().empty() ? "Memeriksa Android…" : m_runtime.message();
        if (m_runtime.hasError())
            return m_runtime.message();
        switch (m_runtime.status().state) {
        case RuntimeState::Running: return "Android berjalan";
        case RuntimeState::Stopped: return "Android berhenti";
        case RuntimeState::Frozen: return "Android dijeda";
        case RuntimeState::Unknown: return "Status Android belum diketahui";
        }
        return {};
    }

    VariantMap menuProperties(int32_t id, const std::vector<std::string>& names) const
    {
        VariantMap properties;
        const auto entry = [&](std::string label, std::string icon, bool enabled = true, bool visible = true) {
            properties = {{"label", label}, {"icon-name", icon}, {"enabled", enabled}, {"visible", visible}};
        };
        const auto metric = [&](const char* title, const char* icon) {
            properties = summaryProperties(id, summaryValue(id));
            properties.emplace("icon-name", std::string(icon));
            properties.emplace("enabled", false);
            properties.emplace(summaryRole, std::string("metric"));
            properties.emplace(summaryTitle, std::string(title));
        };
        switch (id) {
        case Root: properties = {{"children-display", std::string("submenu")}, {summaryTitle, std::string("Lapis Manager")}}; break;
        case State:
            properties = summaryProperties(id, summaryValue(id));
            properties.emplace("icon-name", std::string("phone-symbolic"));
            properties.emplace("enabled", false);
            properties.emplace(summaryRole, std::string("status"));
            break;
        case Cpu: metric("CPU", "cpu-symbolic"); break;
        case Memory: metric("RAM", "ram-symbolic"); break;
        case Windows: metric("Jendela", "view-grid-symbolic"); break;
        case Separator: properties = {{"type", std::string("separator")}}; break;
        case LiveMonitor:
            entry(m_notification.isShowing() ? "Hentikan pantauan" : "Pantau langsung · 30 detik",
                "utilities-system-monitor-symbolic", m_notification.isAvailable());
            break;
        case Start: entry("Mulai Android", "media-playback-start-symbolic",
            m_runtime.canPerform(RuntimeAction::Start), m_runtime.status().state == RuntimeState::Stopped); break;
        case Pause: entry("Jeda Android", "media-playback-pause-symbolic",
            m_runtime.canPerform(RuntimeAction::Freeze), m_runtime.status().state == RuntimeState::Running); break;
        case Resume: entry("Lanjutkan Android", "media-playback-start-symbolic",
            m_runtime.canPerform(RuntimeAction::Resume), m_runtime.status().state == RuntimeState::Frozen); break;
        case Open:
            entry("Buka Lapis Manager", "window-new-symbolic");
            properties.emplace(summaryRole, std::string("primary"));
            break;
        case Quit:
            entry("Quit App", "application-exit-symbolic");
            properties.emplace(summaryRole, std::string("secondary"));
            break;
        }
        if (!names.empty())
            std::erase_if(properties, [&](const auto& item) {
                return std::find(names.begin(), names.end(), item.first) == names.end();
            });
        return properties;
    }

    void activate(int32_t id)
    {
        switch (id) {
        case LiveMonitor: toggleLiveMonitor(); break;
        case Open: openWindow(); break;
        case Start: m_runtime.perform(RuntimeAction::Start); break;
        case Pause: m_runtime.perform(RuntimeAction::Freeze); break;
        case Resume: m_runtime.perform(RuntimeAction::Resume); break;
        case Quit: quitManager(); break;
        default: break;
        }
    }

    void openWindow()
    {
        const auto token = std::exchange(m_token, {});
        Proxy window(&m_session, tray::windowService, tray::windowPath, tray::windowService);
        window.setTimeout(1s);
        if (window.call("Activate", token))
            return;
        if (token.empty())
            Process::startDetached(m_program);
        else
            Process::startDetached("/usr/bin/env", {"XDG_ACTIVATION_TOKEN=" + token, m_program});
    }

    void quitManager()
    {
        m_notification.close();
        Proxy window(&m_session, tray::windowService, tray::windowPath, tray::windowService);
        window.setTimeout(1s);
        window.call("Quit");
        m_loop.post([this] { m_loop.quit(); });
    }

    EventLoop& m_loop;
    Connection& m_session;
    std::string m_program;
    RuntimeController m_runtime;
    Timer m_summaryTimer;
    Timer m_liveTimer;
    TrayNotification m_notification;
    MonitorClock::time_point m_monitorDeadline;
    std::optional<MethodCall> m_prepare;
    std::string m_liveHost;
    NameWatch m_liveHostWatch;
    std::array<std::string, summaryRows.size()> m_liveValues;
    PendingCall m_cgroupRequest;
    PendingCall m_windowsRequest;
    std::filesystem::path m_cgroup = std::filesystem::path(cgroupRoot) / "machine.slice" / androidService;
    MonitorHistory m_history;
    MonitorCounters m_counters;
    std::optional<double> m_cpu;
    std::optional<std::size_t> m_androidWindows;
    Object m_item;
    Object m_menu;
    NameWatch m_watcher;
    Match m_sessionChanges;
    Match m_systemChanges;
    PendingCall m_sessionSubscription;
    PendingCall m_systemSubscription;
    uint32_t m_revision = 1;
    int m_refreshTimer = 0;
    std::string m_token;
};

} // namespace

int main()
{
    std::error_code error;
    const auto executable = std::filesystem::read_symlink("/proc/self/exe", error);
    if (error)
        return 1;
    EventLoop loop;
    auto* session = Connection::session(&loop);
    if (!session)
        return 1;
    if (!session->requestName(tray::service))
        return 0;

    Tray tray(loop, *session, (executable.parent_path() / "lapis-manager").string());
    if (!tray.start())
        return 1;
    return loop.run();
}
