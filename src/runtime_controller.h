// SPDX-License-Identifier: MIT

#pragma once

#include <functional>
#include <optional>
#include <string>

#include "base/process.h"

enum class RuntimeState { Unknown, Stopped, Running, Frozen };
enum class RuntimeAction { Start, Stop, Restart, Freeze, Resume };

struct RuntimeStatus {
    RuntimeState state = RuntimeState::Unknown;
    std::string desktopUser;
    std::string ipAddress;
    std::string dataDirectory;
};

class RuntimeController
{
public:
    explicit RuntimeController(bayu::base::EventLoop& loop);
    ~RuntimeController();

    void refresh();
    void perform(RuntimeAction action);
    void startAfterImport();
    bool busy() const;
    bool canPerform(RuntimeAction action) const;
    const RuntimeStatus& status() const { return m_status; }
    const std::string& message() const { return m_message; }
    bool hasError() const { return m_error; }

    std::function<void()> onChanged;

private:
    void requestStatus();
    void finishStatus(int exitCode, bool crashed);
    void runAction();
    void finishAction(int exitCode, bool crashed);
    void notify();

    bayu::base::EventLoop& m_loop;
    bayu::base::Process m_query;
    bayu::base::Process m_command;
    RuntimeStatus m_status;
    std::optional<RuntimeAction> m_action;
    std::string m_message;
    bool m_error = false;
    bool m_stopFallback = false;
    bool m_statusTimedOut = false;
    bool m_startAfterStatus = false;
    int m_checksRemaining = 0;
    int m_retryTimer = 0;
    int m_statusTimer = 0;
};
