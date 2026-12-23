#include "launcher/theme.h"
#include <QApplication>
#include <QFile>
#include <QPainter>
#include <QPalette>
#include <QStyleFactory>
#include <QStyleHints>
#include <QSvgRenderer>

namespace pc2::launcher {
namespace {
Theme current;

constexpr const char* kSheet = R"(
* { font-size: 15px; }
QWidget#page, QScrollArea, QWidget#wizard { background: @window; }
QLabel { background: transparent; }
QLabel#title { font-size: 28px; font-weight: 800; }
QLabel#section { font-size: 17px; font-weight: 700; }
QLabel#muted, QLabel#status { color: @muted; }
QLabel#rowtitle { font-weight: 600; }
QLabel#facts { color: @text; }
QLabel#big, QLabel#result_title { font-size: 24px; font-weight: 800; }
QFrame#card { background: @surface; border: 1px solid @border; border-radius: 10px; }
QFrame#line { background: @border; border: none; max-height: 1px; min-height: 1px; }

QPushButton { background: @raised; color: @text; border: 1px solid @control; border-radius: 7px; padding: 8px 16px; font-weight: 600; min-height: 20px; }
QPushButton:hover { border-color: @accent_text; }
QPushButton:pressed { background: @border; }
QPushButton:focus { border: 2px solid @focus; padding: 7px 15px; }
QPushButton:disabled { color: @muted; border-color: @border; background: transparent; }
QPushButton[primary="true"] { background: @accent; color: @on_accent; border-color: @accent; }
QPushButton[primary="true"]:hover { background: @accent_hover; border-color: @accent_hover; }
QPushButton[primary="true"]:focus { border: 2px solid @text; }
QPushButton[primary="true"]:disabled { background: @border; color: @muted; border-color: @border; }
QPushButton#play { font-size: 21px; font-weight: 800; padding: 12px 34px; min-height: 30px; border-radius: 9px; border: 2px solid transparent; }
QPushButton#play:focus { border: 2px solid #ffffff; }
QPushButton[segment="true"] { border-radius: 0px; padding: 7px 18px; border: 1px solid @control; }
QPushButton[segment="first"] { border-radius: 0px; border-top-left-radius: 7px; border-bottom-left-radius: 7px; padding: 7px 18px; border-right: none; }
QPushButton[segment="last"] { border-radius: 0px; border-top-right-radius: 7px; border-bottom-right-radius: 7px; padding: 7px 18px; }
QPushButton[segment="first"]:checked, QPushButton[segment="last"]:checked, QPushButton[segment="true"]:checked { background: @accent; color: @on_accent; border-color: @accent; }
QPushButton[segment="first"]:checked:disabled, QPushButton[segment="last"]:checked:disabled, QPushButton[segment="true"]:checked:disabled { background: @border; color: @muted; border-color: @border; }
QPushButton[segment="first"]:focus, QPushButton[segment="last"]:focus, QPushButton[segment="true"]:focus { border: 2px solid @focus; padding: 6px 17px; }

QWidget#sidebar { background: @sidebar; }
QWidget#sidebar QLabel { color: @sidebar_text; }
QWidget#sidebar QToolButton { background: transparent; color: @sidebar_text; border: 2px solid transparent; border-radius: 8px; padding: 8px 10px; text-align: left; font-weight: 600; }
QWidget#sidebar[low="true"] QToolButton { padding: 4px 10px; }
QWidget#sidebar QToolButton:hover { background: @sidebar_active; }
QWidget#sidebar QToolButton:checked { background: @accent; color: @on_accent; }
QWidget#sidebar QToolButton:focus { border-color: #f6d98b; }
QWidget#sidebar QToolButton:disabled { color: #8fa197; }

QToolButton::menu-indicator { image: none; width: 0; height: 0; }
QToolButton#preferences { padding: 8px 10px; border: 2px solid transparent; border-radius: 8px; font-weight: 600; }
QToolButton#preferences:hover { background: @border; }
QToolButton#preferences:focus { border-color: @focus; }

QLineEdit { background: @raised; border: 1px solid @control; border-radius: 7px; padding: 8px 10px; selection-background-color: @accent; }
QLineEdit:focus { border: 2px solid @focus; padding: 7px 9px; }
QTableWidget, QListWidget, QPlainTextEdit { background: @surface; alternate-background-color: @window; border: 1px solid @border; border-radius: 8px; }
QTableWidget:focus, QListWidget:focus, QPlainTextEdit:focus { border: 2px solid @focus; }
QTableWidget::item, QListWidget::item { padding: 7px 8px; }
QTableWidget::item:selected, QListWidget::item:selected { background: @accent; color: @on_accent; }
QHeaderView::section { background: @window; color: @muted; border: none; border-bottom: 1px solid @border; padding: 7px 8px; font-weight: 600; }
QPlainTextEdit { font-family: monospace; font-size: 13px; }

QProgressBar { background: @border; border: none; border-radius: 7px; min-height: 14px; max-height: 14px; }
QProgressBar::chunk { background: @accent; border-radius: 7px; }
QSlider { min-height: 28px; }
QSlider::groove:horizontal { height: 6px; border-radius: 3px; background: @border; }
QSlider::sub-page:horizontal { background: @accent; border-radius: 3px; }
QSlider::handle:horizontal { width: 20px; height: 20px; margin: -8px 0; border-radius: 10px; background: @raised; border: 2px solid @accent; }
QSlider::handle:horizontal:focus { border: 4px solid @focus; width: 16px; height: 16px; }
QComboBox QAbstractItemView, QMenu { background: @raised; color: @text; border: 1px solid @control; padding: 4px; outline: none; selection-background-color: @accent; selection-color: @on_accent; }
QMenu::item { padding: 8px 22px; border-radius: 5px; }
QMenu::item:selected { background: @accent; color: @on_accent; }
QMenu::indicator { width: 12px; height: 12px; }
QMenu::item:checked { font-weight: 800; }
QToolTip { background: @raised; color: @text; border: 1px solid @control; padding: 5px; }
QScrollBar:vertical { background: transparent; width: 12px; margin: 2px; }
QScrollBar::handle:vertical { background: @control; border-radius: 4px; min-height: 36px; }
QScrollBar:horizontal { background: transparent; height: 12px; margin: 2px; }
QScrollBar::handle:horizontal { background: @control; border-radius: 4px; min-width: 36px; }
QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { background: none; border: none; width: 0; height: 0; }
)";

Theme light_theme() {
    return {false, "#fbf4e6", "#fffdf8", "#ffffff", "#e6d8c0", "#94806b", "#2b1d16", "#665244", "#b92b22", "#9c211a", "#ffffff", "#a8261e",
            "#2f6b34", "#8a5a00", "#a8261e", "#1f3a2b", "#f7ecd6", "#2f5240", "#1b63b8"};
}
Theme dark_theme() {
    return {true, "#1b1411", "#271d18", "#32261f", "#44352b", "#8d7665", "#f8eddf", "#c7b3a0", "#c93c2f", "#dc4d3f", "#ffffff", "#ff917d",
            "#86c98a", "#f0bd5a", "#ff917d", "#14241b", "#f7ecd6", "#24402f", "#f6c95e"};
}
} // namespace

const Theme& theme() { return current; }

void apply_theme(const std::string& choice) {
    const bool dark = choice == "dark" || (choice != "light" && QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark);
    current = dark ? dark_theme() : light_theme();
    QApplication::setStyle(QStyleFactory::create("Fusion"));

    QPalette p(current.raised, current.window);
    p.setColor(QPalette::Window, current.window);
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::ToolTipText}) {
        p.setColor(role, current.text);
        p.setColor(QPalette::Disabled, role, current.muted);
    }
    p.setColor(QPalette::PlaceholderText, current.muted);
    p.setColor(QPalette::Base, current.surface);
    p.setColor(QPalette::AlternateBase, current.window);
    p.setColor(QPalette::ToolTipBase, current.raised);
    p.setColor(QPalette::Button, current.raised);
    p.setColor(QPalette::Highlight, current.accent);
    p.setColor(QPalette::HighlightedText, current.on_accent);
    p.setColor(QPalette::Link, current.accent_text);
    QApplication::setPalette(p);

    QString sheet = QString::fromLatin1(kSheet);
    // Longer names first: @accent is a prefix of the others.
    for (const auto& [name, color] : {std::pair{"@accent_hover", current.accent_hover}, {"@accent_text", current.accent_text}, {"@on_accent", current.on_accent}, {"@accent", current.accent},
                                      {"@sidebar_active", current.sidebar_active}, {"@sidebar_text", current.sidebar_text}, {"@sidebar", current.sidebar},
                                      {"@window", current.window}, {"@surface", current.surface}, {"@raised", current.raised}, {"@border", current.border},
                                      {"@control", current.control}, {"@text", current.text}, {"@muted", current.muted}, {"@focus", current.focus}})
        sheet.replace(QLatin1String(name), color.name());
    qApp->setStyleSheet(sheet);
}

QIcon icon(const QString& name, const QColor& color) {
    QFile file(":/art/" + name + ".svg");
    if (!file.open(QIODevice::ReadOnly)) return {};
    QSvgRenderer svg(file.readAll().replace("currentColor", color.name().toLatin1()));
    QIcon out;
    for (const int size : {24, 36, 48, 72, 96}) {
        QPixmap pixmap(size, size);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        svg.render(&painter);
        painter.end();
        out.addPixmap(pixmap);
    }
    return out;
}

QPixmap svg_pixmap(const QString& resource, QSize size, qreal dpr) {
    QSvgRenderer svg(resource);
    QPixmap pixmap(size * dpr);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    svg.render(&painter);
    painter.end();
    pixmap.setDevicePixelRatio(dpr);
    return pixmap;
}
} // namespace pc2::launcher
