#pragma once
#include <QColor>
#include <QIcon>
#include <QString>

namespace pc2::launcher {
struct Theme {
    bool dark = false;
    QColor window, surface, raised, border, control; // control: outline of inputs, 3:1 against surface
    QColor text, muted;
    QColor accent, accent_hover, on_accent, accent_text; // accent_text: the accent as readable text on surface
    QColor good, warn, bad;
    QColor sidebar, sidebar_text, sidebar_active, focus;
};
const Theme& theme();
// choice: "light", "dark" or anything else for the desktop's setting. Sets palette, style and style sheet.
void apply_theme(const std::string& choice);
QIcon icon(const QString& name, const QColor&); // :/art/<name>.svg, crisp up to 4x scaling
QPixmap svg_pixmap(const QString& resource, QSize size, qreal dpr);
} // namespace pc2::launcher
