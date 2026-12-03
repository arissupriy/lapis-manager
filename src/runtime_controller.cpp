// SPDX-License-Identifier: MIT

#include "runtime_controller.h"

#include <array>
#include <chrono>
#include <string_view>
#include <utility>
#include <vector>

#include "base/event_loop.h"

namespace {

using namespace std::chrono_literals;
constexpr auto statusRetryDelay = 750ms;
constexpr auto statusTimeout = 8s;
constexpr int statusAttempts = 20;
constexpr char sessionUnit[] = "lapis-session.service";

struct ActionInfo {
    RuntimeState expected;
    const char* pending;
    const char* complete;
};

constexpr std::array actions{
    ActionInfo{RuntimeState::Running, "Memulai sesi Android…", "Kontainer Android berjalan."},
    ActionInfo{RuntimeState::Stopped, "Menghentikan sesi Android…", "Kontainer Android berhenti."},
    ActionInfo{RuntimeState::Running, "Memulai ulang sesi Android…", "Kontainer Android berjalan kembali."},
    ActionInfo{RuntimeState::Frozen, "Menjeda sesi Android…", "Sesi Android dijeda."},
    ActionInfo{RuntimeState::Running, "Melanjutkan sesi Android…", "Sesi Android dilanjutkan."},
};

const ActionInfo& info(RuntimeAction action)
{
    return actions[static_cast<std::size_t>(action)];
}

std::string_view trim(std::string_view value)
{
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos)
        return {};
    return value.substr(first, value.find_last_not_of(" \t\r\n") - first + 1);
}

RuntimeStatus parseStatus(std::string_view output)
{
    RuntimeStatus status;
    while (!output.empty()) {
        const auto end = output.find('\n');
        const auto line = output.substr(0, end);
        const auto separator = line.find(':');
        if (separator != std::string_view::npos) {
            const auto name = line.substr(0, separator);
            const auto value = trim(line.substr(separator + 1));
            if (name == "container") {
                if (value == "STOPPED")
                    status.state = RuntimeState::Stopped;
                else if (value == "RUNNING")
                    status.state = RuntimeState::Running;
                else if (value == "FROZEN")
                    status.state = RuntimeState::Frozen;
            } else if (name == "user") {
                status.desktopUser = value;
            } else if (name == "ip") {
                status.ipAddress = value;
            } else if (name == "data") {
                status.dataDirectory = value;
            }
        }
        if (end == std::string_view::npos)
            break;
        output.remove_prefix(end + 1);
    }
    return status;
}

} // namespace

RuntimeController::RuntimeController(bayu::base::EventLoop& loop)
    : m_loop(loop), m_query(&loop), m_command(&loop)
{
    m_query.onFinished = [this](int exitCode, bool crashed) { finishStatus(exitCode, crashed); };
    m_command.onFinished = [this](int exitCode, bool crashed) { finishAction(exitCode, crashed); };
}

RuntimeController::~RuntimeController()
{
    if (m_retryTimer)
        m_loop.stopTimer(m_retryTimer);
    if (m_statusTimer)
        m_loop.stopTimer(m_statusTimer);
}

bool RuntimeController::busy() const
{
    return m_query.isRunning() || m_action.has_value();
}

bool RuntimeController::canPerform(RuntimeAction action) const
{
    if (busy())
        return false;

    switch (action) {
    case RuntimeAction::Start:
        return m_status.state == RuntimeState::Stopped;
    case RuntimeAction::Stop:
    case RuntimeAction::Restart:
        return m_status.state == RuntimeState::Running || m_status.state == RuntimeState::Frozen;
    case RuntimeAction::Freeze:
        return m_status.state == RuntimeState::Running;
    case RuntimeAction::Resume:
        return m_status.state == RuntimeState::Frozen;
    }
    return false;
}

void RuntimeController::refresh()
{
    if (busy())
        return;
    m_error = false;
    m_message.clear();
    requestStatus();
}

void RuntimeController::perform(RuntimeAction action)
{
    if (!canPerform(action))
        return;
    m_action = action;
    m_stopFallback = false;
    m_checksRemaining = statusAttempts;
    m_error = false;
    m_message = info(action).pending;
    runAction();
}

void RuntimeController::startAfterImport()
{
    if (m_action)
        return;
    m_startAfterStatus = true;
    if (!m_query.isRunning())
        refresh();
}

void RuntimeController::requestStatus()
{
    m_statusTimedOut = false;
    if (!m_query.start("lapis", {"status"})) {
        m_status = {};
        m_action.reset();
        m_startAfterStatus = false;
        m_error = true;
        m_message = "Perintah lapis status tidak dapat dijalankan.";
        notify();
        return;
    }

    m_statusTimer = m_loop.startTimer(statusTimeout, false, [this] {
        m_statusTimer = 0;
        m_statusTimedOut = true;
        m_query.kill();
    });
    notify();
}

void RuntimeController::finishStatus(int exitCode, bool crashed)
{
    if (m_statusTimer) {
        m_loop.stopTimer(m_statusTimer);
        m_statusTimer = 0;
    }

    const bool readOk = exitCode == 0 && !crashed;
    const bool startRequested = std::exchange(m_startAfterStatus, false);
    m_status = readOk ? parseStatus(m_query.standardOutput()) : RuntimeStatus{};
    if (m_status.state == RuntimeState::Unknown) {
        m_action.reset();
        if (!m_error) {
            const auto detail = trim(m_query.standardError());
            if (m_statusTimedOut)
                m_message = "Pemeriksaan status LAPIS melewati batas waktu.";
            else if (readOk)
                m_message = "Status kontainer dari LAPIS tidak dikenali.";
            else
                m_message = detail.empty() ? "Status kontainer LAPIS tidak tersedia." : std::string(detail);
        }
        m_error = true;
        notify();
        return;
    }

    if (startRequested && canPerform(RuntimeAction::Start)) {
        perform(RuntimeAction::Start);
        return;
    }
    if (m_action && m_status.state != info(*m_action).expected) {
        if (*m_action == RuntimeAction::Stop && !m_stopFallback) {
            // A container started from a terminal may outlive the user unit.
            m_stopFallback = true;
            runAction();
            return;
        }
        if (--m_checksRemaining > 0) {
            m_retryTimer = m_loop.startTimer(statusRetryDelay, false, [this] {
                m_retryTimer = 0;
                requestStatus();
            });
            notify();
            return;
        }
        m_error = true;
        m_message = "Perubahan status belum terkonfirmasi. Perbarui status untuk memeriksa lagi.";
        m_action.reset();
    }
    if (m_action) {
        m_message = info(*m_action).complete;
        m_action.reset();
    }
    notify();
}

void RuntimeController::runAction()
{
    const char* program = "lapis";
    std::vector<std::string> arguments;
    switch (*m_action) {
    case RuntimeAction::Start:
        program = "systemctl";
        arguments = {"--user", "start", sessionUnit};
        break;
    case RuntimeAction::Stop:
        if (m_stopFallback) {
            arguments = {"session", "stop"};
        } else {
            program = "systemctl";
            arguments = {"--user", "stop", sessionUnit};
        }
        break;
    case RuntimeAction::Restart:
        arguments = {"restart"};
        break;
    case RuntimeAction::Freeze:
        arguments = {"freeze"};
        break;
    case RuntimeAction::Resume:
        arguments = {"unfreeze"};
        break;
    }
    if (!m_command.start(program, arguments)) {
        m_action.reset();
        m_error = true;
        m_message = "Perintah pengelolaan sesi Android tidak dapat dijalankan.";
    }
    notify();
}

void RuntimeController::finishAction(int exitCode, bool crashed)
{
    if (exitCode != 0 || crashed) {
        if (*m_action == RuntimeAction::Stop && !m_stopFallback) {
            m_stopFallback = true;
            runAction();
            return;
        }
        m_action.reset();
        m_error = true;
        const auto detail = trim(m_command.standardError());
        m_message = detail.empty() ? "Aksi sesi Android gagal dijalankan." : std::string(detail);
    }
    requestStatus();
}

void RuntimeController::notify()
{
    if (onChanged)
        onChanged();
}
