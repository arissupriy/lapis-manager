// SPDX-License-Identifier: MIT

#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <string>
#include <string_view>

#include "base/process.h"
#include "ui/file_chooser.h"
#include "ui/scroll_view.h"

namespace bayu::ui {
class Button;
class Column;
class Label;
class ProgressBar;
}

class ImportPage : public bayu::ui::ScrollView
{
public:
    ImportPage(bayu::ui::Window& window, bayu::base::EventLoop& loop);
    ~ImportPage() override;
    std::function<void()> onImagesInstalled;
    std::function<void()> onStartRequested;

private:
    struct Picker {
        bayu::ui::Button* choose = nullptr;
        bayu::ui::Label* selected = nullptr;
        std::string path;
    };

    void addPicker(bayu::ui::Column& body, std::size_t index, const char* title, const char* filename, const char* url);
    void updateControls();
    void importImages();
    void setStatus(std::string text);
    void showProgress(std::string_view output);
    void finishImport(int exitCode, bool crashed);

    std::array<Picker, 2> m_pickers;
    std::size_t m_currentPicker = 0;
    bool m_cancelRequested = false;
    bool m_done = false;
    std::string m_pendingProgress;
    bayu::ui::Label* m_status;
    bayu::ui::ProgressBar* m_progress;
    bayu::ui::Button* m_import;
    bayu::ui::Button* m_cancel;
    bayu::ui::Button* m_start;
    bayu::ui::FileChooser m_chooser;
    bayu::base::Process m_importer;
};
