// SPDX-License-Identifier: MIT

#include <array>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string_view>
#include <utility>

#include "access_page.h"
#include "apps_page.h"
#include "base/dbus.h"
#include "base/event_loop.h"
#include "base/process.h"
#include "design.h"
#include "display_page.h"
#include "doctor_page.h"
#include "import_page.h"
#include "monitor_page.h"
#include "runtime_controller.h"
#include "runtime_page.h"
#include "tray_ids.h"
#include "tray_summary.h"
#include "ui/application.h"
#include "ui/icon.h"
#include "ui/label.h"
#include "ui/layout.h"
#include "ui/window.h"
#include "ui/window_header.h"

namespace {

constexpr char applicationName[] = "Lapis Manager";
enum class Page { Runtime, Monitor, Apps, Access, Display, Doctor, Import };

} // namespace

int main(int argc, char** argv)
{
    if (argc > 1 && std::string_view(argv[1]) == tray::summaryArgument)
        return showTraySummary(argc, argv);

    if (argc == 2 && std::string_view(argv[1]) == "--version") {
        std::printf("%s %s\n", applicationName, LAPIS_MANAGER_VERSION);
        return 0;
    }

    bayu::ui::Application application(argc, argv);
    application.setApplicationId("lapis-manager");
    using namespace bayu::base::dbus;
    using namespace std::chrono_literals;
    auto* bus = application.platform() == bayu::ui::Application::Platform::Wayland ? application.sessionBus() : nullptr;
    if (bus && !bus->requestName(tray::windowService)) {
        Proxy running(bus, tray::windowService, tray::windowPath, tray::windowService);
        running.setTimeout(2s);
        return running.call("Activate", application.takeActivationToken()) ? 0 : 1;
    }
    design::installTheme();

    RuntimeController runtime(application.loop());
    bayu::ui::Window window;
    window.setTitle(applicationName);
    window.setMinimumSize({740, 500});
    window.resize({1040, 700});
    window.setBackgroundColor(bayu::ui::ColorRecipe(design::Color::Canvas));
    window.onCloseRequested = [&application] { application.quit(); };
    std::unique_ptr<Object> activation;
    if (bus) {
        activation = std::make_unique<Object>(bus, tray::windowPath, tray::windowService);
        activation->addMethod("Activate", [&window](const std::string& token) { window.activate(token); });
        activation->addMethod("Quit", [&application] {
            application.loop().post([&application] { application.quit(); });
        });
        activation->publish();
    }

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
        navigation->addChild<design::NavigationButton>("Monitor", "speedometer-symbolic"),
        navigation->addChild<design::NavigationButton>("Aplikasi", "view-grid-symbolic"),
        navigation->addChild<design::NavigationButton>("Izin & Akses", "security-high-symbolic"),
        navigation->addChild<design::NavigationButton>("Tampilan", "video-display-symbolic"),
        navigation->addChild<design::NavigationButton>("Doctor", "utilities-system-monitor-symbolic"),
        navigation->addChild<design::NavigationButton>("Impor image", "folder-download-symbolic"),
    };
    bodyLayout->addChild<design::Divider>()->setLayoutHints({.fillHeight = true, .preferredWidth = 1, .margins = {}});

    auto* pages = bodyLayout->addChild<bayu::ui::Column>();
    pages->setLayoutHints(design::fill);
    auto* doctor = pages->addChild<DoctorPage>(application.loop(), runtime);
    doctor->setLayoutHints(design::fill);
    auto* importer = pages->addChild<ImportPage>(window, application.loop());
    importer->setLayoutHints(design::fill);
    auto* runtimePage = pages->addChild<RuntimePage>(runtime);
    runtimePage->setLayoutHints(design::fill);
    bool trayRunning = false;
    NameWatch trayWatch;
    if (bus) {
        trayWatch = bus->watchName(tray::service, [&](const std::string& owner) {
            trayRunning = !owner.empty();
            runtimePage->setTrayStatus(trayRunning);
        });
    }
    runtimePage->onTrayRequested = [&] {
        if (!bus) {
            runtimePage->setTrayStatus(false, "D-Bus desktop tidak tersedia.");
            return;
        }
        std::error_code error;
        const auto current = std::filesystem::read_symlink("/proc/self/exe", error);
        const auto helper = current.parent_path() / tray::executable;
        if (error || !std::filesystem::is_regular_file(helper, error) ||
            bayu::base::Process::startDetached(helper.string()) < 0) {
            runtimePage->setTrayStatus(false, "Biner tray belum tersedia. Periksa pemasangan Lapis Manager.");
            return;
        }
        runtimePage->setTrayStatus(false, "Menghubungkan ke panel Bayu…", true);
        application.loop().startTimer(3s, false, [&, runtimePage] {
            if (!trayRunning)
                runtimePage->setTrayStatus(false, "Tray gagal terhubung ke panel Bayu.");
        });
    };
    auto* apps = pages->addChild<AppsPage>(window, application.loop(), runtime);
    apps->setLayoutHints(design::fill);
    auto* access = pages->addChild<AccessPage>(application.loop(), runtime);
    access->setLayoutHints(design::fill);
    auto* display = pages->addChild<DisplayPage>(application.loop());
    display->setLayoutHints(design::fill);
    auto* monitor = pages->addChild<MonitorPage>(application.loop(), runtime);
    monitor->setLayoutHints(design::fill);
    window.setContentView(std::move(content));
    runtime.onChanged = [runtimePage, apps, doctor, access] {
        runtimePage->update();
        apps->updateRuntime();
        doctor->updateRuntime();
        access->updateRuntime();
    };

    const auto showPage = [&](Page page) {
        runtimePage->setVisible(page == Page::Runtime);
        monitor->setVisible(page == Page::Monitor);
        monitor->setMonitoring(page == Page::Monitor);
        apps->setVisible(page == Page::Apps);
        access->setVisible(page == Page::Access);
        display->setVisible(page == Page::Display);
        doctor->setVisible(page == Page::Doctor);
        importer->setVisible(page == Page::Import);
        for (std::size_t i = 0; i < tabs.size(); ++i)
            tabs[i]->setSelected(i == static_cast<std::size_t>(page));
        if (page == Page::Runtime)
            runtime.refresh();
        if (page == Page::Apps)
            apps->enter();
        if (page == Page::Access)
            access->enter();
        if (page == Page::Display)
            display->refresh();
        if (page == Page::Doctor)
            doctor->enter();
    };
    for (std::size_t i = 0; i < tabs.size(); ++i)
        tabs[i]->onClicked = [&, i] { showPage(static_cast<Page>(i)); };
    apps->onRuntimeRequested = [&] { showPage(Page::Runtime); };
    display->onRuntimeRequested = [&] { showPage(Page::Runtime); };
    doctor->onRuntimeRequested = [&] { showPage(Page::Runtime); };
    doctor->onAccessRequested = [&] { showPage(Page::Access); };
    doctor->onImportRequested = [&] { showPage(Page::Import); };
    importer->onImagesInstalled = [doctor] { doctor->run(); };
    importer->onStartRequested = [&] {
        showPage(Page::Runtime);
        runtime.startAfterImport();
    };

    showPage(Page::Runtime);
    window.show();
    const int exitCode = application.run();
    runtime.onChanged = {};
    return exitCode;
}
