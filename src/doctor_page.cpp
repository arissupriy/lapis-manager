// SPDX-License-Identifier: MIT

#include "doctor_page.h"

#include <sstream>
#include <string>
#include <string_view>

#include "debug_page.h"
#include "design.h"
#include "diagnostics_page.h"
#include "ui/button.h"
#include "ui/label.h"
#include "ui/scroll_view.h"
#include "ui/segmented_control.h"

namespace {

constexpr double componentWidth = 136;
constexpr double statusWidth = 120;
constexpr std::size_t doctorNameWidth = 15;

std::string_view trim(std::string_view line)
{
    const auto start = line.find_first_not_of(" \t\r");
    if (start == std::string_view::npos)
        return {};
    return line.substr(start, line.find_last_not_of(" \t\r") - start + 1);
}

} // namespace

DoctorPage::DoctorPage(bayu::base::EventLoop& loop, RuntimeController& runtime)
    : m_doctor(&loop)
{
    using namespace bayu::ui;

    auto* tabRow = addChild<Row>();
    tabRow->setLayoutHints(design::fillWidth);
    tabRow->setMargins({design::pagePadding, design::spaceMedium, design::pagePadding, 0});
    auto* tabs = tabRow->addChild<SegmentedControl>(std::vector<std::string>{"Kesiapan", "Diagnostik", "Alat debug"});
    tabs->setLayoutHints({.preferredWidth = 324, .margins = {}});
    tabs->setContentHeight(34);

    auto* scroll = addChild<ScrollView>();
    scroll->setLayoutHints(design::fill);
    auto* body = scroll->setContent<Column>();
    body->setMargins({design::pagePadding, design::spaceMedium, design::pagePadding, design::pagePadding});
    body->setSpacing(design::spaceMedium);
    m_summary = design::addHero(*body, "utilities-system-monitor-symbolic", "Kesiapan LAPIS");

    auto* bar = body->addChild<Row>();
    bar->setLayoutHints(design::fillWidth);
    bar->setSpacing(design::spaceSmall);
    auto* title = bar->addChild<Label>("Diagnostik sistem");
    design::style(*title, design::TextStyle::Section);
    bar->addStretch();
    m_import = design::addButton(*bar, "Impor image", "document-import-symbolic", design::ActionTone::Primary);
    m_import->setVisible(false);
    m_import->onClicked = [this] {
        if (onImportRequested)
            onImportRequested();
    };
    m_run = design::addButton(*bar, "Periksa ulang", "view-refresh-symbolic");
    m_run->onClicked = [this] { run(); };

    auto* results = body->addChild<design::Surface>();
    results->setMargins(Margins::all(design::spaceMedium));
    auto* headings = results->addChild<Row>();
    headings->setMargins({0, 0, 0, design::spaceSmall});
    headings->setSpacing(design::spaceSmall);
    auto* component = headings->addChild<Label>("Komponen");
    auto* status = headings->addChild<Label>("Hasil");
    auto* detail = headings->addChild<Label>("Detail");
    for (auto* label : {component, status, detail}) {
        design::style(*label, design::TextStyle::Secondary);
        label->setWeight(650);
    }
    component->setLayoutHints({.preferredWidth = componentWidth, .margins = {}});
    status->setLayoutHints({.preferredWidth = statusWidth, .margins = {}});
    m_results = results->addChild<Column>();
    m_results->setLayoutHints(design::fillWidth);

    m_diagnostics = addChild<DiagnosticsPage>(loop, runtime);
    m_diagnostics->setLayoutHints(design::fill);
    m_diagnostics->setVisible(false);
    m_diagnostics->onRuntimeRequested = [this] {
        if (onRuntimeRequested)
            onRuntimeRequested();
    };
    m_diagnostics->onAccessRequested = [this] {
        if (onAccessRequested)
            onAccessRequested();
    };
    m_debug = addChild<DebugPage>(loop, runtime);
    m_debug->setLayoutHints(design::fill);
    m_debug->setVisible(false);
    tabs->onCurrentChanged = [this, scroll](int index) {
        scroll->setVisible(index == 0);
        m_diagnostics->setVisible(index == 1);
        m_debug->setVisible(index == 2);
        enter();
    };
    m_doctor.onFinished = [this](int exitCode, bool crashed) { showResults(exitCode, crashed); };
}

void DoctorPage::enter()
{
    if (m_diagnostics->isVisible())
        m_diagnostics->enter();
    else if (m_debug->isVisible())
        m_debug->enter();
    else
        run();
}

void DoctorPage::updateRuntime()
{
    if (m_diagnostics->isVisible())
        m_diagnostics->updateControls();
    if (m_debug->isVisible())
        m_debug->updateControls();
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
        const auto level = value.starts_with('[') && close != std::string_view::npos ? trim(value.substr(1, close - 1)) : std::string_view{};
        if (level == "OK" || level == "WARN" || level == "FAIL") {
            ++checks;
            warnings += level == "WARN";
            failures += level == "FAIL";
            const auto description = trim(value.substr(close + 1));
            const auto endOfName = description.size() > doctorNameWidth && description[doctorNameWidth] == ' '
                ? doctorNameWidth : description.find(' ');
            const auto component = trim(description.substr(0, endOfName));
            const auto explanation = endOfName == std::string_view::npos ? std::string_view{} : trim(description.substr(endOfName));
            imagesMissing |= level == "WARN" && component == "images";

            m_results->addChild<design::Divider>()->setLayoutHints(design::fillWidth);
            auto* row = m_results->addChild<Row>();
            row->setLayoutHints(design::fillWidth);
            row->setSpacing(design::spaceSmall);
            row->setMargins({0, design::spaceSmall, 0, design::spaceSmall});
            auto* name = row->addChild<Label>(std::string(component));
            name->setLayoutHints({.preferredWidth = componentWidth, .margins = {}});
            design::style(*name, design::TextStyle::Body);
            name->setWeight(550);

            auto* state = row->addChild<Row>();
            state->setLayoutHints({.preferredWidth = statusWidth, .margins = {}});
            if (level == "OK")
                state->addChild<design::Badge>("Lulus", design::Tone::Success);
            else if (level == "WARN")
                state->addChild<design::Badge>("Perhatian", design::Tone::Warning);
            else
                state->addChild<design::Badge>("Gagal", design::Tone::Error);

            details = row->addChild<Column>();
            details->setLayoutHints(design::fillWidth);
            auto* text = details->addChild<Label>(std::string(explanation));
            design::style(*text, design::TextStyle::Secondary);
            text->setWrap(true);
        } else if (!(imagesMissing && value == "-> sudo lapis init")) {
            auto* text = (details ? details : m_results)->addChild<Label>(std::string(value));
            design::style(*text, design::TextStyle::Secondary);
            text->setWrap(true);
        }
    }

    if (checks == 0 || crashed) {
        m_summary->setText("Pemeriksaan tidak dapat diselesaikan.");
    } else if (failures > 0 || exitCode != 0) {
        m_summary->setText("Ada persyaratan LAPIS yang belum terpenuhi.");
    } else if (warnings > 0) {
        m_summary->setText(std::to_string(checks - warnings) + " lulus, " + std::to_string(warnings) + " perlu perhatian.");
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
