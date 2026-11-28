#pragma once

#include <QColor>
#include <QIcon>
#include <QPixmap>
#include <QPalette>
#include <QString>

class QApplication;

namespace tortor::ui::theme {

// Design tokens. Used by the global stylesheet and by custom delegates.
struct Palette {
    QColor window;
    QColor surface;
    QColor surfaceAlt;
    QColor border;
    QColor text;
    QColor muted;
    QColor accent;
    QColor accentHover;
    QColor success;
    QColor danger;
};

[[nodiscard]] Palette palette(bool dark) noexcept;

// Applies the palette and a single consolidated stylesheet app-wide.
void apply(QApplication& app, bool dark);

[[nodiscard]] QIcon appIcon();
[[nodiscard]] QPixmap emblem(int size);

} // namespace tortor::ui::theme
