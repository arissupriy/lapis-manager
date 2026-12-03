// SPDX-License-Identifier: MIT

#include <array>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "design.h"
#include "doctor_page.h"
#include "import_page.h"
#include "base/process.h"
#include "ui/application.h"
#include "ui/button.h"
#include "ui/icon.h"
#include "ui/label.h"
#include "ui/layout.h"
#include "ui/scroll_view.h"
#include "ui/window.h"
#include "ui/window_header.h"

namespace {

constexpr char applicationName[] = "Lapis Manager";

struct Status {
    const char* label;
    design::Tone tone;
};

Status runtimeStatus(std::string_view output)
{
    const auto line = output.substr(0, output.find('\n'));
    if (line == "container: RUNNING")
        return {"Berjalan", design::Tone::Success};
    if (line == "container: STOPPED")
        return {"Berhenti", design::Tone::Neutral};
    if (line == "container: FROZEN")
        return {"Dijeda", design::Tone::Warning};
    return {"Tidak dikenali", design::Tone::Warning};
}

std::string_view statusField(std::string_view output, std::string_view prefix)
{
    const auto start = output.find(prefix);
    if (start == std::string_view::npos)
        return {};
    const auto line = output.substr(start + prefix.size());
    const auto value = line.substr(0, line.find('\n'));
    const auto first = value.find_first_not_of(" \t");
    return first == std::string_view::npos ? std::string_view{} : value.substr(first);
}

} // namespace

int main(int argc, char** argv)
{
    if (argc == 2 && std::string_view(argv[1]) == "--version") {
        std::printf("%s %s\n", applicationName, LAPIS_MANAGER_VERSION);
        return 0;
    }

    bayu::ui::Application application(argc, argv);
    application.setApplicationId("lapis-manager");
    design::installTheme();

    bayu::ui::Window window;
    window.setTitle(applicationName);
    window.setMinimumSize({740, 500});
    window.resize({1040, 700});
    window.setBackgroundColor(bayu::ui::ColorRecipe(design::Color::Canvas));
    window.onCloseRequested = [&application] { application.quit(); };

    auto content = std::make_unique<bayu::ui::Column>();
    auto* chrome = content->addChild<design::Surface>(design::SurfaceType::Chrome);
    auto* header = chrome->addChild<bayu::ui::WindowHeader>(52);
    header->setName("main-title-bar");
    header->setLayoutHints(design::fillWidth);
    header->setButtonMargin(design::spaceMedium);
    header->setButtonsCentered(true);
    auto* headerContent = header->setContent<bayu::ui::Row>();
    headerContent->setMargins({design::pagePadding, 0, 0, 0});
    headerContent->setSpacing(design::spaceSmall);
    auto* appIcon = headerContent->addChild<bayu::ui::ThemeIcon>("phone-symbolic", 19);
    appIcon->setColor(bayu::ui::ColorRecipe(bayu::ui::ColorId::Highlight));
    auto* title = headerContent->addChild<bayu::ui::Label>(applicationName);
    design::style(*title, design::TextStyle::Title);

    content->addChild<design::Divider>()->setLayoutHints(design::fillWidth);
    auto* bodyLayout = content->addChild<bayu::ui::Row>();
    bodyLayout->setLayoutHints(design::fill);
    auto* navigation = bodyLayout->addChild<design::Surface>(design::SurfaceType::Chrome);
    navigation->setLayoutHints({.fillHeight = true, .preferredWidth = 180, .margins = {}});
    navigation->setMargins({12, design::spaceLarge, 12, design::spaceMedium});
    navigation->setSpacing(6);
    const std::array tabs{
        navigation->addChild<design::NavigationButton>("Runtime", "phone-symbolic"),
        navigation->addChild<design::NavigationButton>("Doctor", "utilities-system-monitor-symbolic"),
        navigation->addChild<design::NavigationButton>("Impor image", "folder-download-symbolic"),
    };
    bodyLayout->addChild<design::Divider>()->setLayoutHints({.fillHeight = true, .preferredWidth = 1, .margins = {}});

    auto* pages = bodyLayout->addChild<bayu::ui::Column>();
    pages->setLayoutHints(design::fill);
    auto* doctor = pages->addChild<DoctorPage>(application.loop());
    doctor->setLayoutHints(design::fill);
    auto* importer = pages->addChild<ImportPage>(window, application.loop());
    importer->setLayoutHints(design::fill);
    auto* statusPage = pages->addChild<bayu::ui::ScrollView>();
    statusPage->setLayoutHints(design::fill);
    auto* body = statusPage->setContent<bayu::ui::Column>();
    body->setMargins(bayu::ui::Margins::all(design::pagePadding));
    body->setSpacing(design::spaceMedium);
    design::addHero(*body, "phone-symbolic", "Status Android", "Keadaan kontainer LAPIS pada sesi desktop ini.");
    auto* current = body->addChild<design::Surface>();
    current->setMargins(bayu::ui::Margins::all(design::spaceLarge));
    current->setSpacing(design::spaceSmall);
    auto* actions = current->addChild<bayu::ui::Row>();
    actions->setLayoutHints(design::fillWidth);
    actions->setSpacing(design::spaceSmall);
    auto* container = actions->addChild<bayu::ui::Label>("Kontainer Android");
    design::style(*container, design::TextStyle::Section);
    auto* status = actions->addChild<design::Badge>("Memeriksa");
    actions->addStretch();
    auto* refresh = design::addButton(*actions, "Perbarui status");
    auto* detail = current->addChild<bayu::ui::Label>();
    design::style(*detail, design::TextStyle::Secondary);
    detail->setWrap(true);
    detail->setVisible(false);

    auto* properties = current->addChild<bayu::ui::Column>();
    properties->setLayoutHints(design::fillWidth);
    properties->setSpacing(design::spaceSmall);
    properties->setVisible(false);
    properties->addChild<design::Divider>()->setLayoutHints(design::fillWidth);
    struct Field {
        const char* prefix;
        const char* name;
        bayu::ui::Label* value = nullptr;
    };
    std::array fields{Field{"\nuser:", "Akun desktop"}, Field{"\nip:", "Alamat IP"}, Field{"\ndata:", "Direktori data"}};
    for (auto& field : fields) {
        auto* row = properties->addChild<bayu::ui::Row>();
        row->setLayoutHints(design::fillWidth);
        row->setSpacing(design::spaceSmall);
        auto* label = row->addChild<bayu::ui::Label>(field.name);
        label->setLayoutHints({.preferredWidth = 132, .margins = {}});
        design::style(*label, design::TextStyle::Secondary);
        field.value = row->addChild<bayu::ui::Label>();
        field.value->setLayoutHints(design::fillWidth);
        field.value->setWrap(true);
        design::style(*field.value, design::TextStyle::Body);
    }
    window.setContentView(std::move(content));

    bayu::base::Process query(&application.loop());
    query.onFinished = [&](int exitCode, bool crashed) {
        refresh->setEnabled(true);
        if (exitCode == 0 && !crashed) {
            const auto& output = query.standardOutput();
            const auto state = runtimeStatus(output);
            status->setStatus(state.label, state.tone);
            bool hasProperties = false;
            for (auto& field : fields) {
                const auto value = statusField(output, field.prefix);
                field.value->setText(std::string(value));
                field.value->parent()->setVisible(!value.empty());
                hasProperties |= !value.empty();
            }
            properties->setVisible(hasProperties);
            return;
        }

        status->setStatus("Tidak tersedia", design::Tone::Warning);
        const auto& error = query.standardError();
        detail->setText(error.empty() ? "Perintah lapis status gagal." : error);
        detail->setVisible(true);
    };
    const auto refreshStatus = [&] {
        status->setStatus("Memeriksa", design::Tone::Neutral);
        detail->setVisible(false);
        properties->setVisible(false);
        refresh->setEnabled(false);
        if (!query.start("lapis", {"status"})) {
            status->setStatus("Tidak tersedia", design::Tone::Warning);
            detail->setText("Perintah lapis tidak dapat dijalankan.");
            detail->setVisible(true);
            refresh->setEnabled(true);
        }
    };
    refresh->onClicked = refreshStatus;
    const auto showPage = [&](std::size_t index) {
        statusPage->setVisible(index == 0);
        doctor->setVisible(index == 1);
        importer->setVisible(index == 2);
        for (std::size_t i = 0; i < tabs.size(); ++i)
            tabs[i]->setSelected(i == index);
        if (index == 0 && !query.isRunning())
            refreshStatus();
        if (index == 1)
            doctor->run();
    };
    for (std::size_t i = 0; i < tabs.size(); ++i)
        tabs[i]->onClicked = [&, i] { showPage(i); };
    doctor->onImportRequested = [&] { showPage(2); };
    importer->onImagesInstalled = [doctor] { doctor->run(); };

    showPage(0);
    window.show();
    return application.run();
}
