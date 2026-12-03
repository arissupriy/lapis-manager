// SPDX-License-Identifier: MIT

#include "import_page.h"

#include <filesystem>
#include <unistd.h>

#include "image_catalog.h"
#include "ui/button.h"
#include "ui/label.h"
#include "ui/layout.h"
#include "ui/progress_bar.h"

ImportPage::ImportPage(bayu::ui::Window& window, bayu::base::EventLoop& loop)
    : m_chooser(&window), m_importer(&loop), m_session(&loop)
{
    using namespace bayu::ui;

    auto* body = setContent<Column>();
    body->setMargins(Margins::all(20));
    body->setSpacing(12);

    auto* title = body->addChild<Label>("Impor image Android");
    title->setFontSize(20);
    title->setWeight(600);
    auto* introduction = body->addChild<Label>("Pilih dua berkas ZIP Waydroid untuk pemasangan pertama LAPIS di x86_64.");
    introduction->setWrap(true);
    addPicker(*body, 0, "System GAPPS", SystemArchive, SystemDownload);
    addPicker(*body, 1, "Vendor MAINLINE", VendorArchive, VendorDownload);

    m_status = body->addChild<Label>();
    m_status->setWrap(true);
    m_progress = body->addChild<ProgressBar>();
    m_progress->setLayoutHints({.fillWidth = true, .margins = {}});
    m_progress->setVisible(false);

    auto* actions = body->addChild<Row>();
    actions->setSpacing(8);
    m_import = actions->addChild<Button>("Impor image");
    m_import->onClicked = [this] { importImages(); };
    m_cancel = actions->addChild<Button>("Batalkan");
    m_cancel->onClicked = [this] {
        m_cancelRequested = true;
        m_cancel->setEnabled(false);
        m_status->setText("Membatalkan impor…");
        m_importer.closeStandardInput();
    };
    m_start = actions->addChild<Button>("Mulai Android");
    m_start->onClicked = [this] {
        m_start->setEnabled(false);
        m_status->setText("Meminta sesi Android dimulai…");
        if (!m_session.start("systemctl", {"--user", "start", "lapis-session.service"})) {
            m_status->setText("Perintah untuk memulai sesi Android tidak dapat dijalankan.");
            m_start->setEnabled(true);
        }
    };

    m_chooser.setFilters({FileChooser::Filter::fromNameFilter("Arsip ZIP (*.zip)")});
    m_chooser.onAccepted = [this](const std::vector<std::string>& paths, const std::string&) {
        if (paths.empty())
            return;
        auto& picker = m_pickers[m_currentPicker];
        picker.path = paths.front();
        picker.selected->setText(std::filesystem::path(picker.path).filename().string());
        picker.selected->setToolTip(picker.path);
        updateControls();
    };

    m_importer.setStandardInputOpen(true);
    m_importer.onStandardOutput = [this](std::string_view output) { showProgress(output); };
    m_importer.onFinished = [this](int exitCode, bool crashed) { finishImport(exitCode, crashed); };
    m_session.onFinished = [this](int exitCode, bool crashed) {
        m_start->setEnabled(true);
        if (exitCode == 0 && !crashed) {
            m_status->setText("Sesi Android mulai dijalankan. Periksa keadaan kontainer di tab Status.");
            return;
        }
        const auto& error = m_session.standardError();
        m_status->setText(error.empty() ? "Sesi Android belum dapat dimulai." : error);
    };
    updateControls();
}

ImportPage::~ImportPage()
{
    if (m_importer.isRunning())
        m_importer.closeStandardInput();
}

void ImportPage::addPicker(bayu::ui::Column& body, std::size_t index, const char* title, const char* filename, const char* url)
{
    using namespace bayu::ui;

    auto* section = body.addChild<Column>();
    section->setSpacing(4);
    section->addChild<Label>(title)->setWeight(600);
    section->addChild<Label>(filename)->setWrap(true);
    auto* row = section->addChild<Row>();
    row->setSpacing(8);
    auto& picker = m_pickers[index];
    picker.choose = row->addChild<Button>("Pilih ZIP…");
    picker.choose->onClicked = [this, index, title] {
        m_currentPicker = index;
        m_chooser.setTitle(std::string("Pilih ZIP ") + title);
        m_chooser.open();
    };
    auto* download = row->addChild<Button>("Unduh di browser");
    download->onClicked = [this, url] {
        if (bayu::base::Process::startDetached("xdg-open", {url}) < 0)
            m_status->setText("Browser tidak dapat dibuka.");
    };
    picker.selected = section->addChild<Label>("Belum ada berkas yang dipilih");
    picker.selected->setWrap(true);
}

void ImportPage::updateControls()
{
    const bool busy = m_importer.isRunning();
    for (auto& picker : m_pickers)
        picker.choose->setEnabled(!busy && !m_done);
    m_import->setEnabled(!busy && !m_done && !m_pickers[0].path.empty() && !m_pickers[1].path.empty());
    m_cancel->setVisible(busy);
    m_cancel->setEnabled(busy && !m_cancelRequested);
    m_start->setVisible(m_done);
    m_progress->setVisible(busy);
    m_progress->setIndeterminate(busy);
}

void ImportPage::importImages()
{
    if (::access(ImageImporter, X_OK) != 0) {
        m_status->setText("Pasang Lapis Tools beserta pengimpor sistem untuk mengaktifkan impor.");
        return;
    }
    m_cancelRequested = false;
    m_pendingProgress.clear();
    m_status->setText("Menunggu otorisasi administrator…");
    if (!m_importer.start("/usr/bin/pkexec", {"--disable-internal-agent", ImageImporter, m_pickers[0].path, m_pickers[1].path}))
        m_status->setText("Dialog otorisasi impor tidak dapat dijalankan.");
    updateControls();
}

void ImportPage::showProgress(std::string_view output)
{
    if (m_cancelRequested)
        return;
    m_pendingProgress.append(output);
    for (auto newline = m_pendingProgress.find('\n'); newline != std::string::npos; newline = m_pendingProgress.find('\n')) {
        m_status->setText(m_pendingProgress.substr(0, newline));
        m_pendingProgress.erase(0, newline + 1);
    }
}

void ImportPage::finishImport(int exitCode, bool crashed)
{
    m_done = exitCode == 0 && !crashed;
    if (m_done) {
        m_status->setText("System GAPPS dan Vendor MAINLINE sudah terpasang.");
        if (onImagesInstalled)
            onImagesInstalled();
    } else if (m_cancelRequested || (!crashed && exitCode == 126)) {
        m_status->setText("Impor dibatalkan.");
    } else if (!crashed && exitCode == 127) {
        m_status->setText("Izin administrator tidak diberikan atau agen Polkit tidak tersedia.");
    } else {
        const auto& error = m_importer.standardError();
        m_status->setText(error.empty() ? "Impor image gagal." : error);
    }
    updateControls();
}
