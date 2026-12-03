// SPDX-License-Identifier: MIT

#include "diagnostics_page.h"

#include <utility>

#include "design.h"
#include "runtime_controller.h"
#include "ui/clipboard.h"
#include "ui/label.h"
#include "ui/text_area.h"
#include "ui/text_field.h"

namespace {

using namespace bayu::ui;

constexpr char lapisProgram[] = "/usr/bin/lapis";
constexpr char pkexecProgram[] = "/usr/bin/pkexec";

void trimEnd(std::string& text)
{
    while (!text.empty() && (text.back() == '\r' || text.back() == '\n'))
        text.pop_back();
}

} // namespace

DiagnosticsPage::DiagnosticsPage(bayu::base::EventLoop& loop, RuntimeController& runtime)
    : m_runtime(runtime), m_process(&loop)
{
    auto* body = setContent<Column>();
    body->setMargins({design::pagePadding, design::spaceMedium, design::pagePadding, design::pagePadding});
    body->setSpacing(design::spaceMedium);

    auto* heading = body->addChild<Row>();
    heading->setLayoutHints(design::fillWidth);
    heading->setSpacing(design::spaceSmall);
    auto* title = heading->addChild<Label>("Diagnostik Android");
    title->setFontSize(28);
    title->setWeight(700);
    heading->addStretch();
    m_version = heading->addChild<Label>("LAPIS");
    design::style(*m_version, design::TextStyle::Secondary);

    auto* runtimeRow = body->addChild<Row>();
    runtimeRow->setLayoutHints(design::fillWidth);
    runtimeRow->setSpacing(design::spaceSmall);
    m_runtimeStatus = runtimeRow->addChild<Label>();
    m_runtimeStatus->setLayoutHints(design::fillWidth);
    m_runtimeStatus->setWrap(true);
    design::style(*m_runtimeStatus, design::TextStyle::Secondary);
    m_runtimeLink = design::addButton(*runtimeRow, "Buka Runtime", "phone-symbolic");
    m_runtimeLink->onClicked = [this] {
        if (onRuntimeRequested)
            onRuntimeRequested();
    };

    const auto section = [&](const char* titleText) {
        auto* card = body->addChild<design::Surface>();
        card->setMargins(Margins::all(design::spaceMedium));
        card->setSpacing(design::spaceSmall);
        design::style(*card->addChild<Label>(titleText), design::TextStyle::Section);
        return card;
    };
    const auto feedback = [&](Column& card) {
        auto* label = card.addChild<Label>();
        label->setWrap(true);
        label->setWrapAnywhere(true);
        showStatus(*label, {});
        return label;
    };

    auto* property = section("Properti Android");
    auto* query = property->addChild<Row>();
    query->setLayoutHints(design::fillWidth);
    query->setSpacing(design::spaceSmall);
    m_property = query->addChild<TextField>();
    m_property->setName("Nama properti");
    m_property->setPlaceholder("ro.build.version.release");
    m_property->setPlaceholderColor(ColorRecipe(design::Color::SecondaryText));
    m_property->setText("ro.build.version.release");
    m_property->setMaximumLength(128);
    m_property->setSelectByMouse(true);
    m_property->setLayoutHints({.fillWidth = true, .preferredHeight = design::controlHeight, .margins = {}});
    m_read = design::addButton(*query, "Baca", "system-search-symbolic", design::ActionTone::Primary);
    m_read->onClicked = [this] {
        if (!ready() || m_job != Job::Idle || m_property->text().empty())
            return;
        m_propertyResult->setText({});
        m_propertyResult->setVisible(false);
        start(Job::Property, lapisProgram, {"prop", "get", m_property->text()});
    };
    m_propertyResult = feedback(*property);
    m_property->onAccepted = m_read->onClicked;
    m_property->onTextChanged = [this] {
        showStatus(*m_propertyResult, {});
        updateControls();
    };

    auto* adb = body->addChild<design::Surface>();
    adb->setMargins(Margins::all(design::spaceMedium));
    adb->setSpacing(design::spaceSmall);
    auto* connection = adb->addChild<Row>();
    connection->setLayoutHints(design::fillWidth);
    connection->setSpacing(design::spaceSmall);
    auto* adbLabel = connection->addChild<Column>();
    adbLabel->setLayoutHints(design::fillWidth);
    adbLabel->setSpacing(4);
    design::style(*adbLabel->addChild<Label>("Sambungan ADB"), design::TextStyle::Section);
    auto* adbHint = adbLabel->addChild<Label>("Otorisasi kunci ADB komputer ini.");
    design::style(*adbHint, design::TextStyle::Secondary);
    adbHint->setWrap(true);
    m_connect = design::addButton(*connection, "Sambungkan", "network-wired-symbolic");
    m_connect->onClicked = [this] { start(Job::Adb, lapisProgram, {"adb", "connect"}); };
    m_adbResult = feedback(*adb);

    auto* logs = body->addChild<design::Surface>();
    logs->setMargins(Margins::all(design::spaceMedium));
    logs->setSpacing(design::spaceSmall);
    auto* logBar = logs->addChild<Row>();
    logBar->setLayoutHints(design::fillWidth);
    logBar->setSpacing(design::spaceSmall);
    design::style(*logBar->addChild<Label>("Log Android"), design::TextStyle::Section);
    logBar->addStretch();
    m_copyLog = design::addButton(*logBar, "Salin", "edit-copy-symbolic");
    m_copyLog->onClicked = [this] {
        Clipboard::setText(m_logs->text());
        showStatus(*m_logResult, "Log disalin.");
    };
    m_readLog = design::addButton(*logBar, "Ambil log…", "view-list-symbolic");
    m_readLog->onClicked = [this] {
        start(Job::Log, pkexecProgram, {"--disable-internal-agent", lapisProgram, "logcat", "-t", "200", "-v", "threadtime"});
    };
    m_logResult = feedback(*logs);
    auto* logHint = logs->addChild<Label>("Hingga 200 baris terakhir. Memerlukan izin administrator.");
    logHint->setWrap(true);
    design::style(*logHint, design::TextStyle::Secondary);
    m_logs = logs->addChild<TextArea>();
    m_logs->setName("Log Android");
    m_logs->setLayoutHints({.fillWidth = true, .preferredHeight = 176, .margins = {}});
    m_logs->setReadOnly(true);
    m_logs->setWrapMode(TextArea::WrapMode::Wrap);
    m_logs->setFont("monospace", 12, 400);
    m_logs->setVisible(false);
    m_copyLog->setVisible(false);

    updateControls();
    m_process.onFinished = [this](int code, bool crashed) { finished(code, crashed); };
}

bool DiagnosticsPage::ready() const
{
    return !m_runtime.busy() && m_runtime.status().state == RuntimeState::Running;
}

void DiagnosticsPage::enter()
{
    m_runtime.refresh();
    if (m_job == Job::Idle)
        start(Job::Version, lapisProgram, {"version"});
}

void DiagnosticsPage::updateControls()
{
    const bool running = ready();
    const bool idle = m_job == Job::Idle;
    m_read->setEnabled(running && idle && !m_property->text().empty());
    m_connect->setEnabled(running && idle);
    m_readLog->setEnabled(running && idle);
    m_property->setEnabled(idle);
    m_runtimeStatus->parent()->setVisible(!running);
    m_runtimeLink->setVisible(!m_runtime.busy());
    m_runtimeStatus->setText(m_runtime.busy() ? "Memeriksa sesi Android…" :
        "Mulai atau lanjutkan Android dari Runtime untuk membaca diagnostik.");
}

void DiagnosticsPage::start(Job job, const char* program, const std::vector<std::string>& args)
{
    if (m_job != Job::Idle || (job != Job::Version && !ready()))
        return;
    m_job = job;
    if (job == Job::Property)
        showStatus(*m_propertyResult, "Membaca properti…");
    else if (job == Job::Adb)
        showStatus(*m_adbResult, "Menyambungkan ADB…");
    else if (job == Job::Log)
        showStatus(*m_logResult, "Menunggu otorisasi untuk membaca log…");
    if (!m_process.start(program, args)) {
        finished(-1, true);
        return;
    }
    updateControls();
}

void DiagnosticsPage::finished(int code, bool crashed)
{
    const auto job = std::exchange(m_job, Job::Idle);
    if (job == Job::Idle)
        return;
    const bool success = !crashed && code == 0;
    auto output = success ? m_process.standardOutput() : m_process.standardError();
    trimEnd(output);
    if (job == Job::Version) {
        m_version->setText(success && !output.empty() ? output : "Versi LAPIS tidak tersedia");
    } else if (job == Job::Property) {
        if (output.empty())
            output = success ? "Properti tidak memiliki nilai." : "Properti gagal dibaca.";
        showStatus(*m_propertyResult, std::move(output), !success);
    } else if (job == Job::Adb) {
        if (!success && output.find("adb not found") != std::string::npos)
            output = "ADB belum tersedia. Pasang paket android-tools dari pengelola paket.";
        if (output.empty())
            output = success ? "ADB tersambung." : "ADB gagal tersambung.";
        showStatus(*m_adbResult, std::move(output), !success);
    } else if (success) {
        m_logs->setText(std::move(output));
        const bool hasLogs = !m_logs->text().empty();
        m_logs->setVisible(hasLogs);
        m_copyLog->setVisible(hasLogs);
        showStatus(*m_logResult, hasLogs ? "Log terbaru berhasil diambil." : "Log Android kosong.");
    } else if (!crashed && code == 126) {
        showStatus(*m_logResult, "Pengambilan log dibatalkan.");
    } else {
        showStatus(*m_logResult, output.empty() ? "Log Android gagal diambil." : std::move(output), true);
    }
    updateControls();
}

void DiagnosticsPage::showStatus(Label& label, std::string text, bool error)
{
    label.setColor(ColorRecipe(error ? design::Color::ErrorText : design::Color::SecondaryText));
    label.setVisible(!text.empty());
    label.setText(std::move(text));
}
