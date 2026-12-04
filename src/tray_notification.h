// SPDX-License-Identifier: MIT

#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include "base/dbus.h"

class TrayNotification
{
public:
    explicit TrayNotification(bayu::base::dbus::Connection& session);
    void watch();
    void show(std::string body, std::int32_t timeoutMs);
    void close();
    bool isAvailable() const { return !m_owner.empty(); }
    bool isShowing() const { return m_id != 0; }

    std::function<void()> onChanged;
    std::function<void()> onOpen;

private:
    bayu::base::dbus::Connection& m_session;
    std::string m_owner;
    std::string m_body;
    std::uint32_t m_id = 0;
    bayu::base::dbus::NameWatch m_watch;
    bayu::base::dbus::Match m_closed;
    bayu::base::dbus::Match m_action;
};
