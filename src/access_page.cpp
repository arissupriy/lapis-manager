// SPDX-License-Identifier: MIT

#include "access_page.h"

#include <utility>

#include "design.h"
#include "runtime_controller.h"
#include "ui/label.h"
#include "ui/layout.h"

namespace {

using namespace bayu::ui;

Label* addLabel(Column& column, const char* text, design::TextStyle style)
{
    auto* label = column.addChild<Label>(text);
    design::style(*label, style);
    label->setWrap(true);
    label->setWrapAnywhere(true);
    return label;
}

const char* adbStatus(AdbState state)
{
    switch (state) {
    case AdbState::Disconnected: return "Terputus";
    case AdbState::Connected: return "Terhubung";
    case AdbState::Unauthorized: return "Belum diotorisasi";
    case AdbState::Offline: return "Offline";
    case AdbState::Unavailable: return "Status tidak tersedia";
    }
    return "";
}

std::string associationSource(const MimeAssociation& association)
{
    if (association.managed)
        return "Dikelola Lapis Manager";
    std::string source;
    if (association.isDefault)
        source = "Pilihan bawaan";
    if (association.isAdded)
        source += source.empty() ? "Ditambahkan" : " · Ditambahkan";
    if (association.isExcluded)
        source += source.empty() ? "Dikecualikan" : " · Dikecualikan";
    return source;
}

} // namespace

AccessPage::AccessPage(bayu::base::EventLoop& loop, RuntimeController& runtime)
    : m_runtime(runtime), m_process(&loop)
{
    auto* body = setContent<Column>();
    body->setMargins({design::pagePadding, design::spaceMedium, design::pagePadding, design::pagePadding});
    body->setSpacing(design::spaceMedium);

    auto* title = addLabel(*body, "Izin & Akses", design::TextStyle::Title);
    title->setFontSize(28);
    title->setWeight(700);

    auto* card = body->addChild<design::Surface>();
    card->setMargins(Margins::all(design::spaceMedium));
    card->setSpacing(design::spaceMedium);

    auto* adb = card->addChild<Column>();
    adb->setSpacing(design::spaceSmall);
    design::style(*adb->addChild<Label>("Debugging Android (ADB)"), design::TextStyle::Section);
    m_adbStatus = addLabel(*adb, "", design::TextStyle::Body);
    m_adbHint = addLabel(*adb, "", design::TextStyle::Secondary);
    auto* actions = adb->addChild<Row>();
    actions->setSpacing(design::spaceSmall);
    m_connect = design::addButton(*actions, "Sambungkan", "network-wired-symbolic", design::ActionTone::Primary);
    m_connect->onClicked = [this] { start(Job::Connect); };
    m_check = design::addButton(*actions, "Periksa status", "view-refresh-symbolic");
    m_check->onClicked = [this] { start(Job::Check); };
    m_disconnect = design::addButton(*actions, "Putuskan", "network-offline-symbolic");
    m_disconnect->onClicked = [this] { start(Job::Disconnect); };

    card->addChild<design::Divider>()->setLayoutHints(design::fillWidth);
    auto* shares = card->addChild<Column>();
    shares->setSpacing(design::spaceSmall);
    design::style(*shares->addChild<Label>("Folder bersama"), design::TextStyle::Section);
    m_folder = addLabel(*shares, "", design::TextStyle::Body);
    addLabel(*shares, "LAPIS 0.6 memasang direktori data Android. Folder pribadi seperti Dokumen dan Unduhan tidak dipasang otomatis.",
        design::TextStyle::Secondary);

    auto* files = body->addChild<Column>();
    files->setLayoutHints(design::fillWidth);
    files->setSpacing(design::spaceSmall);
    auto* filesHeading = files->addChild<Row>();
    filesHeading->setLayoutHints(design::fillWidth);
    filesHeading->setSpacing(design::spaceSmall);
    design::style(*filesHeading->addChild<Label>("Asosiasi berkas"), design::TextStyle::Section);
    filesHeading->addStretch();
    design::addButton(*filesHeading, "Muat ulang", "view-refresh-symbolic")->onClicked = [this] { reloadAssociations(); };
    m_mimeStatus = addLabel(*files, "", design::TextStyle::Secondary);
    m_mimeRows = files->addChild<Column>();
    m_mimeRows->setLayoutHints(design::fillWidth);
    m_mimeRows->setSpacing(design::spaceSmall);

    m_process.onFinished = [this](int code, bool crashed) { finished(code, crashed); };
    updateRuntime();
}

void AccessPage::enter()
{
    m_adbProgram = findAdb();
    reloadAssociations();
    m_runtime.refresh();
    updateRuntime();
}

void AccessPage::updateRuntime()
{
    const auto& status = m_runtime.status();
    const bool running = status.state == RuntimeState::Running;
    const bool frozen = status.state == RuntimeState::Frozen;
    const auto target = running || frozen ? lapisAdbTarget(status.ipAddress) : std::string{};
    if (m_target != target) {
        m_target = target;
        m_checked = false;
        m_adbFeedback.clear();
    }
    const bool idle = m_job == Job::Idle;
    const bool available = !m_adbProgram.empty() && !m_target.empty() && !m_runtime.busy();
    const bool connected = m_checked && m_adbState == AdbState::Connected;
    const bool hasTransport = m_checked && (connected || m_adbState == AdbState::Offline ||
        m_adbState == AdbState::Unauthorized);
    m_connect->setEnabled(idle && available && running && !connected);
    m_check->setEnabled(idle && available);
    m_disconnect->setVisible(hasTransport);
    m_disconnect->setEnabled(idle && available);

    std::string label = m_adbProgram.empty() ? "ADB belum terpasang" :
        m_target.empty() ? "Alamat Android belum tersedia" :
        m_checked ? adbStatus(m_adbState) : "Belum diperiksa";
    if (!m_target.empty())
        label += " · " + m_target;
    m_adbStatus->setText(std::move(label));
    m_adbStatus->setColor(ColorRecipe(connected && running ? design::Color::SuccessText : design::Color::NeutralText));

    const char* hint = m_adbProgram.empty() ? "Pasang paket android-tools untuk menggunakan ADB." :
        m_runtime.busy() ? "Memeriksa sesi Android…" :
        frozen ? "Android sedang dijeda. Lanjutkan sesi sebelum menyambungkan ADB." :
        m_target.empty() ? "Mulai Android di Runtime untuk memeriksa koneksi." :
        hasTransport ? "Putuskan mengakhiri koneksi LAPIS. Otorisasi kunci tersimpan di Android." :
        "Sambungkan akan mengotorisasi kunci ADB komputer ini.";
    m_adbHint->setText(m_adbFeedback.empty() ? hint : m_adbFeedback);

    m_folder->setText((running || frozen) && !status.dataDirectory.empty() && status.dataDirectory.front() == '/' ?
        status.dataDirectory + " → /data (baca dan tulis)" : "Mount /data muncul saat sesi Android aktif.");
}

void AccessPage::start(Job job)
{
    if (m_job != Job::Idle || m_adbProgram.empty() || m_target.empty() || m_runtime.busy())
        return;
    if (job == Job::Connect && m_runtime.status().state != RuntimeState::Running)
        return;

    m_job = job;
    m_jobTarget = m_target;
    m_adbFeedback = job == Job::Check ? "Memeriksa koneksi LAPIS…" :
        job == Job::Connect ? "Mengotorisasi kunci dan menyambungkan ADB…" : "Memutuskan koneksi LAPIS…";
    std::vector<std::string> args{"--kill-after=2s", "12s"};
    if (job == Job::Connect)
        args.insert(args.end(), {"/usr/bin/lapis", "adb", "connect"});
    else if (job == Job::Disconnect)
        args.insert(args.end(), {m_adbProgram, "disconnect", m_jobTarget});
    else
        args.insert(args.end(), {m_adbProgram, "devices"});
    if (!m_process.start("/usr/bin/timeout", args)) {
        finished(-1, true);
        return;
    }
    updateRuntime();
}

void AccessPage::finished(int exitCode, bool crashed)
{
    const auto job = std::exchange(m_job, Job::Idle);
    if (m_jobTarget != m_target) {
        updateRuntime();
        return;
    }
    if (crashed || exitCode != 0) {
        m_checked = false;
        m_adbFeedback = exitCode == 124 ? "ADB tidak merespons. Coba periksa ulang." :
            "Perintah ADB gagal. Periksa pemasangan dan status Android.";
    } else if (job == Job::Check) {
        m_adbState = lapisAdbState(m_process.standardOutput(), m_target);
        m_checked = true;
        m_adbFeedback.clear();
    } else {
        m_checked = false;
        m_adbFeedback.clear();
        if (!m_runtime.busy()) {
            start(Job::Check);
            return;
        }
    }
    updateRuntime();
}

void AccessPage::reloadAssociations()
{
    m_applications = userApplicationsDirectory();
    const auto associations = lapisMimeAssociations(desktopMimePaths(), m_applications);
    while (!m_mimeRows->children().empty())
        m_mimeRows->takeChild(m_mimeRows->children().back().get());
    m_mimeStatus->setText(associations.empty() ? "Belum ada asosiasi berkas LAPIS yang tercatat." :
        "Entri MIME LAPIS yang tercatat pada desktop.");

    for (const auto& association : associations) {
        auto* card = m_mimeRows->addChild<design::Surface>();
        card->setLayoutHints(design::fillWidth);
        card->setMargins(Margins::all(design::spaceMedium));
        auto* row = card->addChild<Row>();
        row->setLayoutHints(design::fillWidth);
        row->setSpacing(design::spaceSmall);
        auto* details = row->addChild<Column>();
        details->setLayoutHints(design::fillWidth);
        details->setSpacing(4);
        addLabel(*details, association.mimeType.c_str(), design::TextStyle::Body)->setWeight(650);
        const auto identity = (association.name.empty() ? association.desktopId : association.name) +
            " · " + associationSource(association);
        addLabel(*details, identity.c_str(), design::TextStyle::Secondary);
        if (association.managed) {
            auto* revoke = design::addButton(*row, "Cabut…", "edit-delete-symbolic", design::ActionTone::Danger);
            revoke->setName("Cabut asosiasi " + association.mimeType);
            revoke->onClicked = [this, association] { confirmRevoke(association); };
        }
    }
}

void AccessPage::confirmRevoke(const MimeAssociation& association)
{
    auto* parent = window();
    if (!parent)
        return;
    // Bayu releases the native dialog and contents on close.
    m_revokeDialog = std::make_unique<DialogWindow>(parent, "Cabut asosiasi berkas?", 470);
    auto* body = m_revokeDialog->setContent<Column>();
    body->setMargins(Margins::all(design::spaceLarge));
    body->setSpacing(design::spaceMedium);
    addLabel(*body, association.mimeType.c_str(), design::TextStyle::Section);
    addLabel(*body, "Hapus handler Lapis Manager untuk tipe berkas ini?", design::TextStyle::Body);
    auto* actions = body->addChild<Row>();
    actions->setSpacing(design::spaceSmall);
    actions->addStretch();
    auto* cancel = design::addButton(*actions, "Batal", "window-close-symbolic");
    cancel->onClicked = [this] { m_revokeDialog->close(); };
    auto* revoke = design::addButton(*actions, "Cabut asosiasi", "edit-delete-symbolic", design::ActionTone::Danger);
    revoke->onClicked = [this, applications = m_applications, association] {
        const bool removed = revokeManagedMimeAssociation(applications, association);
        m_revokeDialog->close();
        reloadAssociations();
        m_mimeStatus->setText(removed ? "Asosiasi dicabut." : "Asosiasi tidak dapat dicabut. Daftar sudah dimuat ulang.");
    };
    m_revokeDialog->show();
    cancel->setFocus(FocusReason::Keyboard);
}
