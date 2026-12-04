// SPDX-License-Identifier: MIT

#include "app_details_dialog.h"

#include <ctime>
#include <cstdlib>
#include <fstream>
#include <string_view>
#include <utility>

#include "design.h"
#include "ui/clipboard.h"
#include "ui/combo_box.h"
#include "ui/label.h"
#include "ui/segmented_control.h"
#include "ui/text_area.h"

namespace {

using namespace bayu::ui;
using namespace std::chrono_literals;

constexpr char lapis[] = "/usr/bin/lapis";
constexpr char pkexec[] = "/usr/bin/pkexec";
constexpr char settingsAction[] = "android.settings.APPLICATION_DETAILS_SETTINGS";
constexpr char windowDebug[] = "org.bayu.WindowDebug1";
constexpr char windowPath[] = "/org/bayu/WindowDebug1";
constexpr char procRoot[] = "/proc";

void trace(std::string_view event)
{
    const char* path = std::getenv("LAPIS_MANAGER_TRACE_FILE");
    if (path && *path)
        std::ofstream(path, std::ios::app) << std::time(nullptr) << " app-details " << event << '\n';
}

std::string trimLineEnd(std::string text)
{
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r'))
        text.pop_back();
    return text;
}

TextArea* addOutput(Column& column, const char* name, double height)
{
    auto* area = column.addChild<TextArea>();
    area->setName(name);
    area->setReadOnly(true);
    area->setFont("monospace", 12, 400);
    area->setWrapMode(TextArea::WrapMode::Wrap);
    area->setLayoutHints({.fillWidth = true, .preferredHeight = height, .margins = {}});
    return area;
}

Label* addMessage(Column& column)
{
    auto* label = column.addChild<Label>();
    label->setWrap(true);
    label->setWrapAnywhere(true);
    label->setVisible(false);
    return label;
}

std::string oneLine(std::string value)
{
    for (char& ch : value)
        if (ch >= 0 && ch < 32)
            ch = ' ';
    return value;
}

} // namespace

AppDetailsDialog::AppDetailsDialog(Window& parent, AppDetailsTarget target)
    : m_target(std::move(target)), m_dialog(&parent, m_target.title, 510)
{
    auto* content = m_dialog.setContent<Column>();
    content->setMargins(Margins::all(design::spaceMedium));
    content->setSpacing(design::spaceSmall);
    if (!m_target.group.packages.empty()) {
        std::string names;
        for (const auto& package : m_target.group.packages) {
            if (!names.empty())
                names += ", ";
            names += package;
        }
        auto* label = content->addChild<Label>(std::move(names));
        label->setWrap(true);
        label->setWrapAnywhere(true);
        design::style(*label, design::TextStyle::Secondary);
    }

    const bool package = m_target.group.kind == ProcessGroupKind::Package;
    auto* actions = content->addChild<Row>();
    actions->setSpacing(design::spaceSmall);
    actions->setVisible(package);
    m_open = design::addButton(*actions, "Buka aplikasi", "go-next-symbolic", design::ActionTone::Primary);
    m_open->onClicked = [this] {
        if (runningSession())
            start(Command::Open, lapis, {"app", "launch", m_target.group.key});
        else
            status(*m_actionStatus, "Sesi Android sudah berubah. Buka kembali detail.", true);
    };
    m_permissions = design::addButton(*actions, "Izin aplikasi", "security-high-symbolic");
    m_permissions->onClicked = [this] {
        if (runningSession())
            start(Command::Permissions, lapis, {"app", "intent", settingsAction, "package:" + m_target.group.key});
        else
            status(*m_actionStatus, "Sesi Android sudah berubah. Buka kembali detail.", true);
    };
    m_actionStatus = addMessage(*content);
    m_runtimeStatus = addMessage(*content);

    auto* tabsRow = content->addChild<Row>();
    auto* tabs = tabsRow->addChild<SegmentedControl>(package ?
        std::vector<std::string>{"Proses", "Jendela Bayu", "Log"} : std::vector<std::string>{"Proses", "Log"});
    tabs->setName("Tab detail aplikasi");
    tabs->setContentHeight(33);
    tabs->setLayoutHints({.preferredWidth = package ? 300.0 : 194.0, .margins = {}});
    auto* processes = content->addChild<Column>();
    m_processPane = processes;
    processes->setLayoutHints(design::fillWidth);
    processes->setSpacing(4);
    auto* hint = processes->addChild<Label>("Sampel saat detail dibuka. RSS per proses mencakup memori bersama.");
    hint->setWrap(true);
    design::style(*hint, design::TextStyle::Secondary);
    addOutput(*processes, "CPU dan RSS setiap proses", 172)->setText(m_target.processReport);

    auto* windows = content->addChild<Column>();
    m_windowsPane = windows;
    windows->setLayoutHints(design::fillWidth);
    windows->setSpacing(4);
    auto* windowControls = windows->addChild<Row>();
    windowControls->setLayoutHints(design::fillWidth);
    windowControls->addStretch();
    m_reloadWindows = design::addButton(*windowControls, "Muat ulang jendela", "view-refresh-symbolic");
    m_reloadWindows->onClicked = [this] { reloadWindows(); };
    m_windows = addOutput(*windows, "Jendela paket di Bayu", 80);
    m_windows->setVisible(false);
    auto* presets = windows->addChild<Row>();
    presets->setLayoutHints(design::fillWidth);
    presets->setSpacing(design::spaceSmall);
    std::vector<std::string> presetNames;
    for (const auto& preset : windowSizePresets)
        presetNames.emplace_back(std::string(preset.label) + " · " + std::to_string(preset.width) +
            " × " + std::to_string(preset.height));
    m_preset = presets->addChild<ComboBox>(std::move(presetNames));
    m_preset->setName("Preset ukuran jendela");
    m_preset->setLayoutHints({.fillWidth = true, .preferredHeight = 39, .margins = {}});
    m_applyPreset = design::addButton(*presets, "Terapkan ukuran", "video-display-symbolic", design::ActionTone::Primary);
    m_applyPreset->onClicked = [this] { applyPreset(); };
    m_windowStatus = addMessage(*windows);
    windows->setVisible(false);

    auto* logs = content->addChild<Column>();
    m_logsPane = logs;
    logs->setLayoutHints(design::fillWidth);
    logs->setSpacing(4);
    std::vector<std::string> choices;
    for (const auto& reading : m_target.group.processes) {
        if (!reading.process.androidPid)
            continue;
        choices.push_back(reading.process.name + " · PID " + std::to_string(*reading.process.androidPid));
        m_logChoices.push_back(reading.process);
    }
    auto* logHint = logs->addChild<Label>(m_logChoices.empty() ?
        "PID Android belum tersedia untuk proses yang terpilih." :
        "Cuplikan hingga 200 baris berdasarkan PID dan UID Android. Memerlukan izin administrator.");
    logHint->setWrap(true);
    design::style(*logHint, design::TextStyle::Secondary);
    m_logProcess = logs->addChild<ComboBox>(std::move(choices));
    m_logProcess->setName("Proses untuk log Android");
    m_logProcess->setLayoutHints({.fillWidth = true, .preferredHeight = 39, .margins = {}});
    auto* logActions = logs->addChild<Row>();
    logActions->setLayoutHints(design::fillWidth);
    logActions->setSpacing(design::spaceSmall);
    logActions->addStretch();
    m_copyLog = design::addButton(*logActions, "Salin", "edit-copy-symbolic");
    m_readLog = design::addButton(*logActions, "Ambil log…", "view-list-symbolic", design::ActionTone::Primary);
    m_logStatus = addMessage(*logs);
    m_logs = addOutput(*logs, "Log proses Android", 102);
    m_logs->setVisible(false);
    logs->setVisible(false);
    m_logProcess->setVisible(!m_logChoices.empty());
    logActions->setVisible(!m_logChoices.empty());
    m_copyLog->onClicked = [this] {
        Clipboard::setText(m_logs->text());
        status(*m_logStatus, "Log disalin.");
    };
    m_readLog->onClicked = [this] { collectLogs(); };
    m_logProcess->onActivated = [this](int) {
        m_logs->setText({});
        m_logs->setVisible(false);
        status(*m_logStatus, {});
        updateActions();
    };
    tabs->onCurrentChanged = [this, package](int index) {
        m_processPane->setVisible(index == 0);
        m_windowsPane->setVisible(package && index == 1);
        m_logsPane->setVisible(index == (package ? 2 : 1));
        if (m_windowsPane->isVisible() && !m_loadedWindows)
            reloadWindows();
    };

    m_process.onFinished = [this](int code, bool crashed) { finished(code, crashed); };
    m_resizeTimer.setSingleShot(true);
    m_resizeTimer.onTimeout = [this] { fetchWindows(); };
    m_dialog.onClosed = [this] {
        trace("closed");
        m_windowRequest.reset();
        m_resizeTimer.stop();
        m_resize.reset();
        m_readingWindows = false;
    };
    updateActions();
}

void AppDetailsDialog::show()
{
    trace("opened");
    m_dialog.show();
}

void AppDetailsDialog::setSession(const MonitorCounters& session)
{
    const auto state = session.inode == m_target.session.inode && session.device == m_target.session.device
        ? session.state : MonitorState::Unavailable;
    if (!m_dialog.window() || m_target.session.state == state)
        return;
    m_target.session.state = state;
    updateActions();
}

bool AppDetailsDialog::runningSession() const
{
    const auto current = readMonitorCounters(m_target.cgroup);
    return current.state == MonitorState::Running && current.inode == m_target.session.inode &&
        current.device == m_target.session.device;
}

void AppDetailsDialog::start(Command command, const char* program, const std::vector<std::string>& arguments)
{
    if (m_command != Command::Idle)
        return;
    m_command = command;
    trace(command == Command::Logs ? "log-start" : command == Command::WindowId ? "window-id-start" :
        command == Command::Permissions ? "permissions-start" : "launch-start");
    if (command == Command::Open || command == Command::Permissions)
        status(*m_actionStatus, "Membuka di Android…");
    if (!m_process.start(program, arguments)) {
        finished(-1, true);
        return;
    }
    updateActions();
}

void AppDetailsDialog::finished(int exitCode, bool crashed)
{
    const auto command = std::exchange(m_command, Command::Idle);
    if (!crashed && exitCode == 0)
        trace("command-succeeded");
    else
        trace("command-failed code=" + std::to_string(exitCode) + (crashed ? " signal" : ""));
    if (!m_dialog.window())
        return;
    const bool success = !crashed && exitCode == 0;
    auto output = trimLineEnd(success ? m_process.standardOutput() : m_process.standardError());
    if (command == Command::WindowId) {
        if (success && !output.empty() && output.size() <= 256 && output.find_first_of(" \r\n\t") == std::string::npos) {
            m_appId = std::move(output);
            fetchWindows();
        } else {
            status(*m_windowStatus, "ID jendela dari LAPIS belum tersedia.", true);
        }
    } else if (command == Command::Logs) {
        if (success && m_logTarget &&
            stillMatchesAppProcess(*m_logTarget, m_target.cgroup, m_target.cgroupRoot, procRoot)) {
            m_logs->setText(std::move(output));
            m_logs->setVisible(!m_logs->text().empty());
            status(*m_logStatus, m_logs->text().empty() ? "Belum ada log untuk proses ini." : "Cuplikan log diterima.");
        } else if (success) {
            status(*m_logStatus, "Proses sudah berubah. Buka kembali detail untuk memilih proses terkini.", true);
        } else if (!crashed && exitCode == 126) {
            status(*m_logStatus, "Pengambilan log dibatalkan.");
        } else {
            status(*m_logStatus, output.empty() ? "Log belum dapat dibaca." : std::move(output), true);
        }
        m_logTarget.reset();
    } else {
        status(*m_actionStatus, success ? "Permintaan dikirim ke Android." :
            output.empty() ? "Aplikasi tidak dapat dibuka." : std::move(output), !success);
    }
    updateActions();
}

void AppDetailsDialog::reloadWindows()
{
    if (m_command != Command::Idle || m_readingWindows || m_resize)
        return;
    m_windows->setVisible(false);
    status(*m_windowStatus, "Membaca jendela Bayu…");
    if (m_appId.empty())
        start(Command::WindowId, lapis, {"debug", "app-id", m_target.group.key});
    else
        fetchWindows();
}

void AppDetailsDialog::fetchWindows()
{
    using namespace bayu::base::dbus;
    auto* session = Connection::session();
    if (!session) {
        m_openWindows.clear();
        m_windows->setVisible(false);
        finishResize("Daftar jendela Bayu belum tersedia.", true);
        return;
    }
    m_readingWindows = true;
    Proxy windows(session, windowDebug, windowPath, windowDebug);
    windows.setTimeout(2s);
    m_windowRequest = windows.callAsync("ListWindows", [this](const Reply& reply) {
        m_readingWindows = false;
        if (!m_dialog.window())
            return;
        const auto output = reply.value<std::string>();
        auto parsed = output ? parseBayuWindows(*output, m_appId) : std::nullopt;
        m_windowOwner = parsed ? reply.message().sender() : std::string{};
        m_openWindows = parsed ? std::move(*parsed) : std::vector<BayuWindow>{};
        if (!parsed) {
            m_windows->setVisible(false);
            trace("windows-unavailable");
            finishResize("Daftar jendela Bayu belum tersedia.", true);
            return;
        }

        m_loadedWindows = true;
        const char* runtime = std::getenv("XDG_RUNTIME_DIR");
        m_windowProxy = runtime && lapisWindowProxyActive(m_target.cgroup, procRoot, runtime);
        std::string report;
        for (const auto& window : m_openWindows) {
            if (!report.empty())
                report += '\n';
            report += window.title.empty() ? "Jendela Android" : oneLine(window.title);
            if (window.bounds[2] > 0 && window.bounds[3] > 0)
                report += " · " + std::to_string(window.bounds[2]) + " × " + std::to_string(window.bounds[3]);
            if (window.active)
                report += " · Aktif";
            else if (!window.visible)
                report += " · Di latar";
        }
        const bool available = !report.empty();
        m_windows->setText(std::move(report));
        m_windows->setLayoutHints({.fillWidth = true, .preferredHeight = m_openWindows.size() == 1 ? 42.0 : 80.0, .margins = {}});
        m_windows->setVisible(available);
        trace("windows-loaded");
        if (!m_resize) {
            finishResize(!available ? "Belum ada jendela untuk paket ini." :
                m_openWindows.size() != 1 ? "Preset tersedia saat paket memiliki satu jendela Bayu." :
                !m_windowProxy ? "Untuk preset, pilih Ikuti aplikasi di Tampilan lalu mulai ulang Android." :
                !m_openWindows.front().resizable() ? "Kembalikan jendela ke ukuran bebas sebelum menerapkan preset." :
                "Pilih ukuran untuk jendela ini.");
            return;
        }
        // shortcut: LAPIS 0.6 resolves resize by package. Require task IDs before resizing one of several windows.
        if (m_windowOwner != m_resize->owner || m_openWindows.size() != 1 ||
            m_openWindows.front().id != m_resize->id || !m_openWindows.front().resizable() ||
            !m_windowProxy || !runningSession()) {
            finishResize("Jendela atau sesi Android berubah. Periksa daftar jendela sebelum mencoba lagi.", true);
            return;
        }
        const auto& target = m_openWindows.front();
        if (target.matches(m_resize->preset)) {
            finishResize("Ukuran " + std::string(m_resize->preset.label) + " terverifikasi di Bayu.");
        } else if (m_resize->checks == 0) {
            resizeWindow(target);
        } else if (++m_resize->checks <= 5) {
            m_resizeTimer.start(500ms);
        } else {
            finishResize("Bayu melaporkan " + std::to_string(target.bounds[2]) + " × " +
                std::to_string(target.bounds[3]) + ". Ukuran preset belum terverifikasi.", true);
        }
    });
    if (m_windowRequest.isNull()) {
        m_readingWindows = false;
        m_openWindows.clear();
        m_windows->setVisible(false);
        finishResize("Daftar jendela Bayu belum tersedia.", true);
    }
    updateActions();
}

void AppDetailsDialog::applyPreset()
{
    const auto index = static_cast<std::size_t>(m_preset->currentIndex());
    if (!m_applyPreset->isEnabled() || index >= windowSizePresets.size())
        return;
    m_resize = ResizeRequest{m_openWindows.front().id, m_windowOwner, windowSizePresets[index]};
    status(*m_windowStatus, "Memeriksa jendela sebelum menerapkan ukuran…");
    fetchWindows();
}

void AppDetailsDialog::resizeWindow(const BayuWindow& window)
{
    using namespace bayu::base::dbus;
    Proxy service(Connection::session(), m_resize->owner, windowPath, windowDebug);
    service.setTimeout(2s);
    m_windowRequest = service.callAsync("SetWindowBounds", [this](const Reply& reply) {
        if (!m_dialog.window())
            return;
        if (!reply.value<bool>().value_or(false)) {
            finishResize("Bayu belum dapat mengubah ukuran jendela ini.", true);
            return;
        }
        trace("window-preset-requested");
        m_resize->checks = 1;
        status(*m_windowStatus, "Menunggu ukuran baru dari Bayu…");
        m_resizeTimer.start(500ms);
    }, window.id, window.bounds[0], window.bounds[1], m_resize->preset.width, m_resize->preset.height);
    if (m_windowRequest.isNull())
        finishResize("Bayu belum dapat mengubah ukuran jendela ini.", true);
}

void AppDetailsDialog::finishResize(std::string message, bool error)
{
    m_resize.reset();
    status(*m_windowStatus, std::move(message), error);
    updateActions();
}

void AppDetailsDialog::collectLogs()
{
    if (m_command != Command::Idle || !runningSession())
        return;
    const int index = m_logProcess->currentIndex();
    if (index < 0 || static_cast<std::size_t>(index) >= m_logChoices.size())
        return;
    const auto& process = m_logChoices[static_cast<std::size_t>(index)];
    if (!stillMatchesAppProcess(process, m_target.cgroup, m_target.cgroupRoot, procRoot)) {
        status(*m_logStatus, "Proses sudah berubah. Buka kembali detail untuk memilih proses terkini.", true);
        return;
    }

    m_logTarget = process;
    m_logs->setText({});
    m_logs->setVisible(false);
    status(*m_logStatus, "Menunggu otorisasi administrator…");
    start(Command::Logs, pkexec, {"--disable-internal-agent", lapis, "logcat",
        "--pid=" + std::to_string(*process.androidPid), "--uid=" + std::to_string(process.uid),
        "-t", "200", "-v", "threadtime"});
}

void AppDetailsDialog::updateActions()
{
    const bool idle = m_command == Command::Idle && !m_resize;
    const bool running = m_target.session.state == MonitorState::Running;
    m_open->setEnabled(running && idle);
    m_permissions->setEnabled(running && idle);
    const bool windowIdle = idle && !m_readingWindows;
    m_reloadWindows->setEnabled(windowIdle);
    m_preset->setEnabled(windowIdle && running && m_windowProxy && m_openWindows.size() == 1 &&
        m_openWindows.front().resizable() && m_windowOwner.starts_with(':'));
    m_applyPreset->setEnabled(m_preset->isEnabled());
    m_logProcess->setEnabled(idle);
    m_readLog->setEnabled(running && idle && !m_logChoices.empty());
    m_copyLog->setEnabled(!m_logs->text().empty());
    status(*m_runtimeStatus, running ? "" : "Jalankan atau lanjutkan sesi dari Runtime untuk membuka aplikasi dan mengambil log.");
}

void AppDetailsDialog::status(Label& label, std::string text, bool error)
{
    label.setColor(ColorRecipe(error ? design::Color::ErrorText : design::Color::SecondaryText));
    label.setVisible(!text.empty());
    label.setText(std::move(text));
}
