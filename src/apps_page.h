// SPDX-License-Identifier: MIT

#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "app_catalog.h"
#include "base/process.h"
#include "ui/dialog_window.h"
#include "ui/file_chooser.h"
#include "ui/layout.h"

class RuntimeController;

namespace bayu::ui {
class Button;
class Label;
class ListView;
class TextField;
class View;
class Window;
}

namespace design {
class NavigationButton;
}

class AppsPage : public bayu::ui::Column
{
public:
    AppsPage(bayu::ui::Window& window, bayu::base::EventLoop& loop, RuntimeController& runtime);
    void enter();
    void updateRuntime();
    std::function<void()> onRuntimeRequested;

private:
    enum class Job { Idle, Load, Open, Install, Remove };

    void selectCatalog(std::size_t catalog);
    void reload();
    void filter();
    bool runtimeReady() const;
    bool idle() const;
    void updateControls();
    void showNotice(std::string message, bool error = false);
    void start(Job job, const std::vector<std::string>& arguments, std::string pending);
    void finished(int exitCode, bool crashed);
    void confirmRemoval(const AndroidApp& app);
    void openIntentDialog();
    void openShortcutDialog(const AndroidApp& app);

    RuntimeController& m_runtime;
    bayu::base::Process m_process;
    bayu::ui::FileChooser m_picker;
    bayu::ui::DialogWindow m_removeDialog;
    bayu::ui::DialogWindow m_intentDialog;
    std::unique_ptr<bayu::ui::DialogWindow> m_shortcutDialog;
    std::array<std::vector<AndroidApp>, 2> m_catalogs;
    std::array<bool, 2> m_loaded{};
    std::vector<std::size_t> m_results;
    std::string m_catalogFeedback;
    std::size_t m_catalog = 0;
    Job m_job = Job::Idle;
    bool m_reloadOnReady = false;

    std::array<design::NavigationButton*, 2> m_tabs{};
    bayu::ui::TextField* m_search;
    bayu::ui::ListView* m_list;
    bayu::ui::View* m_toolbar;
    bayu::ui::View* m_filters;
    bayu::ui::View* m_empty;
    bayu::ui::Label* m_title;
    bayu::ui::Label* m_detail;
    bayu::ui::Label* m_notice;
    bayu::ui::Label* m_count;
    bayu::ui::Button* m_install;
    bayu::ui::Button* m_runtimeLink;
};
