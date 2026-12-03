// SPDX-License-Identifier: MIT

#include "display_page.h"

#include <utility>

#include "design.h"
#include "ui/combo_box.h"
#include "ui/label.h"
#include "ui/text_field.h"

namespace {

using namespace bayu::ui;

constexpr char lapisProgram[] = "/usr/bin/lapis";
constexpr char pkexecProgram[] = "/usr/bin/pkexec";
constexpr std::array fields{DisplayField::Scale, DisplayField::Windows, DisplayField::Size};

constexpr std::size_t indexOf(DisplayField field)
{
    return static_cast<std::size_t>(field);
}

} // namespace

DisplayPage::DisplayPage(bayu::base::EventLoop& loop) : m_process(&loop)
{
    auto* body = setContent<Column>();
    body->setMargins(Margins::all(design::pagePadding));
    body->setSpacing(design::spaceMedium);

    auto* header = body->addChild<Row>();
    header->setLayoutHints(design::fillWidth);
    header->setSpacing(design::spaceSmall);
    auto* heading = header->addChild<Column>();
    heading->setLayoutHints(design::fillWidth);
    heading->setSpacing(4);
    auto* title = heading->addChild<Label>("Tampilan Android");
    title->setFontSize(28);
    title->setWeight(700);
    auto* subtitle = heading->addChild<Label>("Perubahan berlaku saat Android dimulai ulang.");
    design::style(*subtitle, design::TextStyle::Secondary);
    subtitle->setWrap(true);
    m_refresh = design::addButton(*header, "Muat ulang", "view-refresh-symbolic");
    m_refresh->onClicked = [this] { refresh(); };

    auto* settings = body->addChild<design::Surface>();
    m_settings = settings;
    settings->setMargins({design::spaceMedium, design::spaceSmall, design::spaceMedium, design::spaceSmall});

    const auto addField = [&](DisplayField field, const char* heading, const char* description,
                              std::vector<std::string> options) {
        const auto index = indexOf(field);
        if (field != DisplayField::Scale)
            settings->addChild<design::Divider>()->setLayoutHints(design::fillWidth);
        auto* row = settings->addChild<Row>();
        row->setLayoutHints(design::fillWidth);
        row->setMargins({0, 10, 0, 10});
        row->setSpacing(12);

        auto* labels = row->addChild<Column>();
        labels->setLayoutHints({.preferredWidth = 146, .margins = {}});
        labels->setSpacing(4);
        design::style(*labels->addChild<Label>(heading), design::TextStyle::Section);
        auto* detail = labels->addChild<Label>(description);
        design::style(*detail, design::TextStyle::Secondary);
        detail->setWrap(true);

        auto* editors = row->addChild<Column>();
        editors->setLayoutHints(design::fillWidth);
        editors->setSpacing(design::spaceSmall);
        auto* choice = editors->addChild<ComboBox>(std::move(options));
        choice->setName(heading);
        choice->setLayoutHints({.fillWidth = true, .preferredHeight = design::controlHeight, .margins = {}});
        m_choices[index] = choice;
        choice->onActivated = [this](int) { updateControls(); };

        auto* apply = design::addButton(*row, "Simpan", "document-save-symbolic", design::ActionTone::Primary);
        apply->setName(std::string("Simpan ") + heading);
        m_save[index] = apply;
        apply->onClicked = [this, field] { save(field); };

        if (field == DisplayField::Scale) {
            m_scaleDetail = detail;
            auto* dpiRow = editors->addChild<Row>();
            m_dpiRow = dpiRow;
            dpiRow->setLayoutHints(design::fillWidth);
            dpiRow->setSpacing(design::spaceSmall);
            m_dpi = dpiRow->addChild<TextField>();
            m_dpi->setName("DPI kustom");
            m_dpi->setLayoutHints({.fillWidth = true, .preferredHeight = 40, .margins = {}});
            m_dpi->setInputPurpose(TextPurpose::Number);
            m_dpi->setPlaceholder("80–640");
            m_dpi->setPlaceholderColor(ColorRecipe(design::Color::SecondaryText));
            m_dpi->setSelectByMouse(true);
            m_dpi->onTextChanged = [this] { updateControls(); };
            m_dpi->onAccepted = [this] { save(DisplayField::Scale); };
            design::style(*dpiRow->addChild<Label>("DPI"), design::TextStyle::Secondary);
        }
    };

    addField(DisplayField::Scale, "Skala layar", "Kepadatan antarmuka", {"Tablet · 160 DPI", "Ponsel · 320 DPI", "DPI kustom"});
    addField(DisplayField::Windows, "Mode jendela", "Saat aplikasi dibuka", {"Bebas", "Maksimal"});
    addField(DisplayField::Size, "Ukuran jendela", "Area jendela Android", {"Ikuti aplikasi", "Seluas layar Android"});

    auto* feedback = body->addChild<design::Surface>();
    m_feedback = feedback;
    feedback->setMargins(Margins::all(design::spaceMedium));
    feedback->setSpacing(design::spaceSmall);
    auto* actions = feedback->addChild<Row>();
    actions->setLayoutHints(design::fillWidth);
    actions->setSpacing(design::spaceSmall);
    m_status = actions->addChild<Label>();
    m_status->setLayoutHints(design::fillWidth);
    m_status->setWrap(true);
    m_runtimeLink = design::addButton(*actions, "Buka Runtime", "phone-symbolic");
    m_runtimeLink->onClicked = [this] {
        if (onRuntimeRequested)
            onRuntimeRequested();
    };

    showStatus("Memuat konfigurasi tampilan…");
    updateControls();
    m_process.onFinished = [this](int code, bool crashed) { finished(code, crashed); };
}

void DisplayPage::refresh()
{
    if (m_job != Job::Idle)
        return;
    m_restartNeeded = false;
    for (const auto field : fields)
        m_keepDraft[indexOf(field)] = hasDraft(field);
    readSettings();
}

void DisplayPage::readSettings()
{
    if (m_process.start(lapisProgram, {"display"})) {
        m_job = Job::Read;
        showStatus(m_change ? "Memeriksa hasil simpan…" : "Membaca konfigurasi tampilan…");
    } else {
        m_saved.reset();
        showStatus("LAPIS tidak dapat dijalankan. Periksa instalasi di Doctor.", true);
        m_change.reset();
    }
    updateControls();
}

void DisplayPage::save(DisplayField field)
{
    if (m_job != Job::Idle || !hasDraft(field))
        return;
    auto argument = selectedArgument(field);
    if (argument.empty())
        return;

    for (const auto choice : fields)
        m_keepDraft[indexOf(choice)] = hasDraft(choice);
    if (m_process.start(pkexecProgram, {"--disable-internal-agent", lapisProgram, "display", argument})) {
        m_job = Job::Save;
        m_change = Change{field, std::move(argument)};
        showStatus("Menunggu otorisasi administrator…");
    } else {
        showStatus("Layanan otorisasi untuk menyimpan pengaturan tidak dapat dijalankan.", true);
    }
    updateControls();
}

void DisplayPage::finished(int exitCode, bool crashed)
{
    const auto job = std::exchange(m_job, Job::Idle);
    if (job == Job::Save) {
        if (!crashed && exitCode == 0) {
            m_keepDraft[indexOf(m_change->field)] = false;
            readSettings();
            return;
        }

        if (!crashed && exitCode == 126)
            showStatus("Penyimpanan dibatalkan.");
        else if (!crashed && exitCode == 127)
            showStatus("Otorisasi administrator tidak tersedia atau ditolak.", true);
        else
            showStatus("Pengaturan gagal disimpan. " + m_process.standardError(), true);
        m_change.reset();
    } else {
        m_saved = !crashed && exitCode == 0 ? parseDisplaySettings(m_process.standardOutput()) : std::nullopt;
        if (!m_saved) {
            showStatus((m_change ? "Hasil simpan belum dapat dikonfirmasi. " : std::string{}) +
                "Konfigurasi tampilan gagal dibaca. Pilih Muat ulang atau periksa Doctor. " + m_process.standardError(), true);
        } else {
            if (!m_keepDraft[indexOf(DisplayField::Scale)]) {
                m_choices[indexOf(DisplayField::Scale)]->setCurrentIndex(static_cast<int>(m_saved->scale));
                m_dpi->setText(std::to_string(m_saved->dpi));
            }
            if (!m_keepDraft[indexOf(DisplayField::Windows)])
                m_choices[indexOf(DisplayField::Windows)]->setCurrentIndex(static_cast<int>(m_saved->windows));
            if (!m_keepDraft[indexOf(DisplayField::Size)])
                m_choices[indexOf(DisplayField::Size)]->setCurrentIndex(static_cast<int>(m_saved->size));

            if (m_change && m_change->argument != displayArgument(*m_saved, m_change->field)) {
                showStatus("Konfigurasi yang dibaca berbeda dari nilai yang diminta.", true);
            } else if (m_change) {
                m_restartNeeded = true;
                showStatus("Pengaturan tersimpan. Mulai ulang Android untuk menerapkan.");
            } else {
                showStatus({});
            }
        }
        m_change.reset();
    }
    updateControls();
}

std::string DisplayPage::selectedArgument(DisplayField field) const
{
    const DisplaySettings selected{
        static_cast<DisplayScale>(m_choices[indexOf(DisplayField::Scale)]->currentIndex()),
        displayDpi(m_dpi->text()).value_or(0),
        static_cast<DisplayWindows>(m_choices[indexOf(DisplayField::Windows)]->currentIndex()),
        static_cast<DisplaySize>(m_choices[indexOf(DisplayField::Size)]->currentIndex())};
    if (field == DisplayField::Scale && selected.scale == DisplayScale::Custom && selected.dpi == 0)
        return {};
    return displayArgument(selected, field);
}

bool DisplayPage::hasDraft(DisplayField field) const
{
    return m_saved && selectedArgument(field) != displayArgument(*m_saved, field);
}

void DisplayPage::updateControls()
{
    const bool editable = m_job == Job::Idle && m_saved.has_value();
    const auto scale = static_cast<DisplayScale>(m_choices[indexOf(DisplayField::Scale)]->currentIndex());
    const bool custom = scale == DisplayScale::Custom;
    const bool validDpi = displayDpi(m_dpi->text()).has_value();
    const bool presetChange = m_saved && !custom && m_saved->scale != scale;
    m_scaleDetail->setText(custom && !validDpi ? "Masukkan 80–640 DPI" :
        presetChange ? "Preset mengatur ulang mode jendela." : "Kepadatan antarmuka");
    m_scaleDetail->setColor(ColorRecipe(custom && !validDpi ? design::Color::ErrorText : design::Color::SecondaryText));

    m_settings->setVisible(m_saved.has_value());
    m_settings->setEnabled(editable);
    m_dpiRow->setVisible(custom);
    for (const auto field : fields)
        m_save[indexOf(field)]->setEnabled(editable && hasDraft(field) && !selectedArgument(field).empty());
    m_refresh->setEnabled(m_job == Job::Idle);
    m_runtimeLink->setVisible(m_restartNeeded);
    m_runtimeLink->setEnabled(m_job == Job::Idle);
    m_feedback->setVisible(!m_status->text().empty() || m_restartNeeded);
}

void DisplayPage::showStatus(std::string message, bool error)
{
    m_status->setColor(ColorRecipe(error ? design::Color::ErrorText : design::Color::SecondaryText));
    m_status->setWrapAnywhere(error);
    m_status->setText(std::move(message));
    m_status->setVisible(!m_status->text().empty());
}
