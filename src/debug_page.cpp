// SPDX-License-Identifier: MIT

#include "debug_page.h"

#include <utility>

#include "binder_arguments.h"
#include "design.h"
#include "runtime_controller.h"
#include "ui/combo_box.h"
#include "ui/label.h"
#include "ui/text_area.h"
#include "ui/text_field.h"

namespace {

using namespace bayu::ui;

constexpr char lapisProgram[] = "/usr/bin/lapis";
constexpr char pkexecProgram[] = "/usr/bin/pkexec";

TextField* addField(Column& column, const char* label, const char* placeholder)
{
    design::style(*column.addChild<Label>(label), design::TextStyle::Body);
    auto* field = column.addChild<TextField>();
    field->setName(label);
    field->setPlaceholder(placeholder);
    field->setPlaceholderColor(ColorRecipe(design::Color::SecondaryText));
    field->setLayoutHints({.fillWidth = true, .preferredHeight = design::controlHeight, .margins = {}});
    field->setMaximumLength(255);
    field->setSelectByMouse(true);
    return field;
}

} // namespace

DebugPage::DebugPage(bayu::base::EventLoop& loop, RuntimeController& runtime)
    : m_runtime(runtime), m_process(&loop)
{
    auto* body = setContent<Column>();
    body->setMargins({design::pagePadding, design::spaceMedium, design::pagePadding, design::pagePadding});
    body->setSpacing(design::spaceMedium);
    auto* heading = body->addChild<Label>("Alat debug Android");
    heading->setFontSize(28);
    heading->setWeight(700);
    m_runtimeStatus = body->addChild<Label>();
    m_runtimeStatus->setWrap(true);
    design::style(*m_runtimeStatus, design::TextStyle::Secondary);

    const auto section = [&] {
        auto* card = body->addChild<design::Surface>();
        card->setMargins(Margins::all(design::spaceMedium));
        card->setSpacing(design::spaceSmall);
        return card;
    };
    const auto statusLabel = [this](Column& parent) {
        auto* label = parent.addChild<Label>();
        label->setWrap(true);
        label->setWrapAnywhere(true);
        setStatus(*label, {});
        return label;
    };
    const auto resultArea = [](Column& parent, const char* name, double height) {
        auto* area = parent.addChild<TextArea>();
        area->setName(name);
        area->setReadOnly(true);
        area->setFont("monospace", 12, 400);
        area->setWrapMode(TextArea::WrapMode::Wrap);
        area->setLayoutHints({.fillWidth = true, .preferredHeight = height, .margins = {}});
        area->setVisible(false);
        return area;
    };

    auto* shell = section();
    auto* shellHeader = shell->addChild<Row>();
    shellHeader->setLayoutHints(design::fillWidth);
    design::style(*shellHeader->addChild<Label>("Shell Android"), design::TextStyle::Section);
    shellHeader->addStretch();
    m_shell = design::addButton(*shellHeader, "Buka Terminal", "utilities-terminal-symbolic");
    m_shellStatus = statusLabel(*shell);
    m_shell->onClicked = [this] {
        if (!ready())
            return;
        const auto pid = bayu::base::Process::startDetached("/usr/bin/bayu-terminal",
            {"-e", "/usr/bin/sudo", lapisProgram, "shell"});
        setStatus(*m_shellStatus, pid > 0 ? "Lanjutkan otorisasi di Terminal Bayu." : "Terminal Bayu tidak dapat dibuka.", pid <= 0);
    };

    auto* appId = section();
    auto* appRow = appId->addChild<Row>();
    appRow->setLayoutHints(design::fillWidth);
    appRow->setSpacing(design::spaceSmall);
    auto* appField = appRow->addChild<Column>();
    appField->setLayoutHints(design::fillWidth);
    appField->setSpacing(4);
    m_package = addField(*appField, "Paket atau full-ui", "com.android.settings");
    m_appId = design::addButton(*appRow, "Baca ID Wayland", "system-search-symbolic");
    m_appId->onClicked = [this] {
        if (!m_package->text().empty())
            start(Job::AppId, {"debug", "app-id", m_package->text()}, false);
    };
    m_package->onAccepted = m_appId->onClicked;
    m_appIdResult = statusLabel(*appId);
    m_package->onTextChanged = [this] {
        setStatus(*m_appIdResult, {});
        updateControls();
    };

    auto* binder = section();
    auto* binderHeader = binder->addChild<Row>();
    binderHeader->setLayoutHints(design::fillWidth);
    design::style(*binderHeader->addChild<Label>("Binder"), design::TextStyle::Section);
    binderHeader->addStretch();
    m_list = design::addButton(*binderHeader, "Daftar layanan…", "view-list-symbolic");
    m_list->onClicked = [this] { start(Job::Services, {"debug", "services"}, true); };

    auto* hint = binder->addChild<Label>("Daftar layanan dan panggilan Binder memerlukan izin administrator.");
    hint->setWrap(true);
    design::style(*hint, design::TextStyle::Secondary);
    m_servicesStatus = statusLabel(*binder);
    m_servicesOutput = resultArea(*binder, "Layanan Binder", 112);
    binder->addChild<design::Divider>()->setLayoutHints(design::fillWidth);
    m_service = addField(*binder, "Layanan", "Nama layanan Binder");
    m_interface = addField(*binder, "Interface", "Descriptor AIDL");
    auto* options = binder->addChild<Row>();
    options->setLayoutHints(design::fillWidth);
    options->setSpacing(design::spaceMedium);
    auto* codeField = options->addChild<Column>();
    codeField->setLayoutHints(design::fillWidth);
    codeField->setSpacing(4);
    m_code = addField(*codeField, "Kode transaksi", "Bilangan bulat positif");
    m_code->setInputPurpose(TextPurpose::Number);
    auto* resultField = options->addChild<Column>();
    resultField->setLayoutHints(design::fillWidth);
    resultField->setSpacing(4);
    design::style(*resultField->addChild<Label>("Tipe hasil"), design::TextStyle::Body);
    m_result = resultField->addChild<ComboBox>(std::vector<std::string>{"Tanpa hasil", "String", "Integer"});
    m_result->setName("Tipe hasil");
    m_result->setLayoutHints({.fillWidth = true, .preferredHeight = design::controlHeight, .margins = {}});
    auto* argsLabel = binder->addChild<Label>("Argumen opsional, satu per baris");
    design::style(*argsLabel, design::TextStyle::Body);
    m_args = binder->addChild<TextArea>();
    m_args->setName("Argumen Binder");
    m_args->setLayoutHints({.fillWidth = true, .preferredHeight = 80, .margins = {}});
    m_args->setPlaceholder("s:teks\ni:42\nb:true");
    auto* actions = binder->addChild<Row>();
    actions->setLayoutHints(design::fillWidth);
    actions->addStretch();
    m_call = design::addButton(*actions, "Jalankan panggilan…", "system-run-symbolic", design::ActionTone::Primary);
    m_call->onClicked = [this] {
        const auto arguments = binderArguments(m_service->text(), m_interface->text(), m_code->text(),
            m_args->text(), static_cast<BinderResult>(m_result->currentIndex()));
        if (!arguments) {
            setStatus(*m_binderStatus, "Isi layanan dan interface, kode positif, serta argumen s:teks, i:bilangan, atau b:true/false.", true);
            return;
        }
        start(Job::Call, *arguments, true);
    };
    m_binderStatus = statusLabel(*binder);
    m_output = resultArea(*binder, "Keluaran Binder", 144);

    m_process.onFinished = [this](int code, bool crashed) { finished(code, crashed); };
    updateControls();
}

bool DebugPage::ready() const
{
    return !m_runtime.busy() && m_runtime.status().state == RuntimeState::Running;
}

void DebugPage::enter()
{
    m_runtime.refresh();
    updateControls();
}

void DebugPage::updateControls()
{
    const bool running = ready();
    const bool idle = m_job == Job::Idle;
    m_shell->setEnabled(running);
    m_list->setEnabled(running && idle);
    m_call->setEnabled(running && idle);
    m_appId->setEnabled(idle && !m_package->text().empty());
    m_package->setEnabled(idle);
    m_runtimeStatus->setVisible(!running);
    m_runtimeStatus->setText(m_runtime.busy() ? "Memeriksa sesi Android…" : "Mulai atau lanjutkan sesi dari Runtime untuk shell dan Binder.");
}

void DebugPage::start(Job job, const std::vector<std::string>& args, bool privileged)
{
    if (m_job != Job::Idle || (privileged && !ready()))
        return;
    m_job = job;
    auto command = args;
    if (privileged)
        command.insert(command.begin(), {"--disable-internal-agent", lapisProgram});
    auto* status = job == Job::Services ? m_servicesStatus : privileged ? m_binderStatus : m_appIdResult;
    if (job == Job::Services)
        m_servicesOutput->setVisible(false);
    else if (job == Job::Call)
        m_output->setVisible(false);
    setStatus(*status, privileged ? "Menunggu otorisasi administrator…" : "Membaca ID Wayland…");
    if (!m_process.start(privileged ? pkexecProgram : lapisProgram, command)) {
        finished(-1, true);
        return;
    }
    updateControls();
}

void DebugPage::finished(int code, bool crashed)
{
    const auto job = std::exchange(m_job, Job::Idle);
    const bool success = !crashed && code == 0;
    auto output = success ? m_process.standardOutput() : m_process.standardError();
    while (!output.empty() && (output.back() == '\r' || output.back() == '\n'))
        output.pop_back();
    if (job == Job::AppId) {
        setStatus(*m_appIdResult, output.empty() ? "ID Wayland tidak tersedia." : std::move(output), !success);
    } else if (success) {
        auto* status = job == Job::Services ? m_servicesStatus : m_binderStatus;
        auto* result = job == Job::Services ? m_servicesOutput : m_output;
        const bool hasOutput = !output.empty();
        result->setText(std::move(output));
        result->setVisible(hasOutput);
        setStatus(*status, hasOutput ? "" : job == Job::Services ? "Daftar layanan kosong." : "Panggilan selesai.");
    } else {
        const bool cancelled = !crashed && code == 126;
        auto* status = job == Job::Services ? m_servicesStatus : m_binderStatus;
        setStatus(*status, cancelled ? "Otorisasi dibatalkan." :
            output.empty() ? "Perintah Binder gagal." : std::move(output), !cancelled);
    }
    updateControls();
}

void DebugPage::setStatus(Label& label, std::string text, bool error)
{
    label.setColor(ColorRecipe(error ? design::Color::ErrorText : design::Color::SecondaryText));
    label.setVisible(!text.empty());
    label.setText(std::move(text));
}
