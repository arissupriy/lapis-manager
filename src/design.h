// SPDX-License-Identifier: MIT

#pragma once

#include <cstdint>
#include <string>

#include "ui/button.h"
#include "ui/color_id.h"
#include "ui/layout.h"

namespace bayu::ui {
class Label;
class ThemeIcon;
}

namespace design {

inline constexpr double spaceSmall = 8;
inline constexpr double spaceMedium = 16;
inline constexpr double spaceLarge = 24;
inline constexpr double pagePadding = 28;
inline constexpr double controlHeight = 44;
inline constexpr bayu::ui::LayoutHints fillWidth{.fillWidth = true, .margins = {}};
inline constexpr bayu::ui::LayoutHints fill{.fillWidth = true, .fillHeight = true, .margins = {}};

enum class Color : std::uint16_t {
    Canvas = static_cast<std::uint16_t>(bayu::ui::ColorId::ApplicationFirst),
    Chrome,
    Card,
    Border,
    SecondaryText,
    Hero,
    HeroText,
    HeroSecondary,
    HeroIcon,
    NeutralFill,
    NeutralText,
    SuccessFill,
    SuccessText,
    WarningFill,
    WarningText,
    ErrorFill,
    ErrorText,
    NavigationHover,
    NavigationSelected,
    NavigationText,
    ActionPrimaryFill,
    ActionPrimaryText,
    ActionBorder,
    ActionWarningBorder,
    ActionDangerBorder,
    ActionDisabledFill,
    ActionDisabledText,
};

enum class SurfaceType { Card, Chrome, Hero, HeroIcon };
enum class Tone { Neutral, Success, Warning, Error };
enum class ActionTone { Secondary, Primary, Warning, Danger };
enum class TextStyle { Title, Section, Body, Secondary, HeroTitle, HeroDescription };

void installTheme();
void style(bayu::ui::Label& label, TextStyle textStyle);
bayu::ui::Label* addHero(bayu::ui::Column& page, const char* icon, const char* title, const char* description = "");

class ActionButton : public bayu::ui::Button
{
public:
    ActionButton(const char* text, const char* icon, ActionTone tone);
    void setAction(const char* text, const char* icon, ActionTone tone);
    bayu::ui::SizeF sizeHint() const override;

protected:
    void layout() override;
    void paint(bayu::ui::Painter& painter) override;
    void enabledChanged() override;
    void hoverChanged() override;
    void pointerPress(const bayu::ui::PointerEvent& event) override;
    void pointerRelease(const bayu::ui::PointerEvent& event) override;
    bool keyPress(const bayu::ui::KeyEvent& event) override;
    bool keyRelease(const bayu::ui::KeyEvent& event) override;
    void focusOut() override;

private:
    void updateForeground();

    bayu::ui::Row* m_content;
    bayu::ui::ThemeIcon* m_icon;
    bayu::ui::Label* m_label;
    ActionTone m_tone;
    bool m_pointerDown = false;
    bool m_keyDown = false;
};

ActionButton* addButton(bayu::ui::Row& row, const char* text, const char* icon, ActionTone tone = ActionTone::Secondary);

class Surface : public bayu::ui::Column
{
public:
    explicit Surface(SurfaceType type = SurfaceType::Card);

protected:
    void paint(bayu::ui::Painter& painter) override;

private:
    SurfaceType m_type;
};

class Badge : public bayu::ui::Row
{
public:
    Badge(std::string text, Tone tone = Tone::Neutral);
    void setStatus(std::string text, Tone tone);

protected:
    void paint(bayu::ui::Painter& painter) override;

private:
    bayu::ui::Label* m_label;
    Tone m_tone = Tone::Neutral;
};

class Divider : public bayu::ui::View
{
public:
    bayu::ui::SizeF sizeHint() const override { return {0, 1}; }

protected:
    void paint(bayu::ui::Painter& painter) override;
};

class NavigationButton : public bayu::ui::Button
{
public:
    NavigationButton(const char* text, const char* icon);
    void setSelected(bool selected);

protected:
    void layout() override;
    void paint(bayu::ui::Painter& painter) override;
    void pointerEnter() override;
    void pointerLeave() override;

private:
    bayu::ui::Row* m_content;
    bool m_selected = false;
    bool m_hovered = false;
};

} // namespace design
