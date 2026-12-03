// SPDX-License-Identifier: MIT

#include "design.h"

#include <array>
#include <utility>

#include "ui/button.h"
#include "ui/color_provider.h"
#include "ui/event.h"
#include "ui/icon.h"
#include "ui/label.h"
#include "ui/painter.h"

namespace design {
namespace {

using namespace bayu::ui;

constexpr double cardRadius = 14;
constexpr double iconRadius = 12;
constexpr double actionRadius = 8;

struct BadgeColors {
    Color fill;
    Color text;
};

constexpr std::array badgeColors{
    BadgeColors{Color::NeutralFill, Color::NeutralText},
    BadgeColors{Color::SuccessFill, Color::SuccessText},
    BadgeColors{Color::WarningFill, Color::WarningText},
    BadgeColors{Color::ErrorFill, Color::ErrorText},
};

struct ActionColors {
    Color fill;
    Color text;
    Color border;
};

constexpr std::array actionColors{
    ActionColors{Color::Card, Color::NeutralText, Color::ActionBorder},
    ActionColors{Color::ActionPrimaryFill, Color::ActionPrimaryText, Color::ActionPrimaryFill},
    ActionColors{Color::WarningFill, Color::WarningText, Color::ActionWarningBorder},
    ActionColors{Color::ErrorFill, Color::ErrorText, Color::ActionDangerBorder},
};

} // namespace

void installTheme()
{
    ColorProvider::addMixer([](ColorMixer& mixer, const Theme& theme) {
        const auto color = [&](std::uint32_t light, std::uint32_t dark) {
            return bayu::ui::Color::rgb(theme.darkMode ? dark : light);
        };
        mixer[Color::Canvas] = color(0xF2F5FA, 0x141922);
        mixer[Color::Chrome] = color(0xFFFFFF, 0x1A212C);
        mixer[Color::Card] = color(0xFFFFFF, 0x1D2632);
        mixer[Color::Border] = color(0xDDE5EF, 0x364354);
        mixer[Color::SecondaryText] = color(0x4C5D71, 0xAEBFD1);
        mixer[Color::Hero] = color(0x142D49, 0x233B57);
        mixer[Color::HeroText] = color(0xFFFFFF, 0xFFFFFF);
        mixer[Color::HeroSecondary] = color(0xCBDDEF, 0xD2E0EF);
        mixer[Color::HeroIcon] = color(0x244462, 0x36536D);
        mixer[Color::NeutralFill] = color(0xEDF2F8, 0x354354);
        mixer[Color::NeutralText] = color(0x3D5068, 0xE0EAF7);
        mixer[Color::SuccessFill] = color(0xE2F5EC, 0x1C4638);
        mixer[Color::SuccessText] = color(0x14604A, 0xA5F0CF);
        mixer[Color::WarningFill] = color(0xFFF2D5, 0x4D3A19);
        mixer[Color::WarningText] = color(0x78470E, 0xFFD792);
        mixer[Color::ErrorFill] = color(0xFCE8E8, 0x4C3038);
        mixer[Color::ErrorText] = color(0x96313D, 0xFFC1C7);
        mixer[Color::NavigationHover] = color(0xEDF3FA, 0x263345);
        mixer[Color::NavigationSelected] = color(0xDBE9FA, 0x2D4463);
        mixer[Color::NavigationText] = color(0x213B59, 0xE6EFFB);
        mixer[Color::ActionPrimaryFill] = color(0x1B52AA, 0x90BBFF);
        mixer[Color::ActionPrimaryText] = color(0xFFFFFF, 0x102441);
        mixer[Color::ActionBorder] = color(0x78889C, 0x6D7F97);
        mixer[Color::ActionWarningBorder] = color(0xA37126, 0xC4974D);
        mixer[Color::ActionDangerBorder] = color(0xAF5864, 0xC87784);
        mixer[Color::ActionDisabledFill] = color(0xE8EDF4, 0x293441);
        mixer[Color::ActionDisabledText] = color(0x57677A, 0x9CAEC1);
    });
}

void style(Label& label, TextStyle textStyle)
{
    switch (textStyle) {
    case TextStyle::Title:
        label.setFontSize(16);
        label.setWeight(650);
        break;
    case TextStyle::Section:
        label.setFontSize(15);
        label.setWeight(650);
        break;
    case TextStyle::Body:
        label.setFontSize(14);
        break;
    case TextStyle::Secondary:
        label.setFontSize(13);
        label.setColor(ColorRecipe(Color::SecondaryText));
        break;
    case TextStyle::HeroTitle:
        label.setFontSize(28);
        label.setWeight(700);
        label.setColor(ColorRecipe(Color::HeroText));
        break;
    case TextStyle::HeroDescription:
        label.setFontSize(14);
        label.setColor(ColorRecipe(Color::HeroSecondary));
        break;
    }
}

ActionButton::ActionButton(const char* text, const char* icon, ActionTone tone)
    : m_content(addChild<Row>()), m_icon(m_content->addChild<ThemeIcon>(icon, 16)),
      m_label(m_content->addChild<Label>(text)), m_tone(tone)
{
    setName(text);
    setTracksHover(true);
    m_content->setMargins({15, 0, 15, 0});
    m_content->setSpacing(spaceSmall);
    m_label->setFontSize(13);
    m_label->setWeight(650);
    m_label->setFadesWhenDisabled(false);
    updateForeground();
}

void ActionButton::setAction(const char* text, const char* icon, ActionTone tone)
{
    if (m_tone == tone && m_label->text() == text && m_icon->iconName() == icon)
        return;
    m_tone = tone;
    setName(text);
    m_label->setText(text);
    m_icon->setIconName(icon);
    updateForeground();
}

SizeF ActionButton::sizeHint() const
{
    return {m_content->sizeHint().width, controlHeight};
}

void ActionButton::layout()
{
    Button::layout();
    const auto rect = localRect();
    const auto contentWidth = m_content->sizeHint().width;
    m_content->setGeometry({(rect.width - contentWidth) / 2, 0, contentWidth, rect.height});
}

void ActionButton::paint(Painter& painter)
{
    const auto rect = localRect();
    const RectF face{3, 3, rect.width - 6, rect.height - 6};
    const auto [fill, text, border] = actionColors[static_cast<std::size_t>(m_tone)];
    if (isEnabled()) {
        painter.drawRoundedRect(face, {actionRadius, 0, Corners::Circular}, color(fill), 1, color(border));
        if (m_keyDown || (isHovered() && m_pointerDown))
            painter.fillRoundedRect(face, actionRadius, color(text).withAlpha(0.14));
        else if (isHovered())
            painter.fillRoundedRect(face, actionRadius, color(text).withAlpha(0.07));
    } else {
        painter.fillRoundedRect(face, actionRadius, color(Color::ActionDisabledFill));
    }
    if (hasVisibleFocus())
        painter.strokeRoundedRect(rect, actionRadius + 3, color(ColorId::ButtonFocusRing), 2);
}

void ActionButton::updateForeground()
{
    const auto text = isEnabled() ? actionColors[static_cast<std::size_t>(m_tone)].text : Color::ActionDisabledText;
    m_label->setColor(ColorRecipe(text));
    m_icon->setColor(ColorRecipe(text));
    requestPaint();
}

void ActionButton::enabledChanged()
{
    Button::enabledChanged();
    if (!isEnabled()) {
        m_pointerDown = false;
        m_keyDown = false;
    }
    updateForeground();
}

void ActionButton::hoverChanged()
{
    requestPaint();
}

void ActionButton::pointerPress(const PointerEvent& event)
{
    if (event.button == MouseButton::Left) {
        m_pointerDown = true;
        requestPaint();
    }
    Button::pointerPress(event);
}

void ActionButton::pointerRelease(const PointerEvent& event)
{
    if (event.button == MouseButton::Left) {
        m_pointerDown = false;
        requestPaint();
    }
    Button::pointerRelease(event);
}

bool ActionButton::keyPress(const KeyEvent& event)
{
    const bool handled = Button::keyPress(event);
    if (handled && isEnabled()) {
        m_keyDown = true;
        requestPaint();
    }
    return handled;
}

bool ActionButton::keyRelease(const KeyEvent& event)
{
    m_keyDown = false;
    requestPaint();
    return Button::keyRelease(event);
}

void ActionButton::focusOut()
{
    m_keyDown = false;
    Button::focusOut();
    requestPaint();
}

ActionButton* addButton(Row& row, const char* text, const char* icon, ActionTone tone)
{
    return row.addChild<ActionButton>(text, icon, tone);
}

Label* addHero(Column& page, const char* icon, const char* title, const char* description)
{
    auto* hero = page.addChild<Surface>(SurfaceType::Hero);
    hero->setMargins(Margins::all(spaceLarge));
    auto* row = hero->addChild<Row>();
    row->setLayoutHints(fillWidth);
    row->setSpacing(spaceMedium);

    auto* iconTile = row->addChild<Surface>(SurfaceType::HeroIcon);
    iconTile->setLayoutHints({.preferredWidth = 52, .preferredHeight = 52, .margins = {}});
    iconTile->setMargins(Margins::all(12));
    auto* glyph = iconTile->addChild<ThemeIcon>(icon, 28);
    glyph->setColor(ColorRecipe(Color::HeroText));

    auto* text = row->addChild<Column>();
    text->setLayoutHints(fillWidth);
    text->setSpacing(4);
    auto* heading = text->addChild<Label>(title);
    style(*heading, TextStyle::HeroTitle);
    heading->setWrap(true);
    auto* detail = text->addChild<Label>(description);
    detail->setWrap(true);
    style(*detail, TextStyle::HeroDescription);
    return detail;
}

Surface::Surface(SurfaceType type) : m_type(type)
{
    setLayoutHints(fillWidth);
}

void Surface::paint(Painter& painter)
{
    switch (m_type) {
    case SurfaceType::Card:
        painter.drawRoundedRect(localRect(), {cardRadius, 0, Corners::Circular}, color(Color::Card), 1, color(Color::Border));
        break;
    case SurfaceType::Chrome:
        painter.fillRect(localRect(), color(Color::Chrome));
        break;
    case SurfaceType::Hero:
        painter.fillRoundedRect(localRect(), cardRadius, color(Color::Hero));
        break;
    case SurfaceType::HeroIcon:
        painter.fillRoundedRect(localRect(), iconRadius, color(Color::HeroIcon));
        break;
    }
}

Badge::Badge(std::string text, Tone tone)
    : m_label(addChild<Label>())
{
    setMargins({10, 4, 10, 4});
    m_label->setFontSize(12);
    m_label->setWeight(650);
    setStatus(std::move(text), tone);
}

void Badge::setStatus(std::string text, Tone tone)
{
    m_tone = tone;
    m_label->setText(std::move(text));
    m_label->setColor(ColorRecipe(badgeColors[static_cast<std::size_t>(tone)].text));
    requestPaint();
}

void Badge::paint(Painter& painter)
{
    painter.fillRoundedRect(localRect(), localRect().height / 2, color(badgeColors[static_cast<std::size_t>(m_tone)].fill));
}

void Divider::paint(Painter& painter)
{
    painter.fillRect(localRect(), color(Color::Border));
}

NavigationButton::NavigationButton(const char* text, const char* icon)
    : m_content(addChild<Row>())
{
    setName(text);
    setLayoutHints({.fillWidth = true, .preferredHeight = 42, .margins = {}});
    m_content->setMargins({12, 0, 12, 0});
    m_content->setSpacing(10);
    m_content->addChild<ThemeIcon>(icon, 18)->setColor(ColorRecipe(Color::NavigationText));
    auto* label = m_content->addChild<Label>(text);
    style(*label, TextStyle::Body);
    label->setWeight(600);
    label->setColor(ColorRecipe(Color::NavigationText));
}

void NavigationButton::setSelected(bool selected)
{
    if (m_selected != selected) {
        m_selected = selected;
        requestPaint();
    }
}

void NavigationButton::layout()
{
    Button::layout();
    m_content->setGeometry(localRect());
}

void NavigationButton::paint(Painter& painter)
{
    if (m_selected || m_hovered)
        painter.fillRoundedRect(localRect(), 9, color(m_selected ? Color::NavigationSelected : Color::NavigationHover));
    if (hasVisibleFocus())
        painter.strokeRoundedRect(localRect(), 9, color(ColorId::ButtonFocusRing), 2);
}

void NavigationButton::pointerEnter()
{
    Button::pointerEnter();
    m_hovered = true;
    requestPaint();
}

void NavigationButton::pointerLeave()
{
    Button::pointerLeave();
    m_hovered = false;
    requestPaint();
}

} // namespace design
