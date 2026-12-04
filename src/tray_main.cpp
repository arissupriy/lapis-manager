// SPDX-License-Identifier: MIT

#include "tray_ids.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <utility>

#include "base/dbus.h"
#include "base/event_loop.h"
#include "base/process.h"
#include "runtime_controller.h"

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

using Icon = std::tuple<int32_t, int32_t, std::vector<uint8_t>>;
using ToolTip = std::tuple<std::string, std::vector<Icon>, std::string, std::string>;
using Layout = std::tuple<int32_t, VariantMap, std::vector<Variant>>;
using MenuEvent = std::tuple<int32_t, std::string, Variant, uint32_t>;

enum MenuId : int32_t {
    Root, State, Open, Start, Pause, Resume, Refresh, Separator, Quit,
};

class Tray
{
public:
    Tray(EventLoop& loop, Connection& session, std::string program)
        : m_loop(loop), m_session(session), m_program(std::move(program)), m_runtime(loop), m_summary(&loop),
          m_item(&session, itemPath, itemInterface), m_menu(&session, menuPath, menuInterface)
    {
        m_runtime.onChanged = [this] {
            m_item.emitPropertiesChanged({"Status", "ToolTip"});
            m_item.emitSignal("NewToolTip");
            m_item.emitSignal("NewStatus", status());
            m_menu.emitSignal("LayoutUpdated", ++m_revision, int32_t{Root});
        };
        m_summary.onFinished = [this](int code, bool crashed) {
            if (crashed)
                return;
            if (code == tray::openFromSummary)
                openWindow(m_summary.standardOutput());
            else if (code == tray::quitFromSummary)
                quitManager();
        };
    }

    bool start()
    {
        if (!publishItem() || !publishMenu())
            return false;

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
            m_systemChanges = systemdChanges(*system, "/org/freedesktop/systemd1/unit/lapis_2dandroid_2eservice");
            m_systemSubscription = subscribeSystemd(*system);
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
        m_item.addProperty("ItemIsMenu", [] { return false; });
        m_item.addProperty("Menu", [] { return ObjectPath{menuPath}; });
        m_item.addProperty("ToolTip", [this] {
            return ToolTip{"phone-symbolic", {}, "Lapis Manager", stateLabel()};
        });
        m_item.addMethod("Activate", [this](int32_t x, int32_t y) { toggleSummary(x, y); });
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
        m_menu.addMethod("AboutToShow", [this](int32_t) {
            m_runtime.refresh();
            return false;
        });
        m_menu.addMethod("Event", [this](int32_t id, const std::string& event, const Variant&, uint32_t) {
            if (event == "clicked")
                activate(id);
        });
        m_menu.addMethod("EventGroup", [this](const std::vector<MenuEvent>& events) {
            for (const auto& event : events)
                if (std::get<1>(event) == "clicked")
                    activate(std::get<0>(event));
            return std::vector<int32_t>{};
        });
        m_menu.addSignal("LayoutUpdated", "ui");
        return m_menu.publish();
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
        switch (id) {
        case Root: properties = {{"children-display", std::string("submenu")}}; break;
        case State: entry(stateLabel(), "phone-symbolic", false); break;
        case Open: entry("Buka Lapis Manager", "window-new-symbolic"); break;
        case Start: entry("Mulai Android", "media-playback-start-symbolic",
            m_runtime.canPerform(RuntimeAction::Start), m_runtime.status().state == RuntimeState::Stopped); break;
        case Pause: entry("Jeda Android", "media-playback-pause-symbolic",
            m_runtime.canPerform(RuntimeAction::Freeze), m_runtime.status().state == RuntimeState::Running); break;
        case Resume: entry("Lanjutkan Android", "media-playback-start-symbolic",
            m_runtime.canPerform(RuntimeAction::Resume), m_runtime.status().state == RuntimeState::Frozen); break;
        case Refresh: entry("Perbarui status", "view-refresh-symbolic", !m_runtime.busy()); break;
        case Separator: properties = {{"type", std::string("separator")}}; break;
        case Quit: entry("Keluar dari tray", "application-exit-symbolic"); break;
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
        case Open: openWindow(); break;
        case Start: m_runtime.perform(RuntimeAction::Start); break;
        case Pause: m_runtime.perform(RuntimeAction::Freeze); break;
        case Resume: m_runtime.perform(RuntimeAction::Resume); break;
        case Refresh: m_runtime.refresh(); break;
        case Quit: m_loop.post([this] { m_loop.quit(); }); break;
        default: break;
        }
    }

    void openWindow(std::string token)
    {
        Proxy window(&m_session, tray::windowService, tray::windowPath, tray::windowService);
        window.setTimeout(1s);
        if (window.call("Activate", token))
            return;
        if (token.empty())
            Process::startDetached(m_program);
        else
            Process::startDetached("/usr/bin/env", {"XDG_ACTIVATION_TOKEN=" + token, m_program});
    }

    void openWindow()
    {
        openWindow(std::exchange(m_token, {}));
    }

    void toggleSummary(int32_t x, int32_t y)
    {
        auto token = std::exchange(m_token, {});
        if (m_summary.isRunning()) {
            m_summary.terminate();
            return;
        }
        m_summary.start("/usr/bin/env", {"XDG_ACTIVATION_TOKEN=" + token, m_program,
            tray::summaryArgument, std::to_string(x), std::to_string(y)});
    }

    void quitManager()
    {
        Proxy window(&m_session, tray::windowService, tray::windowPath, tray::windowService);
        window.setTimeout(1s);
        window.call("Quit");
        m_loop.post([this] { m_loop.quit(); });
    }

    EventLoop& m_loop;
    Connection& m_session;
    std::string m_program;
    RuntimeController m_runtime;
    Process m_summary;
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
