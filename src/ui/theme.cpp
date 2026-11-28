#include "ui/theme.hpp"

#include <QApplication>
#include <QFile>
#include <QFont>
#include <QPalette>
#include <QStyleFactory>

namespace tortor::ui::theme {

Palette palette(bool dark) noexcept {
    if (dark) {
        return Palette{
            QColor(24, 26, 30),    // window
            QColor(32, 35, 40),    // surface
            QColor(39, 43, 49),    // surfaceAlt
            QColor(58, 63, 71),    // border
            QColor(226, 230, 236), // text
            QColor(148, 156, 168), // muted
            QColor(47, 99, 225),   // accent (matches emblem blue)
            QColor(66, 120, 245),  // accentHover
            QColor(63, 160, 104),  // success
            QColor(214, 82, 82)    // danger
        };
    }
    return Palette{
        QColor(246, 247, 249),
        QColor(255, 255, 255),
        QColor(238, 241, 245),
        QColor(209, 214, 221),
        QColor(34, 38, 44),
        QColor(104, 112, 124),
        QColor(37, 99, 235),
        QColor(29, 78, 216),
        QColor(35, 140, 85),
        QColor(200, 55, 55)
    };
}

QString stylesheet(const Palette& p, bool dark) {
    const QString w = p.window.name();
    const QString s = p.surface.name();
    const QString sa = p.surfaceAlt.name();
    const QString b = p.border.name();
    const QString t = p.text.name();
    const QString m = p.muted.name();
    const QString a = p.accent.name();
    const QString ah = p.accentHover.name();
    const QString sel = dark ? QColor(45, 74, 130).name() : QColor(214, 228, 250).name();
    const QString baseFont = QStringLiteral("Segoe UI, 'Noto Sans', sans-serif");

    return QStringLiteral(
        "* { font-family: %1; font-size: 12px; }\n"
        "QMainWindow, QDialog { background: %2; color: %3; }\n"
        "QWidget#central { background: %2; }\n"
        "QToolBar { background: %4; border: none; border-bottom: 1px solid %5; "
        "  padding: 5px 10px; spacing: 4px; }\n"
        "QToolBar QToolButton { color: %3; background: transparent; border: 1px solid transparent; "
        "  border-radius: 4px; padding: 5px 8px; }\n"
        "QToolBar QToolButton:hover { background: %6; border-color: %5; }\n"
        "QToolBar QToolButton:checked { background: %7; color: #ffffff; }\n"
        "QPushButton { background: %6; border: 1px solid %5; border-radius: 4px; "
        "  padding: 5px 12px; color: %3; }\n"
        "QPushButton:hover { background: %8; border-color: %9; }\n"
        "QPushButton:pressed { background: %6; }\n"
        "QPushButton:disabled { color: %10; background: %6; }\n"
        "QPushButton:default { background: %7; color: #ffffff; border-color: %7; }\n"
        "QLineEdit, QComboBox, QSpinBox, QDateEdit, QTextEdit { "
        "  background: %2; border: 1px solid %5; border-radius: 4px; padding: 4px 7px; "
        "  color: %3; selection-background-color: %7; }\n"
        "QLineEdit:focus, QComboBox:focus, QSpinBox:focus { border-color: %7; }\n"
        "QComboBox::drop-down { border: none; width: 18px; }\n"
        "QComboBox QAbstractItemView { background: %4; border: 1px solid %5; "
        "  selection-background-color: %7; color: %3; }\n"
        "QTableView { background: %4; alternate-background-color: %6; "
        "  gridline-color: %5; border: none; selection-background-color: %9; "
        "  selection-color: %3; }\n"
        "QHeaderView { background: %4; }\n"
        "QHeaderView::section { background: %6; color: %10; border: none; "
        "  border-right: 1px solid %5; border-bottom: 1px solid %5; "
        "  padding: 6px 8px; font-weight: 600; }\n"
        "QHeaderView::section:hover { background: %8; color: %3; }\n"
        "QHeaderView::section:checked { color: %7; }\n"
        "QTabWidget::pane { border: 1px solid %5; border-radius: 4px; "
        "  background: %4; margin-top: -1px; }\n"
        "QTabBar::tab { background: %6; color: %10; border: 1px solid %5; "
        "  padding: 6px 14px; border-radius: 4px 4px 0 0; }\n"
        "QTabBar::tab:selected { background: %4; color: %3; border-bottom-color: %4; }\n"
        "QTabBar::tab:hover:!selected { background: %8; color: %3; }\n"
        "QListWidget, QTreeWidget, QTreeView { background: %4; border: 1px solid %5; "
        "  border-radius: 4px; color: %3; selection-background-color: %9; }\n"
        "QListWidget::item, QTreeWidget::item { padding: 3px 6px; }\n"
        "QListWidget::item:hover, QTreeWidget::item:hover { background: %6; }\n"
        "QStatusBar { background: %6; border-top: 1px solid %5; color: %10; }\n"
        "QStatusBar QLabel { padding: 3px 6px; }\n"
        "QGroupBox { border: 1px solid %5; border-radius: 4px; margin-top: 12px; "
        "  color: %7; font-weight: 600; }\n"
        "QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; }\n"
        "QCheckBox, QRadioButton { color: %3; spacing: 8px; }\n"
        "QCheckBox::indicator, QRadioButton::indicator { width: 14px; height: 14px; "
        "  border: 1px solid %5; border-radius: 3px; background: %2; }\n"
        "QCheckBox::indicator:checked, QRadioButton::indicator:checked { "
        "  background: %7; border-color: %7; }\n"
        "QRadioButton::indicator { border-radius: 7px; }\n"
        "QMenu { background: %4; border: 1px solid %5; color: %3; }\n"
        "QMenu::item { padding: 6px 22px; }\n"
        "QMenu::item:selected { background: %7; color: #ffffff; }\n"
        "QMenu::separator { height: 1px; background: %5; margin: 4px 8px; }\n"
        "QToolTip { background: %4; color: %3; border: 1px solid %5; padding: 4px 6px; }\n"
        "QSplitter::handle { background: %5; }\n"
        "QScrollBar:vertical { background: transparent; width: 10px; margin: 0; }\n"
        "QScrollBar::handle:vertical { background: %5; border-radius: 5px; min-height: 30px; }\n"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }\n"
        "QScrollBar:horizontal { background: transparent; height: 10px; }\n"
        "QScrollBar::handle:horizontal { background: %5; border-radius: 5px; min-width: 30px; }\n"
        "QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }\n"
        "QMessageBox { background: %2; }\n"
        "QLabel { color: %3; }\n"
        "QWidget#sidebarPane { background: %4; border-right: 1px solid %5; }\n"
        "QLabel#brandTitle { color: %3; font-size: 15px; font-weight: 700; "
        "  padding: 8px 10px 0 10px; }\n"
        "QLabel#brandSub { color: %10; font-size: 10px; padding: 0 10px 10px 10px; }\n"
        "QLabel#sectionLabel { color: %10; font-size: 10px; font-weight: 700; "
        "  padding: 8px 10px 2px 10px; text-transform: uppercase; }\n")
        .arg(baseFont, w, t, s, b, sa, a, ah, sel, m);
}

void apply(QApplication& app, bool dark) {
    const Palette p = palette(dark);
    QPalette qpal;
    qpal.setColor(QPalette::Window, p.window);
    qpal.setColor(QPalette::WindowText, p.text);
    qpal.setColor(QPalette::Base, p.surface);
    qpal.setColor(QPalette::AlternateBase, p.surfaceAlt);
    qpal.setColor(QPalette::Text, p.text);
    qpal.setColor(QPalette::Button, p.surfaceAlt);
    qpal.setColor(QPalette::ButtonText, p.text);
    qpal.setColor(QPalette::Highlight, p.accent);
    qpal.setColor(QPalette::HighlightedText, QColor(255, 255, 255));
    qpal.setColor(QPalette::ToolTipBase, p.surface);
    qpal.setColor(QPalette::ToolTipText, p.text);
    qpal.setColor(QPalette::Disabled, QPalette::Text, p.muted);
    app.setPalette(qpal);
    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    app.setStyleSheet(stylesheet(p, dark));

    QFont font(QStringLiteral("Segoe UI"));
    font.setPointSize(9);
    app.setFont(font);
}

QPixmap emblem(int size) {
    QPixmap source(QStringLiteral(":/tortor-emblem.png"));
    if (source.isNull()) return {};
    return source.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

QIcon appIcon() {
    return QIcon(emblem(64));
}

} // namespace tortor::ui::theme
