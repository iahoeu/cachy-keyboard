#pragma once

#include <QApplication>
#include <QColor>
#include <QPalette>
#include <QString>
#include <QStyleFactory>
#include <QStyleHints>

enum class ThemeMode { System, Dark, Light };

struct ThemeColors {
    bool dark = true;
    QColor bg;
    QColor surface;
    QColor surface2;
    QColor chassis;
    QColor key;
    QColor keyHover;
    QColor keyMod;
    QColor border;
    QColor borderStrong;
    QColor text;
    QColor textMuted;

    // Iaho brand colors: I = #1C2B57, a = #49517E
    QColor brandI{"#1C2B57"};
    QColor brandA{"#49517E"};
    QColor primary;
    QColor primaryHover;
    QColor primaryBorder;
    QColor primarySoft;
    QColor primaryFg{"#FFFFFF"};

    QColor heldBg{"#1C2B57"};
    QColor heldBorder;
    QColor heldFg;

    QColor subAltGr;
    QColor dead;
    QColor dirty;
    QColor activeDot;
};

inline ThemeMode themeModeFromString(const QString &value)
{
    if (value == QStringLiteral("dark"))
        return ThemeMode::Dark;
    if (value == QStringLiteral("light"))
        return ThemeMode::Light;
    return ThemeMode::System;
}

inline QString themeModeToString(ThemeMode mode)
{
    switch (mode) {
    case ThemeMode::Dark:
        return QStringLiteral("dark");
    case ThemeMode::Light:
        return QStringLiteral("light");
    case ThemeMode::System:
        return QStringLiteral("system");
    }
    return QStringLiteral("system");
}

inline bool isSystemDark()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    if (const auto *hints = QApplication::styleHints()) {
        const auto scheme = hints->colorScheme();
        if (scheme == Qt::ColorScheme::Dark)
            return true;
        if (scheme == Qt::ColorScheme::Light)
            return false;
    }
#endif
    return QApplication::palette().color(QPalette::Window).lightness() < 128;
}

inline ThemeColors resolveTheme(ThemeMode mode)
{
    const bool dark = mode == ThemeMode::Dark || (mode == ThemeMode::System && isSystemDark());
    ThemeColors t;
    t.dark = dark;
    if (dark) {
        t.bg = QColor("#111521");
        t.surface = QColor("#171C2B");
        t.surface2 = QColor("#1E2538");
        t.chassis = QColor("#131826");
        t.key = QColor("#20273B");
        t.keyHover = QColor("#273049");
        t.keyMod = QColor("#181E2E");
        t.border = QColor("#2B344E");
        t.borderStrong = QColor("#3B4769");
        t.text = QColor("#EDF1FA");
        t.textMuted = QColor("#93A0BF");

        t.primary = QColor("#39487A");
        t.primaryHover = QColor("#49517E");
        t.primaryBorder = QColor("#6471A3");
        t.primarySoft = QColor("#232B45");
        t.heldBg = QColor("#1C2B57");
        t.heldBorder = QColor("#5E6DA3");
        t.heldFg = QColor("#F5F7FC");

        t.subAltGr = QColor("#8FA3D9");
        t.dead = QColor("#7DA2DB");
        t.dirty = QColor("#E5A93B");
        t.activeDot = QColor("#34C77B");
    } else {
        t.bg = QColor("#F3F5F9");
        t.surface = QColor("#FFFFFF");
        t.surface2 = QColor("#EEF1F7");
        t.chassis = QColor("#E6EAF2");
        t.key = QColor("#FFFFFF");
        t.keyHover = QColor("#F7F9FC");
        t.keyMod = QColor("#ECEFF6");
        t.border = QColor("#D2D8E6");
        t.borderStrong = QColor("#B6C0D6");
        t.text = QColor("#161E33");
        t.textMuted = QColor("#586380");

        t.primary = QColor("#1C2B57");
        t.primaryHover = QColor("#49517E");
        t.primaryBorder = QColor("#1C2B57");
        t.primarySoft = QColor("#E6EAF5");
        t.heldBg = QColor("#1C2B57");
        t.heldBorder = QColor("#1C2B57");
        t.heldFg = QColor("#FFFFFF");

        t.subAltGr = QColor("#49517E");
        t.dead = QColor("#35508C");
        t.dirty = QColor("#D98218");
        t.activeDot = QColor("#1F9D5A");
    }
    return t;
}

inline QPalette buildThemePalette(const ThemeColors &t)
{
    QPalette p;
    p.setColor(QPalette::Window, t.bg);
    p.setColor(QPalette::WindowText, t.text);
    p.setColor(QPalette::Base, t.surface);
    p.setColor(QPalette::AlternateBase, t.surface2);
    p.setColor(QPalette::ToolTipBase, t.surface2);
    p.setColor(QPalette::ToolTipText, t.text);
    p.setColor(QPalette::Text, t.text);
    p.setColor(QPalette::Button, t.surface2);
    p.setColor(QPalette::ButtonText, t.text);
    p.setColor(QPalette::BrightText, t.primaryFg);
    p.setColor(QPalette::Highlight, t.primary);
    p.setColor(QPalette::HighlightedText, t.primaryFg);
    p.setColor(QPalette::PlaceholderText, t.textMuted);
    p.setColor(QPalette::Mid, t.border);
    p.setColor(QPalette::Dark, t.borderStrong);
    p.setColor(QPalette::Disabled, QPalette::Text, t.textMuted);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, t.textMuted);
    p.setColor(QPalette::Disabled, QPalette::WindowText, t.textMuted);
    return p;
}

inline QString buildThemeStyleSheet(const ThemeColors &t)
{
    const auto dirtyBg = t.dark ? QStringLiteral("rgba(229, 169, 59, 0.15)")
                                : QStringLiteral("rgba(217, 130, 24, 0.12)");
    const auto dirtyBorder = t.dark ? QStringLiteral("rgba(229, 169, 59, 0.38)")
                                    : QStringLiteral("rgba(217, 130, 24, 0.38)");

    QString css = QStringLiteral(R"(
QWidget {
    color: @text@;
    font-size: 13px;
}
QMainWindow, QWidget#editorRoot {
    background-color: @bg@;
}
QFrame#toolbarBar {
    background-color: @surface@;
    border-bottom: 1px solid @border@;
}
QFrame#stageFrame {
    background-color: @bg@;
    border-bottom: 1px solid @border@;
}
QFrame#kbChassis {
    background-color: @chassis@;
    border: 1px solid @border@;
    border-radius: 8px;
}
QFrame#workspaceFrame {
    background-color: @surface@;
}
QFrame#cardPanel {
    background-color: @bg@;
    border: 1px solid @border@;
    border-radius: 8px;
}
QFrame#statusBarFrame {
    background-color: @surface2@;
    border-top: 1px solid @border@;
}
QFrame#segmentedBox {
    background-color: @surface@;
    border: 1px solid @border@;
    border-radius: 6px;
}
QPushButton, QToolButton {
    background-color: @surface2@;
    color: @text@;
    border: 1px solid @border@;
    border-radius: 6px;
    padding: 5px 11px;
    font-weight: 500;
}
QPushButton:hover, QToolButton:hover {
    background-color: @keyHover@;
    border-color: @primaryBorder@;
}
QPushButton:pressed, QToolButton:pressed {
    background-color: @primarySoft@;
}
QPushButton:disabled, QToolButton:disabled {
    color: @textMuted@;
    background-color: @surface@;
    border-color: @border@;
}
QToolButton::menu-indicator {
    image: none;
    width: 0px;
}
QPushButton#primaryButton {
    background-color: @primary@;
    color: @primaryFg@;
    border: 1px solid @primaryBorder@;
    font-weight: 600;
}
QPushButton#primaryButton:hover {
    background-color: @primaryHover@;
    border-color: @primaryBorder@;
}
QPushButton#primaryButton:disabled {
    background-color: @surface2@;
    color: @textMuted@;
    border-color: @border@;
}
QPushButton#portableButton[active="true"] {
    background-color: @heldBg@;
    color: @heldFg@;
    border: 1px solid @heldBorder@;
    font-weight: 600;
}
QPushButton#ghostButton, QToolButton#ghostButton {
    background-color: transparent;
    border: 1px solid transparent;
    color: @textMuted@;
    padding: 4px 8px;
}
QPushButton#ghostButton:hover, QToolButton#ghostButton:hover {
    background-color: @surface2@;
    color: @text@;
    border-color: @border@;
}
QPushButton#smallButton {
    padding: 3px 9px;
    font-size: 12px;
    border-radius: 5px;
}
QPushButton#layerTab {
    background-color: transparent;
    border: 1px solid transparent;
    border-radius: 4px;
    color: @textMuted@;
    padding: 3px 10px;
    font-size: 12px;
    font-weight: 500;
}
QPushButton#layerTab:hover {
    color: @text@;
    background-color: @surface2@;
}
QPushButton#layerTab:checked {
    background-color: @heldBg@;
    color: @heldFg@;
    border: 1px solid @heldBorder@;
}
QScrollBar:vertical {
    background-color: transparent;
    width: 10px;
    margin: 0;
}
QScrollBar::handle:vertical {
    background-color: @primaryBorder@;
    border-radius: 3px;
    min-height: 24px;
    margin: 0 2px;
}
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0;
}
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
    background-color: transparent;
}
QComboBox {
    background-color: @surface2@;
    color: @text@;
    border: 1px solid @border@;
    border-radius: 6px;
    padding: 4px 26px 4px 10px;
    min-height: 22px;
}
QComboBox:hover {
    border-color: @primaryBorder@;
}
QComboBox::drop-down {
    subcontrol-origin: padding;
    subcontrol-position: center right;
    width: 22px;
    border: none;
}
QComboBox QAbstractItemView {
    background-color: @surface@;
    color: @text@;
    border: 1px solid @primaryBorder@;
    selection-background-color: @primary@;
    selection-color: @primaryFg@;
    outline: 0;
}
QLineEdit, QPlainTextEdit {
    background-color: @surface@;
    color: @text@;
    border: 1px solid @border@;
    border-radius: 6px;
    padding: 5px 8px;
    selection-background-color: @primary@;
    selection-color: @primaryFg@;
}
QLineEdit:focus, QPlainTextEdit:focus {
    border-color: @primaryBorder@;
}
QLineEdit#levelInput {
    background-color: @bg@;
    border-radius: 5px;
    padding: 3px 7px;
    font-family: "Cascadia Mono", "JetBrains Mono", "Consolas", monospace;
    font-size: 12px;
}
QFrame#levelRow {
    background-color: @surface@;
    border: 1px solid @border@;
    border-radius: 6px;
}
QFrame#levelRow[activeLayer="true"] {
    background-color: @primarySoft@;
    border: 1px solid @primaryBorder@;
}
QLabel#miniKeycap {
    background-color: @heldBg@;
    color: @heldFg@;
    border: 1px solid @heldBorder@;
    border-bottom: 3px solid @primaryHover@;
    border-radius: 6px;
    font-size: 16px;
    font-weight: 700;
}
QLabel#glyphBox {
    background-color: @surface2@;
    color: @text@;
    border: 1px solid @border@;
    border-radius: 5px;
    font-size: 14px;
    font-weight: 600;
}
QLabel#glyphBox[empty="true"] {
    color: @textMuted@;
    font-weight: 400;
}
QLabel#modPill {
    background-color: @surface2@;
    color: @text@;
    border: 1px solid @border@;
    border-radius: 4px;
    padding: 2px 7px;
    font-size: 11px;
    font-weight: 500;
}
QLabel#modPill[plain="true"] {
    background-color: transparent;
    border-color: transparent;
    color: @textMuted@;
    padding-left: 2px;
}
QLabel#dirtyBadge {
    background-color: @dirtyBg@;
    color: @dirty@;
    border: 1px solid @dirtyBorder@;
    border-radius: 10px;
    padding: 2px 8px;
    font-size: 11px;
    font-weight: 600;
}
QLabel#panelTitle {
    font-size: 13px;
    font-weight: 600;
    color: @text@;
}
QLabel#mutedLabel {
    font-size: 11px;
    color: @textMuted@;
}
QFrame#traceCard {
    background-color: @surface@;
    border: 1px solid @border@;
    border-radius: 6px;
}
QLabel#traceMono {
    font-family: "Cascadia Mono", "JetBrains Mono", "Consolas", monospace;
    font-size: 11.5px;
    color: @text@;
}
QScrollArea#levelsScroll {
    background: transparent;
    border: none;
}
QScrollArea#levelsScroll > QWidget > QWidget {
    background: transparent;
}
QMenu {
    background-color: @surface@;
    color: @text@;
    border: 1px solid @border@;
    border-radius: 6px;
    padding: 4px;
}
QMenu::item {
    padding: 6px 24px 6px 12px;
    border-radius: 4px;
}
QMenu::item:selected {
    background-color: @primary@;
    color: @primaryFg@;
}
QMenu::item:disabled {
    color: @textMuted@;
}
QMenu::separator {
    height: 1px;
    background: @border@;
    margin: 4px 8px;
}
QDialog {
    background-color: @bg@;
}
)");

    css.replace(QStringLiteral("@text@"), t.text.name());
    css.replace(QStringLiteral("@bg@"), t.bg.name());
    css.replace(QStringLiteral("@surface@"), t.surface.name());
    css.replace(QStringLiteral("@surface2@"), t.surface2.name());
    css.replace(QStringLiteral("@chassis@"), t.chassis.name());
    css.replace(QStringLiteral("@border@"), t.border.name());
    css.replace(QStringLiteral("@keyHover@"), t.keyHover.name());
    css.replace(QStringLiteral("@textMuted@"), t.textMuted.name());
    css.replace(QStringLiteral("@primary@"), t.primary.name());
    css.replace(QStringLiteral("@primaryHover@"), t.primaryHover.name());
    css.replace(QStringLiteral("@primaryBorder@"), t.primaryBorder.name());
    css.replace(QStringLiteral("@primarySoft@"), t.primarySoft.name());
    css.replace(QStringLiteral("@primaryFg@"), t.primaryFg.name());
    css.replace(QStringLiteral("@heldBg@"), t.heldBg.name());
    css.replace(QStringLiteral("@heldBorder@"), t.heldBorder.name());
    css.replace(QStringLiteral("@heldFg@"), t.heldFg.name());
    css.replace(QStringLiteral("@dirtyBg@"), dirtyBg);
    css.replace(QStringLiteral("@dirtyBorder@"), dirtyBorder);
    css.replace(QStringLiteral("@dirty@"), t.dirty.name());
    return css;
}
