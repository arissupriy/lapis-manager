// SPDX-License-Identifier: MIT

#include "import_page.h"

#include <filesystem>
#include <utility>
#include <unistd.h>

#include "design.h"
#include "image_catalog.h"
#include "ui/button.h"
#include "ui/icon.h"
#include "ui/label.h"
#include "ui/layout.h"
#include "ui/progress_bar.h"

ImportPage::ImportPage(bayu::ui::Window& window, bayu::base::EventLoop& loop)
    : m_chooser(&window), m_importer(&loop), m_session(&loop)
{
    using namespace bayu::ui;

    auto* body = setContent<Column>();
    body->setMargins(Margins::all(design::pagePadding));
    body->setSpacing(design::spaceMedium);
    design::addHero(*body, "folder-download-symbolic", "Impor image Android",
        "Pilih dua ZIP Waydroid. Verifikasi dan pemasangan pertama berjalan offline.");
    addPicker(*body, 0, "System GAPPS", SystemArchive, SystemDownload);
    addPicker(*body, 1, "Vendor MAINLINE", VendorArchive, VendorDownload);

    m_status = body->addChild<Label>();
    design::style(*m_status, design::TextStyle::Secondary);
    m_status->setWrap(true);
    m_status->setVisible(false);
    m_progress = body->addChild<ProgressBar>();
    m_progress->setLayoutHints(design::fillWidth);
    m_progress->setVisible(false);

    auto* actions = body->addChild<Row>();
    actions->setLayoutHints(design::fillWidth);
    actions->setSpacing(design::spaceSmall);
    actions->addStretch();
    m_import = design::addButton(*actions, "Impor image");
    m_import->onClicked = [this] { importImages(); };
    m_cancel = design::addButton(*actions, "Batalkan");
    m_cancel->onClicked = [this] {
        m_cancelRequested = true;
        m_cancel->setEnabled(false);
        setStatus("Membatalkan impor…");
        m_importer.closeStandardInput();
    };
    m_start = design::addButton(*actions, "Mulai Android");
    m_start->onClicked = [this] {
        m_start->setEnabled(false);
        setStatus("Meminta sesi Android dimulai…");
        if (!m_session.start("systemctl", {"--user", "start", "lapis-session.service"})) {
            setStatus("Perintah untuk memulai sesi Android tidak dapat dijalankan.");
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
            setStatus("Sesi Android mulai dijalankan. Periksa keadaan kontainer di halaman Runtime.");
            return;
        }
        const auto& error = m_session.standardError();
        setStatus(error.empty() ? "Sesi Android belum dapat dimulai." : error);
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

    auto* section = body.addChild<design::Surface>();
    section->setMargins(Margins::all(design::spaceMedium));
    section->setSpacing(design::spaceSmall);
    auto* heading = section->addChild<Row>();
    heading->setLayoutHints(design::fillWidth);
    heading->setSpacing(design::spaceMedium);
    auto* icon = heading->addChild<ThemeIcon>("package-x-generic-symbolic", 25);
    icon->setColor(ColorRecipe(ColorId::Highlight));
    auto* labels = heading->addChild<Column>();
    labels->setLayoutHints(design::fillWidth);
    labels->setSpacing(4);
    auto* label = labels->addChild<Label>(title);
    design::style(*label, design::TextStyle::Section);
    auto* expected = labels->addChild<Label>(filename);
    expected->setWrap(true);
    design::style(*expected, design::TextStyle::Secondary);

    auto* row = section->addChild<Row>();
    row->setLayoutHints(design::fillWidth);
    row->setSpacing(design::spaceSmall);
    auto& picker = m_pickers[index];
    picker.selected = row->addChild<Label>("Belum dipilih");
    picker.selected->setLayoutHints(design::fillWidth);
    picker.selected->setElide(Label::Elide::Middle);
    design::style(*picker.selected, design::TextStyle::Secondary);
    auto* download = design::addButton(*row, "Unduh di browser");
    download->onClicked = [this, url] {
        if (bayu::base::Process::startDetached("xdg-open", {url}) < 0)
            setStatus("Browser tidak dapat dibuka.");
    };
    picker.choose = design::addButton(*row, "Pilih ZIP…");
    picker.choose->onClicked = [this, index, title] {
        m_currentPicker = index;
        m_chooser.setTitle(std::string("Pilih ZIP ") + title);
        m_chooser.open();
    };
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
        setStatus("Pasang Lapis Manager beserta pengimpor sistem untuk mengaktifkan impor.");
        return;
    }
    m_cancelRequested = false;
    m_pendingProgress.clear();
    setStatus("Menunggu otorisasi administrator…");
    if (!m_importer.start("/usr/bin/pkexec", {"--disable-internal-agent", ImageImporter, m_pickers[0].path, m_pickers[1].path}))
        setStatus("Dialog otorisasi impor tidak dapat dijalankan.");
    updateControls();
}

void ImportPage::setStatus(std::string text)
{
    m_status->setVisible(!text.empty());
    m_status->setText(std::move(text));
}

void ImportPage::showProgress(std::string_view output)
{
    if (m_cancelRequested)
        return;
    m_pendingProgress.append(output);
    for (auto newline = m_pendingProgress.find('\n'); newline != std::string::npos; newline = m_pendingProgress.find('\n')) {
        setStatus(m_pendingProgress.substr(0, newline));
        m_pendingProgress.erase(0, newline + 1);
    }
}

void ImportPage::finishImport(int exitCode, bool crashed)
{
    m_done = exitCode == 0 && !crashed;
    if (m_done) {
        setStatus("System GAPPS dan Vendor MAINLINE sudah terpasang.");
        if (onImagesInstalled)
            onImagesInstalled();
    } else if (m_cancelRequested || (!crashed && exitCode == 126)) {
        setStatus("Impor dibatalkan.");
    } else if (!crashed && exitCode == 127) {
        setStatus("Izin administrator tidak diberikan atau agen Polkit tidak tersedia.");
    } else {
        const auto& error = m_importer.standardError();
        setStatus(error.empty() ? "Impor image gagal." : error);
    }
    updateControls();
}
