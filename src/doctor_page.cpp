// SPDX-License-Identifier: MIT

#include "doctor_page.h"

#include <sstream>
#include <string>
#include <string_view>

#include "ui/button.h"
#include "ui/label.h"
#include "ui/scroll_view.h"

namespace {

std::string_view trim(std::string_view line)
{
    const auto start = line.find_first_not_of(" \t\r");
    if (start == std::string_view::npos)
        return {};
    return line.substr(start, line.find_last_not_of(" \t\r") - start + 1);
}

} // namespace

DoctorPage::DoctorPage(bayu::base::EventLoop& loop)
    : m_doctor(&loop)
{
    using namespace bayu::ui;

    auto* bar = addChild<Row>();
    bar->setLayoutHints({.fillWidth = true, .margins = {}});
    bar->setMargins({20, 14, 20, 8});
    bar->setSpacing(8);
    auto* title = bar->addChild<Label>("Kesiapan sistem");
    title->setFontSize(20);
    title->setWeight(600);
    bar->addStretch();
    m_import = bar->addChild<Button>("Impor image");
    m_import->setVisible(false);
    m_import->onClicked = [this] {
        if (onImportRequested)
            onImportRequested();
    };
    m_run = bar->addChild<Button>("Periksa ulang");
    m_run->onClicked = [this] { run(); };

    auto* scroll = addChild<ScrollView>();
    scroll->setLayoutHints({.fillWidth = true, .fillHeight = true, .margins = {}});
    auto* body = scroll->setContent<Column>();
    body->setMargins({20, 4, 20, 20});
    body->setSpacing(12);
    m_summary = body->addChild<Label>();
    m_summary->setWrap(true);
    m_results = body->addChild<Column>();
    m_results->setLayoutHints({.fillWidth = true, .margins = {}});
    m_results->setSpacing(8);

    m_doctor.onFinished = [this](int exitCode, bool crashed) { showResults(exitCode, crashed); };
}

void DoctorPage::run()
{
    if (m_doctor.isRunning())
        return;

    while (!m_results->children().empty())
        m_results->takeChild(m_results->children().back().get());
    m_summary->setText("Memeriksa kesiapan LAPIS…");
    m_run->setEnabled(false);
    m_import->setVisible(false);
    if (!m_doctor.start("lapis", {"doctor"})) {
        m_summary->setText("Perintah lapis doctor tidak dapat dijalankan.");
        m_run->setEnabled(true);
    }
}

void DoctorPage::showResults(int exitCode, bool crashed)
{
    using namespace bayu::ui;

    int warnings = 0;
    int failures = 0;
    int checks = 0;
    bool imagesMissing = false;
    Column* details = nullptr;
    std::istringstream output(m_doctor.standardOutput());
    for (std::string line; std::getline(output, line);) {
        const auto value = trim(line);
        if (value.empty())
            continue;

        const auto close = value.find(']');
        if (value.starts_with('[') && close != std::string_view::npos) {
            const auto level = trim(value.substr(1, close - 1));
            ++checks;
            warnings += level == "WARN";
            failures += level == "FAIL";
            const auto description = trim(value.substr(close + 1));
            imagesMissing |= level == "WARN" && description.starts_with("images ");

            auto* row = m_results->addChild<Row>();
            row->setLayoutHints({.fillWidth = true, .margins = {}});
            row->setSpacing(12);
            auto* badge = row->addChild<Label>(level == "OK" ? "✓  OK" : level == "FAIL" ? "×  Gagal" : "!  Perhatian");
            badge->setLayoutHints({.preferredWidth = 96, .margins = {}});
            badge->setWeight(600);

            details = row->addChild<Column>();
            details->setLayoutHints({.fillWidth = true, .margins = {}});
            auto* text = details->addChild<Label>(std::string(description));
            text->setWrap(true);
        } else if (!(imagesMissing && value == "-> sudo lapis init")) {
            auto* text = (details ? details : m_results)->addChild<Label>(std::string(value));
            text->setWrap(true);
        }
    }

    if (checks == 0 || crashed) {
        m_summary->setText("Pemeriksaan tidak dapat diselesaikan.");
    } else if (failures > 0 || exitCode != 0) {
        m_summary->setText("Ada persyaratan LAPIS yang belum terpenuhi.");
    } else if (warnings > 0) {
        m_summary->setText(std::to_string(warnings) + " pemeriksaan perlu diperhatikan.");
    } else {
        m_summary->setText("Semua pemeriksaan lulus.");
    }

    if ((checks == 0 || crashed) && !m_doctor.standardError().empty()) {
        auto* error = m_results->addChild<Label>(m_doctor.standardError());
        error->setWrap(true);
    }
    m_import->setVisible(imagesMissing);
    m_run->setEnabled(true);
}
