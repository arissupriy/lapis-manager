// SPDX-License-Identifier: MIT

#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "doctor_page.h"
#include "import_page.h"
#include "base/process.h"
#include "ui/application.h"
#include "ui/button.h"
#include "ui/label.h"
#include "ui/layout.h"
#include "ui/segmented_control.h"
#include "ui/window.h"
#include "ui/window_header.h"

namespace {

const char* statusLabel(std::string_view output)
{
    const auto line = output.substr(0, output.find('\n'));
    if (line == "container: RUNNING")
        return "Android berjalan";
    if (line == "container: STOPPED")
        return "Android berhenti";
    if (line == "container: FROZEN")
        return "Android dijeda";
    return "Status Android tidak dikenali";
}

} // namespace

int main(int argc, char** argv)
{
    if (argc == 2 && std::string_view(argv[1]) == "--version") {
        std::puts("Lapis Tools " LAPIS_TOOLS_VERSION);
        return 0;
    }

    bayu::ui::Application application(argc, argv);
    application.setApplicationId("lapis-tools");

    bayu::ui::Window window;
    window.setTitle("Lapis Tools");
    window.setMinimumSize({440, 330});
    window.resize({680, 535});
    window.onCloseRequested = [&application] { application.quit(); };

    auto content = std::make_unique<bayu::ui::Column>();
    auto* header = content->addChild<bayu::ui::WindowHeader>();
    auto* headerContent = header->setContent<bayu::ui::Row>();
    headerContent->setMargins({16, 0, 0, 0});
    auto* title = headerContent->addChild<bayu::ui::Label>("Lapis Tools");
    title->setWeight(600);

    auto* tabs = content->addChild<bayu::ui::TabBar>(std::vector<std::string>{"Doctor", "Impor image", "Status"});
    tabs->setLayoutHints({.fillWidth = true, .margins = {}});
    auto* doctor = content->addChild<DoctorPage>(application.loop());
    doctor->setLayoutHints({.fillWidth = true, .fillHeight = true, .margins = {}});
    auto* importer = content->addChild<ImportPage>(window, application.loop());
    importer->setLayoutHints({.fillWidth = true, .fillHeight = true, .margins = {}});
    importer->setVisible(false);
    auto* body = content->addChild<bayu::ui::Column>();
    body->setLayoutHints({.fillWidth = true, .fillHeight = true, .margins = {}});
    body->setVisible(false);
    body->setMargins(bayu::ui::Margins::all(20));
    body->setSpacing(10);
    auto* status = body->addChild<bayu::ui::Label>();
    status->setFontSize(20);
    status->setWeight(600);
    auto* detail = body->addChild<bayu::ui::Label>();
    detail->setWrap(true);
    detail->setVisible(false);

    auto* actions = body->addChild<bayu::ui::Row>();
    auto* refresh = actions->addChild<bayu::ui::Button>("Perbarui status");
    actions->addStretch();
    window.setContentView(std::move(content));

    bayu::base::Process query(&application.loop());
    query.onFinished = [&](int exitCode, bool crashed) {
        refresh->setEnabled(true);
        if (exitCode == 0 && !crashed) {
            status->setText(statusLabel(query.standardOutput()));
            return;
        }

        status->setText("Status Android tidak tersedia");
        const auto& error = query.standardError();
        detail->setText(error.empty() ? "Perintah lapis status gagal." : error);
        detail->setVisible(true);
    };
    const auto refreshStatus = [&] {
        status->setText("Memeriksa status Android…");
        detail->setVisible(false);
        refresh->setEnabled(false);
        if (!query.start("lapis", {"status"})) {
            status->setText("Status Android tidak tersedia");
            detail->setText("Perintah lapis tidak dapat dijalankan.");
            detail->setVisible(true);
            refresh->setEnabled(true);
        }
    };
    refresh->onClicked = refreshStatus;
    const auto showPage = [&](int index) {
        doctor->setVisible(index == 0);
        importer->setVisible(index == 1);
        body->setVisible(index == 2);
        if (index == 2 && !query.isRunning())
            refreshStatus();
    };
    tabs->onCurrentChanged = showPage;
    doctor->onImportRequested = [&] {
        tabs->setCurrentIndex(1);
        showPage(1);
    };
    importer->onImagesInstalled = [doctor] { doctor->run(); };

    window.show();
    doctor->run();
    return application.run();
}
