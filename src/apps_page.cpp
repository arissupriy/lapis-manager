// SPDX-License-Identifier: MIT

#include "apps_page.h"

#include <filesystem>
#include <utility>

#include "access_details.h"
#include "app_shortcut.h"
#include "design.h"
#include "runtime_controller.h"
#include "ui/icon.h"
#include "ui/label.h"
#include "ui/list_view.h"
#include "ui/text_field.h"

namespace {

using namespace bayu::ui;

std::string appIconPath(const std::string& data, const std::string& package)
{
    const auto icon = std::filesystem::path(data) / "icons" / (package + ".png");
    std::error_code error;
    return !data.empty() && std::filesystem::is_regular_file(icon, error) ? icon.string() : "";
}

class AppRow : public Column
{
public:
    AppRow()
    {
        auto* row = addChild<Row>();
        row->setLayoutHints(design::fill);
        row->setMargins({design::spaceMedium, 0, design::spaceMedium, 0});
        row->setSpacing(12);
        icon = row->addChild<ThemeIcon>("package-x-generic-symbolic", 28);

        auto* labels = row->addChild<Column>();
        labels->setLayoutHints(design::fillWidth);
        labels->setSpacing(2);
        title = labels->addChild<Label>();
        design::style(*title, design::TextStyle::Body);
        title->setWeight(650);
        title->setElide(Label::Elide::Right);
        detail = labels->addChild<Label>();
        design::style(*detail, design::TextStyle::Secondary);
        detail->setElide(Label::Elide::Middle);
        shortcut = design::addButton(*row, "Pintasan…", "bookmark-new-symbolic");
        action = design::addButton(*row, "Buka", "go-next-symbolic");
        addChild<design::Divider>()->setLayoutHints(design::fillWidth);
    }

    ThemeIcon* icon;
    Label* title;
    Label* detail;
    design::ActionButton* shortcut;
    design::ActionButton* action;
};

} // namespace

AppsPage::AppsPage(Window& window, bayu::base::EventLoop& loop, RuntimeController& runtime)
    : m_runtime(runtime), m_process(&loop), m_picker(&window),
      m_removeDialog(&window, "Hapus aplikasi?", 460), m_intentDialog(&window, "Buka intent Android", 460)
{
    setMargins(Margins::all(design::pagePadding));
    setSpacing(design::spaceMedium);

    auto* header = addChild<Row>();
    header->setLayoutHints(design::fillWidth);
    header->setSpacing(design::spaceSmall);
    auto* heading = header->addChild<Label>("Aplikasi Android");
    heading->setFontSize(28);
    heading->setWeight(700);
    header->addStretch();
    m_install = design::addButton(*header, "Pasang APK…", "list-add-symbolic", design::ActionTone::Primary);
    m_install->onClicked = [this] { m_picker.open(); };

    auto* toolbar = addChild<Row>();
    m_toolbar = toolbar;
    toolbar->setLayoutHints(design::fillWidth);
    toolbar->setSpacing(design::spaceSmall);
    design::addButton(*toolbar, "Desktop Android", "view-fullscreen-symbolic")->onClicked = [this] {
        start(Job::Open, {"show-full-ui"}, "Membuka desktop Android…");
    };
    design::addButton(*toolbar, "Buka intent…", "link-symbolic")->onClicked = [this] { openIntentDialog(); };
    toolbar->addStretch();
    design::addButton(*toolbar, "Muat ulang", "view-refresh-symbolic")->onClicked = [this] { enter(); };

    auto* filters = addChild<Row>();
    m_filters = filters;
    filters->setLayoutHints(design::fillWidth);
    filters->setSpacing(design::spaceSmall);
    m_tabs = {
        filters->addChild<design::NavigationButton>("Aplikasi", "view-grid-symbolic"),
        filters->addChild<design::NavigationButton>("Paket pengguna", "package-x-generic-symbolic"),
    };
    m_tabs[0]->setLayoutHints({.preferredWidth = 108, .preferredHeight = 42, .margins = {}});
    m_tabs[1]->setLayoutHints({.preferredWidth = 154, .preferredHeight = 42, .margins = {}});
    for (std::size_t i = 0; i < m_tabs.size(); ++i)
        m_tabs[i]->onClicked = [this, i] { selectCatalog(i); };
    m_tabs[0]->setSelected(true);

    m_search = filters->addChild<TextField>();
    m_search->setLayoutHints({.fillWidth = true, .preferredHeight = 42, .margins = {}});
    m_search->setName("Cari nama atau paket");
    m_search->setPlaceholder("Cari nama atau paket");
    m_search->setPlaceholderColor(ColorRecipe(design::Color::SecondaryText));
    m_search->setMaximumLength(255);
    m_search->setSelectByMouse(true);
    m_search->onTextChanged = [this] { filter(); };

    auto* empty = addChild<design::Surface>();
    m_empty = empty;
    empty->setMargins(Margins::all(design::spaceLarge));
    empty->setSpacing(design::spaceSmall);
    m_title = empty->addChild<Label>();
    design::style(*m_title, design::TextStyle::Section);
    m_detail = empty->addChild<Label>();
    m_detail->setWrap(true);
    design::style(*m_detail, design::TextStyle::Secondary);
    auto* recovery = empty->addChild<Row>();
    m_runtimeLink = design::addButton(*recovery, "Buka Runtime", "phone-symbolic", design::ActionTone::Primary);
    m_runtimeLink->onClicked = [this] {
        if (onRuntimeRequested)
            onRuntimeRequested();
    };

    auto* catalog = addChild<design::Surface>();
    catalog->setLayoutHints(design::fill);
    catalog->setClipsChildren(true);
    catalog->setChildClipRadius(14);
    m_list = catalog->addChild<ListView>();
    m_list->setLayoutHints(design::fill);
    m_list->setRowHeight(62);
    m_list->createItem = [] { return std::make_unique<AppRow>(); };
    m_list->bindItem = [this](View* view, std::size_t index) {
        auto& row = static_cast<AppRow&>(*view);
        const auto& app = m_catalogs[m_catalog][m_results[index]];
        const auto icon = appIconPath(m_runtime.status().dataDirectory, app.package);
        if (!icon.empty()) {
            row.icon->setIconName(icon);
            row.icon->setColor(std::nullopt);
        } else {
            row.icon->setIconName("package-x-generic-symbolic");
            row.icon->setColor(ColorRecipe(design::Color::SecondaryText));
        }
        row.title->setText(app.label);
        row.title->setToolTip(app.label);
        row.detail->setText(m_catalog == 0 ? app.package : "Kode versi " + app.versionCode);
        row.action->setToolTip(app.package);
        row.shortcut->setVisible(m_catalog == 0);
        if (m_catalog == 0) {
            row.shortcut->setName("Pintasan " + app.label);
            row.shortcut->setToolTip("Kelola pintasan " + app.label + " di menu Bayu");
            row.shortcut->onClicked = [this, app] { openShortcutDialog(app); };
            row.action->setAction("Buka", "media-playback-start-symbolic", design::ActionTone::Secondary);
            row.action->setName("Buka " + app.label);
            row.action->onClicked = [this, package = app.package] {
                start(Job::Open, {"app", "launch", package}, "Membuka aplikasi…");
            };
        } else {
            row.action->setAction("Hapus…", "user-trash-symbolic", design::ActionTone::Secondary);
            row.action->setName("Hapus " + app.package);
            row.action->onClicked = [this, app] { confirmRemoval(app); };
        }
    };

    m_count = addChild<Label>();
    design::style(*m_count, design::TextStyle::Secondary);
    m_notice = addChild<Label>();
    m_notice->setWrap(true);
    showNotice({});

    m_picker.setTitle("Pilih APK untuk dipasang");
    m_picker.setAcceptLabel("Pasang");
    m_picker.setFilters({FileChooser::Filter::fromNameFilter("Paket Android (*.apk)")});
    m_picker.onAccepted = [this](const std::vector<std::string>& files, const std::string&) {
        if (!files.empty())
            start(Job::Install, {"app", "install", files.front()},
                "Memasang " + std::filesystem::path(files.front()).filename().string() + "…");
    };
    m_process.onFinished = [this](int code, bool crashed) { finished(code, crashed); };
    updateControls();
}

void AppsPage::enter()
{
    m_reloadOnReady = true;
    m_loaded.fill(false);
    m_runtime.refresh();
    updateRuntime();
}

void AppsPage::updateRuntime()
{
    if (!isVisible())
        return;
    if (!m_runtime.busy() && !runtimeReady()) {
        showNotice({});
        m_loaded.fill(false);
        for (auto& catalog : m_catalogs)
            catalog.clear();
        filter();
    }
    if (runtimeReady() && idle() && m_reloadOnReady)
        reload();
    else
        updateControls();
}

bool AppsPage::runtimeReady() const
{
    return !m_runtime.busy() && m_runtime.status().state == RuntimeState::Running;
}

bool AppsPage::idle() const
{
    return m_job == Job::Idle;
}

void AppsPage::selectCatalog(std::size_t catalog)
{
    if (catalog == m_catalog)
        return;
    m_catalog = catalog;
    for (std::size_t i = 0; i < m_tabs.size(); ++i)
        m_tabs[i]->setSelected(i == catalog);
    const char* prompt = catalog == 0 ? "Cari nama atau paket" : "Cari ID paket";
    m_search->setName(prompt);
    m_search->setPlaceholder(prompt);
    showNotice({});
    filter();
    if (!m_loaded[catalog])
        reload();
}

void AppsPage::reload()
{
    m_reloadOnReady = false;
    start(Job::Load, {"app", m_catalog == 0 ? "list" : "packages"},
        m_catalog == 0 ? "Memuat aplikasi…" : "Memuat paket…");
}

void AppsPage::filter()
{
    m_results.clear();
    const auto& catalog = m_catalogs[m_catalog];
    for (std::size_t i = 0; i < catalog.size(); ++i) {
        if (appMatches(catalog[i], m_search->text()))
            m_results.push_back(i);
    }
    m_list->setRowCount(m_results.size());
    if (!m_results.empty()) {
        m_list->scrollToRow(0);
        m_list->reload();
    }
    auto count = std::to_string(m_results.size());
    if (m_results.size() < catalog.size())
        count += " dari " + std::to_string(catalog.size());
    m_count->setText(count + (m_catalog == 0 ? " aplikasi" : " paket"));
    updateControls();
}

void AppsPage::updateControls()
{
    const bool running = m_runtime.status().state == RuntimeState::Running;
    const bool ready = runtimeReady() && idle();
    const bool showList = running && !m_results.empty();

    m_install->setEnabled(ready);
    m_toolbar->setVisible(running);
    m_toolbar->setEnabled(ready);
    m_filters->setVisible(running);
    m_filters->setEnabled(ready);
    m_list->parent()->setVisible(showList);
    m_list->setEnabled(ready);
    m_empty->setVisible(!showList);
    m_count->setVisible(showList && m_notice->text().empty());
    m_runtimeLink->parent()->setVisible(!running && !m_runtime.busy());

    if (showList)
        return;
    if (!running) {
        if (m_runtime.busy()) {
            m_title->setText("Memeriksa sesi Android…");
            m_detail->setText("Daftar akan tersedia setelah sesi siap.");
        } else if (m_runtime.status().state == RuntimeState::Frozen) {
            m_title->setText("Sesi Android dijeda");
            m_detail->setText("Lanjutkan sesi dari Runtime untuk membuka aplikasi.");
        } else if (m_runtime.status().state == RuntimeState::Stopped) {
            m_title->setText("Android belum berjalan");
            m_detail->setText("Mulai Android dari Runtime untuk membuka dan mengelola aplikasi.");
        } else {
            m_title->setText("Status Android belum diketahui");
            m_detail->setText("Buka Runtime untuk memeriksa koneksi ke LAPIS.");
        }
    } else if (m_job == Job::Load) {
        m_title->setText(m_catalog == 0 ? "Memuat aplikasi…" : "Memuat paket…");
        m_detail->setText("Mengambil daftar dari Android.");
    } else if (!m_loaded[m_catalog]) {
        m_title->setText("Daftar belum tersedia");
        m_detail->setText("Pilih Muat ulang untuk meminta daftar dari Android.");
    } else if (!m_search->text().empty()) {
        m_title->setText("Pencarian tidak menemukan hasil");
        m_detail->setText("Coba kata kunci lain atau kosongkan pencarian.");
    } else {
        m_title->setText(m_catalog == 0 ? "Belum ada aplikasi yang bisa dibuka" : "Belum ada paket pengguna");
        m_detail->setText("Pilih Pasang APK untuk menambahkan aplikasi.");
    }
}

void AppsPage::showNotice(std::string message, bool error)
{
    m_notice->setVisible(!message.empty());
    m_notice->setColor(ColorRecipe(error ? design::Color::ErrorText : design::Color::SecondaryText));
    m_notice->setText(std::move(message));
}

void AppsPage::start(Job job, const std::vector<std::string>& arguments, std::string pending)
{
    if (!runtimeReady() || !idle())
        return;

    if (m_process.start("lapis", arguments)) {
        m_job = job;
        showNotice(job == Job::Load && m_results.empty() ? std::string{} : std::move(pending));
    } else {
        showNotice("Perintah LAPIS tidak dapat dijalankan. Periksa instalasi di Doctor.", true);
    }
    updateControls();
}

void AppsPage::finished(int exitCode, bool crashed)
{
    const auto job = std::exchange(m_job, Job::Idle);
    if (exitCode != 0 || crashed) {
        m_catalogFeedback.clear();
        auto error = m_process.standardError();
        while (!error.empty() && (error.back() == '\n' || error.back() == '\r'))
            error.pop_back();
        showNotice(error.empty() ? "LAPIS tidak dapat menyelesaikan aksi." : std::move(error), true);
    } else if (job == Job::Load) {
        m_catalogs[m_catalog] = parseAppCatalog(m_process.standardOutput(), m_catalog == 1);
        m_loaded[m_catalog] = true;
        showNotice(std::exchange(m_catalogFeedback, {}));
        filter();
    } else if (job == Job::Install || job == Job::Remove) {
        m_loaded.fill(false);
        m_reloadOnReady = true;
        m_catalogFeedback = job == Job::Install ? "APK berhasil dipasang." : "Aplikasi telah dihapus.";
        showNotice(m_catalogFeedback);
    } else {
        showNotice("Permintaan buka dikirim ke Android.");
    }
    updateRuntime();
}

void AppsPage::openShortcutDialog(const AndroidApp& app)
{
    auto* parent = window();
    if (!parent)
        return;
    const auto applications = userApplicationsDirectory();
    const auto shortcut = readAppShortcut(applications, app.package);
    const bool managed = shortcut.state == ShortcutState::Managed;
    const bool available = shortcut.state != ShortcutState::Unavailable;
    m_shortcutDialog = std::make_unique<DialogWindow>(parent, "Pintasan menu Bayu", 520);
    auto* body = m_shortcutDialog->setContent<Column>();
    body->setMargins(Margins::all(design::spaceLarge));
    body->setSpacing(design::spaceMedium);

    auto* appTitle = body->addChild<Label>(app.label);
    design::style(*appTitle, design::TextStyle::Section);
    appTitle->setWrap(true);
    appTitle->setMaximumLineCount(2);
    auto* field = body->addChild<Column>();
    field->setLayoutHints(design::fillWidth);
    field->setSpacing(design::spaceSmall);
    design::style(*field->addChild<Label>("Nama di menu Bayu"), design::TextStyle::Body);
    auto* name = field->addChild<TextField>(managed ? shortcut.name : app.label + " (Android)");
    name->setName("Nama di menu Bayu");
    name->setMaximumLength(100);
    name->setSelectByMouse(true);
    name->setEnabled(available);
    name->setLayoutHints({.fillWidth = true, .preferredHeight = design::controlHeight, .margins = {}});
    auto* feedback = field->addChild<Label>(available ? "" : "Lokasi pintasan ini tidak dapat digunakan.");
    feedback->setWrap(true);
    feedback->setColor(ColorRecipe(design::Color::ErrorText));
    feedback->setVisible(!available);

    auto* actions = body->addChild<Row>();
    actions->setLayoutHints(design::fillWidth);
    actions->setSpacing(design::spaceSmall);
    auto* remove = design::addButton(*actions, "Hapus pintasan", "user-trash-symbolic", design::ActionTone::Danger);
    remove->setVisible(managed);
    actions->addStretch();
    auto* cancel = design::addButton(*actions, "Batal", "window-close-symbolic");
    auto* save = design::addButton(*actions, "Simpan pintasan", "document-save-symbolic", design::ActionTone::Primary);
    const auto updateSave = [name, save, available] {
        save->setEnabled(available && name->text().find_first_not_of(' ') != std::string::npos);
    };
    name->onTextChanged = updateSave;
    updateSave();
    cancel->onClicked = [this] { m_shortcutDialog->close(); };
    remove->onClicked = [this, applications, package = app.package, feedback] {
        if (removeAppShortcut(applications, package)) {
            showNotice("Pintasan dihapus dari menu Bayu.");
            updateControls();
            m_shortcutDialog->close();
        } else {
            feedback->setText("Pintasan tidak dapat dihapus.");
            feedback->setVisible(true);
        }
    };
    save->onClicked = [this, applications, package = app.package, name, feedback] {
        if (saveAppShortcut(applications, package, name->text(), appIconPath(m_runtime.status().dataDirectory, package))) {
            showNotice("Pintasan disimpan di menu Bayu.");
            updateControls();
            m_shortcutDialog->close();
        } else {
            feedback->setText("Pintasan tidak dapat disimpan. Periksa nama dan izin direktori aplikasi.");
            feedback->setVisible(true);
        }
    };
    name->onAccepted = save->onClicked;
    m_shortcutDialog->show();
    name->setFocus(FocusReason::Keyboard);
}

void AppsPage::confirmRemoval(const AndroidApp& app)
{
    auto* body = m_removeDialog.setContent<Column>();
    body->setMargins(Margins::all(design::spaceLarge));
    body->setSpacing(design::spaceMedium);
    auto* packageName = body->addChild<Label>(app.package);
    design::style(*packageName, design::TextStyle::Section);
    packageName->setWrap(true);
    packageName->setWrapAnywhere(true);
    auto* description = body->addChild<Label>("Aplikasi dan data lokalnya akan dihapus dari Android.");
    design::style(*description, design::TextStyle::Body);
    description->setWrap(true);
    auto* actions = body->addChild<Row>();
    actions->setSpacing(design::spaceSmall);
    actions->addStretch();
    auto* cancel = design::addButton(*actions, "Batal", "window-close-symbolic");
    cancel->onClicked = [this] { m_removeDialog.close(); };
    auto* remove = design::addButton(*actions, "Hapus aplikasi", "user-trash-symbolic", design::ActionTone::Danger);
    remove->onClicked = [this, package = app.package] {
        start(Job::Remove, {"app", "uninstall", package}, "Menghapus aplikasi…");
        m_removeDialog.close();
    };
    m_removeDialog.show();
    cancel->setFocus(FocusReason::Keyboard);
}

void AppsPage::openIntentDialog()
{
    auto* form = m_intentDialog.setContent<Column>();
    form->setMargins(Margins::all(design::spaceLarge));
    form->setSpacing(design::spaceSmall);
    design::style(*form->addChild<Label>("Aksi intent"), design::TextStyle::Body);
    auto* action = form->addChild<TextField>("android.intent.action.VIEW");
    action->setName("Aksi intent");
    action->setLayoutHints({.fillWidth = true, .preferredHeight = 42, .margins = {}});
    design::style(*form->addChild<Label>("URI tujuan"), design::TextStyle::Body);
    auto* uri = form->addChild<TextField>();
    uri->setName("URI tujuan");
    uri->setPlaceholder("https://contoh.id");
    uri->setPlaceholderColor(ColorRecipe(design::Color::SecondaryText));
    uri->setLayoutHints({.fillWidth = true, .preferredHeight = 42, .margins = {}});

    auto* error = form->addChild<Label>("Isi aksi dan URI lengkap, misalnya https://contoh.id.");
    error->setColor(ColorRecipe(design::Color::ErrorText));
    error->setWrap(true);
    error->setVisible(false);

    auto* buttons = form->addChild<Row>();
    buttons->setSpacing(design::spaceSmall);
    buttons->addStretch();
    design::addButton(*buttons, "Batal", "window-close-symbolic")->onClicked = [this] { m_intentDialog.close(); };
    auto* open = design::addButton(*buttons, "Buka di Android", "go-next-symbolic", design::ActionTone::Primary);
    open->onClicked = [this, action, uri, error] {
        const auto scheme = uri->text().find(':');
        if (action->text().empty() || scheme == 0 || scheme == std::string::npos) {
            error->setVisible(true);
            return;
        }
        start(Job::Open, {"app", "intent", action->text(), uri->text()}, "Membuka intent…");
        m_intentDialog.close();
    };
    uri->onAccepted = open->onClicked;
    m_intentDialog.show();
    uri->setFocus(FocusReason::Keyboard);
}
