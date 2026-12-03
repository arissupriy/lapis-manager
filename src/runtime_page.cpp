// SPDX-License-Identifier: MIT

#include "runtime_page.h"

#include <string>
#include <utility>

#include "design.h"
#include "runtime_controller.h"
#include "ui/label.h"

namespace {

struct Presentation {
    const char* state;
    const char* summary;
    design::Tone tone;
};

Presentation describe(RuntimeState state, bool busy)
{
    switch (state) {
    case RuntimeState::Running:
        return {"Berjalan", "Kontainer aktif di sesi desktop ini.", design::Tone::Success};
    case RuntimeState::Stopped:
        return {"Berhenti", "Mulai sesi untuk menggunakan aplikasi Android.", design::Tone::Neutral};
    case RuntimeState::Frozen:
        return {"Dijeda", "Lanjutkan sesi untuk menggunakan kembali aplikasi Android.", design::Tone::Warning};
    case RuntimeState::Unknown:
        if (busy)
            return {"Memeriksa", "Membaca keadaan kontainer LAPIS…", design::Tone::Neutral};
        return {"Belum diketahui", "Periksa status layanan LAPIS pada sesi desktop ini.", design::Tone::Warning};
    }
    return {};
}

} // namespace

RuntimePage::RuntimePage(RuntimeController& runtime) : m_runtime(runtime)
{
    using namespace bayu::ui;

    auto* body = setContent<Column>();
    body->setMargins(Margins::all(design::pagePadding));
    body->setSpacing(design::spaceMedium);
    m_summary = design::addHero(*body, "phone-symbolic", "Runtime Android");

    auto* controls = body->addChild<design::Surface>();
    controls->setMargins(Margins::all(design::spaceLarge));
    controls->setSpacing(design::spaceMedium);
    auto* header = controls->addChild<Row>();
    header->setLayoutHints(design::fillWidth);
    header->setSpacing(design::spaceSmall);
    design::style(*header->addChild<Label>("Kontrol sesi"), design::TextStyle::Section);
    m_state = header->addChild<design::Badge>("");
    header->addStretch();
    m_refresh = design::addButton(*header, "Perbarui status", "view-refresh-symbolic");
    m_refresh->onClicked = [this] { m_runtime.refresh(); };

    auto* actions = controls->addChild<Row>();
    actions->setLayoutHints(design::fillWidth);
    actions->setSpacing(design::spaceSmall);
    m_start = design::addButton(*actions, "Mulai Android", "media-playback-start-symbolic", design::ActionTone::Primary);
    m_start->onClicked = [this] { m_runtime.perform(RuntimeAction::Start); };
    m_pause = design::addButton(*actions, "Jeda", "media-playback-pause-symbolic", design::ActionTone::Warning);
    m_pause->setLayoutHints({.preferredWidth = 120, .margins = {}});
    m_pause->onClicked = [this] {
        m_runtime.perform(m_runtime.status().state == RuntimeState::Frozen ? RuntimeAction::Resume : RuntimeAction::Freeze);
    };
    m_restart = design::addButton(*actions, "Mulai ulang", "system-reboot-symbolic");
    m_restart->onClicked = [this] { m_runtime.perform(RuntimeAction::Restart); };
    m_stop = design::addButton(*actions, "Hentikan", "media-playback-stop-symbolic", design::ActionTone::Danger);
    m_stop->onClicked = [this] { m_runtime.perform(RuntimeAction::Stop); };

    m_feedback = controls->addChild<Label>();
    m_feedback->setWrap(true);
    design::style(*m_feedback, design::TextStyle::Secondary);

    auto* trayCard = body->addChild<design::Surface>();
    trayCard->setMargins(Margins::all(design::spaceMedium));
    auto* trayRow = trayCard->addChild<Row>();
    trayRow->setLayoutHints(design::fillWidth);
    trayRow->setSpacing(design::spaceMedium);
    auto* trayLabels = trayRow->addChild<Column>();
    trayLabels->setSpacing(4);
    trayLabels->setLayoutHints(design::fillWidth);
    design::style(*trayLabels->addChild<Label>("Tray Bayu"), design::TextStyle::Section);
    m_trayDetail = trayLabels->addChild<Label>();
    m_trayDetail->setWrap(true);
    design::style(*m_trayDetail, design::TextStyle::Secondary);
    m_trayButton = design::addButton(*trayRow, "Aktifkan tray", "system-run-symbolic");
    m_trayButton->onClicked = [this] {
        if (onTrayRequested)
            onTrayRequested();
    };
    setTrayStatus(false);

    auto* properties = body->addChild<design::Surface>();
    m_properties = properties;
    properties->setMargins(Margins::all(design::spaceLarge));
    properties->setSpacing(design::spaceSmall);
    design::style(*properties->addChild<Label>("Detail kontainer"), design::TextStyle::Section);
    properties->addChild<design::Divider>()->setLayoutHints(design::fillWidth);

    constexpr std::array fieldNames{"Akun desktop", "Alamat IP", "Direktori data"};
    for (std::size_t i = 0; i < fieldNames.size(); ++i) {
        auto* row = properties->addChild<Row>();
        row->setLayoutHints(design::fillWidth);
        row->setSpacing(design::spaceSmall);
        auto* name = row->addChild<Label>(fieldNames[i]);
        name->setLayoutHints({.preferredWidth = 130, .margins = {}});
        design::style(*name, design::TextStyle::Secondary);
        m_values[i] = row->addChild<Label>();
        m_values[i]->setLayoutHints(design::fillWidth);
        m_values[i]->setWrap(true);
        m_values[i]->setWrapAnywhere(true);
        design::style(*m_values[i], design::TextStyle::Body);
    }
    update();
}

void RuntimePage::setTrayStatus(bool active, std::string detail, bool starting)
{
    if (detail.empty())
        detail = active ? "Kelola sesi dari panel Bayu saat jendela ditutup." : "Akses kontrol Android dari panel Bayu.";
    m_trayDetail->setText(std::move(detail));
    m_trayButton->setAction(active ? "Tray aktif" : "Aktifkan tray",
        active ? "emblem-ok-symbolic" : "system-run-symbolic", design::ActionTone::Secondary);
    m_trayButton->setEnabled(!active && !starting);
}

void RuntimePage::update()
{
    const auto& current = m_runtime.status();
    const auto presentation = describe(current.state, m_runtime.busy());
    m_summary->setText(presentation.summary);
    m_state->setStatus(presentation.state, presentation.tone);

    const bool frozen = current.state == RuntimeState::Frozen;
    const bool active = current.state == RuntimeState::Running || frozen;
    if (frozen)
        m_pause->setAction("Lanjutkan", "media-playback-start-symbolic", design::ActionTone::Primary);
    else
        m_pause->setAction("Jeda", "media-playback-pause-symbolic", design::ActionTone::Warning);
    m_start->setVisible(!active);
    m_pause->setVisible(active);
    m_restart->setVisible(active);
    m_stop->setVisible(active);
    m_pause->setEnabled(m_runtime.canPerform(frozen ? RuntimeAction::Resume : RuntimeAction::Freeze));
    m_start->setEnabled(m_runtime.canPerform(RuntimeAction::Start));
    m_restart->setEnabled(m_runtime.canPerform(RuntimeAction::Restart));
    m_stop->setEnabled(m_runtime.canPerform(RuntimeAction::Stop));
    m_refresh->setEnabled(!m_runtime.busy());

    m_feedback->setColor(bayu::ui::ColorRecipe(m_runtime.hasError() ? design::Color::ErrorText : design::Color::SecondaryText));
    m_feedback->setText(m_runtime.message());
    m_feedback->setVisible(!m_runtime.message().empty());

    const std::array values{&current.desktopUser, &current.ipAddress, &current.dataDirectory};
    bool showProperties = false;
    for (std::size_t i = 0; i < values.size(); ++i) {
        m_values[i]->setText(*values[i]);
        m_values[i]->parent()->setVisible(!values[i]->empty());
        showProperties |= !values[i]->empty();
    }
    m_properties->setVisible(showProperties);
}
