// SPDX-License-Identifier: MIT

#include "tray_notification.h"

#include <chrono>
#include <utility>

namespace {

using namespace bayu::base::dbus;
using namespace std::chrono_literals;

constexpr char service[] = "org.freedesktop.Notifications";
constexpr char path[] = "/org/freedesktop/Notifications";

} // namespace

TrayNotification::TrayNotification(Connection& session)
    : m_session(session)
{
}

void TrayNotification::watch()
{
    m_watch = m_session.watchName(service, [this](const std::string& owner) {
        if (owner == m_owner)
            return;
        close();
        m_owner = owner;
        m_closed.reset();
        m_action.reset();
        if (!owner.empty()) {
            Proxy notifications(&m_session, owner, path, service);
            m_closed = notifications.onSignal("NotificationClosed", [this](const Message& message) {
                if (m_id && message.sender() == m_owner && message.argument<std::uint32_t>() == m_id) {
                    m_id = 0;
                    m_body.clear();
                    if (onChanged)
                        onChanged();
                }
            });
            m_action = notifications.onSignal("ActionInvoked", [this](const Message& message) {
                std::uint32_t id{};
                std::string action;
                if (!m_id || message.sender() != m_owner || !message.read(id, action) || id != m_id)
                    return;
                if (action == "open" || action == "stop") {
                    close();
                    if (action == "open" && onOpen)
                        onOpen();
                }
            });
        }
        if (onChanged)
            onChanged();
    });
}

void TrayNotification::show(std::string body, std::int32_t timeoutMs)
{
    if (m_owner.empty() || (m_id && m_body == body))
        return;
    const auto owner = m_owner;
    const auto previous = m_id;
    const std::vector<std::string> actions{"open", "Buka Lapis Manager", "stop", "Hentikan"};
    const VariantMap hints{{"desktop-entry", std::string("lapis-manager")}, {"transient", true}, {"suppress-sound", true}};
    Proxy notifications(&m_session, owner, path, service);
    notifications.setTimeout(500ms);
    const auto id = notifications.call("Notify", std::string("Lapis Manager"), previous, std::string("phone-symbolic"),
        std::string("Pantau Android"), body, actions, hints, timeoutMs).value<std::uint32_t>().value_or(0);

    // A dismissed notification can return a fresh ID if it closed during this update.
    if (owner != m_owner || previous != m_id || (previous && id != previous)) {
        if (id)
            notifications.send("CloseNotification", id);
        if (owner == m_owner && previous == m_id)
            close();
        return;
    }
    if (!id)
        return;
    m_id = id;
    m_body = std::move(body);
    if (!previous && onChanged)
        onChanged();
}

void TrayNotification::close()
{
    const auto id = std::exchange(m_id, 0);
    if (!id)
        return;
    m_body.clear();
    Proxy notifications(&m_session, m_owner, path, service);
    notifications.send("CloseNotification", id);
    if (onChanged)
        onChanged();
}
