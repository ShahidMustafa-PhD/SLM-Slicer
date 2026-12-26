#include "ThemeManager.hpp"

#include <QApplication>
#include <QPalette>
#include <QSettings>

namespace MarcSLM {
namespace Presentation {

ThemeManager::ThemeManager(QObject* parent)
    : QObject(parent)
{
}

ThemeManager& ThemeManager::instance() {
    static ThemeManager s_instance;
    return s_instance;
}

QString ThemeManager::currentThemeDisplayName() const {
    return (m_theme == AppTheme::MidnightDark)
               ? tr("Midnight Dark")
               : tr("Brushed Silver");
}

void ThemeManager::applySavedTheme() {
    QSettings settings(QStringLiteral("ShahidMustafa"), QStringLiteral("MarcSLM"));
    const int saved = settings.value(QStringLiteral("appearance/theme"),
                                     static_cast<int>(AppTheme::MidnightDark)).toInt();
    const AppTheme target = (saved == static_cast<int>(AppTheme::BrushedSilverLight))
                                ? AppTheme::BrushedSilverLight
                                : AppTheme::MidnightDark;
    setTheme(target, false);
}

void ThemeManager::toggleTheme() {
    setTheme(m_theme == AppTheme::MidnightDark ? AppTheme::BrushedSilverLight
                                               : AppTheme::MidnightDark,
             true);
}

void ThemeManager::setTheme(AppTheme theme, bool persist) {
    m_theme = theme;
    if (persist) {
        QSettings settings(QStringLiteral("ShahidMustafa"), QStringLiteral("MarcSLM"));
        settings.setValue(QStringLiteral("appearance/theme"), static_cast<int>(theme));
    }

    if (qApp) {
        QPalette pal = qApp->palette();
        if (theme == AppTheme::MidnightDark) {
            pal.setColor(QPalette::Window, QColor(0x0F, 0x17, 0x2A));
            pal.setColor(QPalette::WindowText, QColor(0xF1, 0xF5, 0xF9));
            pal.setColor(QPalette::Base, QColor(0x0B, 0x11, 0x20));
            pal.setColor(QPalette::AlternateBase, QColor(0x13, 0x1C, 0x2E));
            pal.setColor(QPalette::Text, QColor(0xF1, 0xF5, 0xF9));
            pal.setColor(QPalette::Button, QColor(0x1E, 0x29, 0x3B));
            pal.setColor(QPalette::ButtonText, QColor(0xF1, 0xF5, 0xF9));
            pal.setColor(QPalette::Highlight, QColor(0x25, 0x63, 0xEB));
            pal.setColor(QPalette::HighlightedText, QColor(0xFF, 0xFF, 0xFF));
        } else {
            pal.setColor(QPalette::Window, QColor(0xEC, 0xF1, 0xF7));
            pal.setColor(QPalette::WindowText, QColor(0x0F, 0x17, 0x2A));
            pal.setColor(QPalette::Base, QColor(0xFF, 0xFF, 0xFF));
            pal.setColor(QPalette::AlternateBase, QColor(0xF1, 0xF5, 0xF9));
            pal.setColor(QPalette::Text, QColor(0x0F, 0x17, 0x2A));
            pal.setColor(QPalette::Button, QColor(0xE2, 0xE8, 0xF0));
            pal.setColor(QPalette::ButtonText, QColor(0x0F, 0x17, 0x2A));
            pal.setColor(QPalette::Highlight, QColor(0x25, 0x63, 0xEB));
            pal.setColor(QPalette::HighlightedText, QColor(0xFF, 0xFF, 0xFF));
        }
        qApp->setPalette(pal);
        qApp->setStyleSheet(buildStylesheet(theme));
    }

    emit themeChanged(m_theme);
}

QString ThemeManager::buildStylesheet(AppTheme theme) {
    if (theme == AppTheme::MidnightDark) {
        return QStringLiteral(R"(
            /* ==================== MIDNIGHT PRECISION DARK (GLOSSY CAD) ==================== */
            QMainWindow, QDialog {
                background-color: #0B1120;
                color: #E2E8F0;
                font-family: "Segoe UI", sans-serif;
                font-size: 12px;
            }
            QWidget {
                color: #E2E8F0;
                font-family: "Segoe UI", sans-serif;
                font-size: 12px;
            }
            QLabel {
                background: transparent;
                color: #E2E8F0;
            }
            QLabel#mutedLabel {
                color: #94A3B8;
                font-size: 11px;
            }

            /* ---- Top Ribbon Bar & Quick Access Strip ---- */
            QWidget#industrialRibbon {
                background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                    stop:0 #1E293B, stop:0.48 #162032, stop:0.52 #121A2A, stop:1 #0E1523);
                border-bottom: 1px solid #2A3A54;
            }
            QFrame#qatStrip {
                background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                    stop:0 #26354D, stop:0.5 #1B263B, stop:1 #131C2E);
                border-bottom: 1px solid #293850;
            }
            QLabel#brandBadge {
                background: qlineargradient(x1:0, y1:0, x2:1, y2:1,
                    stop:0 #0284C7, stop:1 #1D4ED8);
                color: #FFFFFF;
                font-weight: 800;
                font-size: 12px;
                letter-spacing: 0.8px;
                border: 1px solid #38BDF8;
                border-radius: 5px;
                padding: 3px 10px;
            }
            QTabBar#ribbonTabBar {
                background: transparent;
            }
            QTabBar#ribbonTabBar::tab {
                background: transparent;
                color: #94A3B8;
                font-weight: 600;
                font-size: 12px;
                padding: 6px 15px;
                margin-right: 2px;
                border-top-left-radius: 5px;
                border-top-right-radius: 5px;
                border: 1px solid transparent;
                border-bottom: 2px solid transparent;
            }
            QTabBar#ribbonTabBar::tab:hover {
                color: #F8FAFC;
                background: rgba(56, 189, 248, 0.10);
            }
            QTabBar#ribbonTabBar::tab:selected {
                color: #FFFFFF;
                background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                    stop:0 #2B3D59, stop:1 #1A2639);
                border: 1px solid #3B5275;
                border-bottom: 2px solid #38BDF8;
            }

            /* ---- Glossy Ribbon Group Cards ---- */
            QFrame#ribbonGroupCard {
                background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                    stop:0 #233148, stop:0.46 #1B2639, stop:0.54 #162031, stop:1 #131B2B);
                border: 1px solid #2D3E5A;
                border-top: 1px solid #41587D;
                border-radius: 7px;
            }
            QLabel#ribbonGroupTitle {
                color: #7DD3FC;
                font-size: 10px;
                font-weight: 700;
                letter-spacing: 0.5px;
                padding-top: 1px;
            }

            /* ---- Ribbon Large, Compact & QAT Buttons ---- */
            QToolButton#ribbonLargeBtn, QToolButton#ribbonCompactBtn, QToolButton#qatBtn {
                background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                    stop:0 rgba(255,255,255,0.06), stop:1 rgba(255,255,255,0.01));
                color: #F1F5F9;
                border: 1px solid rgba(148, 163, 184, 0.16);
                border-radius: 6px;
                font-weight: 600;
                padding: 4px 7px;
            }
            QToolButton#ribbonLargeBtn {
                font-size: 11px;
                padding: 5px 9px;
            }
            QToolButton#ribbonCompactBtn, QToolButton#qatBtn {
                font-size: 11px;
                padding: 3px 8px;
            }
            QToolButton#ribbonLargeBtn:hover, QToolButton#ribbonCompactBtn:hover, QToolButton#qatBtn:hover {
                background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                    stop:0 #354B6E, stop:0.5 #283A57, stop:1 #1F2E46);
                border: 1px solid #38BDF8;
                color: #FFFFFF;
            }
            QToolButton#ribbonLargeBtn:pressed, QToolButton#ribbonCompactBtn:pressed, QToolButton#qatBtn:pressed,
            QToolButton#ribbonLargeBtn:checked, QToolButton#ribbonCompactBtn:checked, QToolButton#qatBtn:checked {
                background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                    stop:0 #1E3A5F, stop:1 #172B47);
                border: 1px solid #38BDF8;
                border-bottom: 2px solid #38BDF8;
                color: #7DD3FC;
            }
            QToolButton#ribbonLargeBtn:disabled, QToolButton#ribbonCompactBtn:disabled, QToolButton#qatBtn:disabled {
                background: rgba(15, 23, 42, 0.35);
                border: 1px solid rgba(100, 116, 139, 0.12);
                color: #475569;
            }

            /* ---- Standout Glossy Hero SLICE CTA Button ---- */
            QToolButton#ribbonHeroSliceBtn, QToolButton#qatHeroSliceBtn {
                background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                    stop:0 #FB923C, stop:0.46 #F97316, stop:0.54 #EA580C, stop:1 #C2410C);
                color: #FFFFFF;
                font-weight: 800;
                border: 1px solid #FDBA74;
                border-bottom: 2px solid #9A3412;
                border-radius: 7px;
                padding: 6px 14px;
            }
            QToolButton#qatHeroSliceBtn {
                padding: 3px 11px;
                font-size: 11px;
            }
            QToolButton#ribbonHeroSliceBtn:hover, QToolButton#qatHeroSliceBtn:hover {
                background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                    stop:0 #FDBA74, stop:0.48 #FB923C, stop:0.52 #F97316, stop:1 #EA580C);
                border: 1px solid #FFEDD5;
            }
            QToolButton#ribbonHeroSliceBtn:pressed, QToolButton#qatHeroSliceBtn:pressed {
                background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                    stop:0 #C2410C, stop:1 #9A3412);
            }
            QToolButton#ribbonHeroSliceBtn:disabled, QToolButton#qatHeroSliceBtn:disabled {
                background: #334155;
                border: 1px solid #475569;
                color: #64748B;
            }

            /* ---- Dockable Workspace Panels & Splitters ---- */
            QDockWidget {
                background-color: #111827;
                color: #E2E8F0;
                titlebar-close-icon: url(none);
                font-weight: 700;
            }
            QDockWidget::title {
                background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                    stop:0 #223047, stop:1 #162032);
                color: #93C5FD;
                padding: 6px 10px;
                border-top: 1px solid #334766;
                border-bottom: 1px solid #243247;
                font-weight: 700;
                letter-spacing: 0.5px;
            }
            QFrame#dockBodyCard, QWidget#dialogHeaderCard {
                background-color: #131C2E;
                border: 1px solid #243247;
                border-radius: 6px;
            }
            QMainWindow::separator {
                background-color: #1E293B;
                width: 4px;
                height: 4px;
            }
            QMainWindow::separator:hover {
                background-color: #38BDF8;
            }

            /* ---- Standard PushButtons ---- */
            QPushButton {
                background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                    stop:0 #2B3B54, stop:1 #1E293B);
                color: #F1F5F9;
                border: 1px solid #3B4F6E;
                border-radius: 5px;
                padding: 5px 12px;
                font-weight: 600;
            }
            QPushButton:hover {
                background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                    stop:0 #384E70, stop:1 #26364F);
                border-color: #38BDF8;
            }
            QPushButton:pressed {
                background: #172234;
            }
            QPushButton:disabled {
                background: #151D2C;
                color: #475569;
                border-color: #1E293B;
            }
            QPushButton#primaryApplyBtn {
                background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                    stop:0 #10B981, stop:1 #059669);
                color: #FFFFFF;
                border: 1px solid #34D399;
                font-weight: 700;
                padding: 7px 20px;
            }
            QPushButton#primaryApplyBtn:hover {
                background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                    stop:0 #34D399, stop:1 #10B981);
            }

            /* ---- Inputs, SpinBoxes, High-Contrast ComboBoxes, Trees & Tables ---- */
            QDoubleSpinBox, QSpinBox, QComboBox, QLineEdit {
                background-color: #0D1424;
                color: #F1F5F9;
                border: 1px solid #334563;
                border-radius: 4px;
                padding: 4px 8px;
                min-height: 20px;
            }
            QDoubleSpinBox:hover, QSpinBox:hover, QComboBox:hover, QLineEdit:hover,
            QDoubleSpinBox:focus, QSpinBox:focus, QComboBox:focus, QLineEdit:focus {
                border: 1px solid #38BDF8;
            }
            QDoubleSpinBox:disabled, QSpinBox:disabled, QComboBox:disabled, QLineEdit:disabled {
                background-color: #131B2B;
                color: #64748B;
                border-color: #1E293B;
            }
            QComboBox QAbstractItemView {
                background-color: #131C2E;
                color: #F1F5F9;
                border: 1px solid #38BDF8;
                selection-background-color: #2563EB;
                selection-color: #FFFFFF;
                outline: 0;
            }
            QTreeWidget, QTableWidget {
                background-color: #0D1424;
                alternate-background-color: #111A2D;
                color: #E2E8F0;
                gridline-color: #1E293B;
                border: 1px solid #26354D;
                border-radius: 5px;
            }
            QTreeWidget::item:selected, QTableWidget::item:selected {
                background-color: #1D4ED8;
                color: #FFFFFF;
            }
            QHeaderView::section {
                background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                    stop:0 #223047, stop:1 #172234);
                color: #93C5FD;
                font-weight: 700;
                padding: 5px 8px;
                border: none;
                border-right: 1px solid #26354D;
                border-bottom: 1px solid #26354D;
            }

            /* ---- Tabs & GroupBoxes in Dialogs ---- */
            QTabWidget::pane {
                border: 1px solid #283750;
                background-color: #111827;
                border-radius: 5px;
            }
            QTabBar::tab {
                background: #172133;
                color: #94A3B8;
                padding: 7px 14px;
                border: 1px solid #26354D;
                border-bottom: none;
                border-top-left-radius: 5px;
                border-top-right-radius: 5px;
                margin-right: 2px;
                font-weight: 600;
            }
            QTabBar::tab:selected {
                background: #1E2D45;
                color: #7DD3FC;
                border-color: #38BDF8;
            }
            QGroupBox {
                background-color: #131C2E;
                border: 1px solid #26354D;
                border-radius: 6px;
                margin-top: 10px;
                padding-top: 10px;
                font-weight: 700;
                color: #93C5FD;
            }
            QGroupBox::title {
                subcontrol-origin: margin;
                left: 12px;
                padding: 0 6px;
            }

            /* ---- Console, Sliders, Scrollbars, Menus & Glossy Status Bar ---- */
            QTextEdit#consoleLogEdit {
                background-color: #090E1A;
                color: #CBD5E1;
                border: 1px solid #1E293B;
                border-radius: 4px;
                font-family: Consolas, "Courier New", monospace;
                font-size: 11px;
                padding: 6px;
            }
            QSlider::groove:horizontal {
                height: 6px;
                background: #1E293B;
                border-radius: 3px;
            }
            QSlider::sub-page:horizontal {
                background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #0284C7, stop:1 #38BDF8);
                border-radius: 3px;
            }
            QSlider::handle:horizontal {
                background: #F8FAFC;
                border: 1px solid #0284C7;
                width: 14px;
                margin: -4px 0;
                border-radius: 7px;
            }
            QScrollBar:vertical {
                width: 10px;
                background: #0F172A;
            }
            QScrollBar::handle:vertical {
                background: #334155;
                border-radius: 5px;
                min-height: 24px;
            }
            QScrollBar::handle:vertical:hover {
                background: #475569;
            }
            QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
                height: 0px;
            }
            QStatusBar {
                background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                    stop:0 #182336, stop:1 #0F172A);
                border-top: 1px solid #293850;
                color: #CBD5E1;
            }
            QLabel#statusPill {
                background-color: #1A263B;
                border: 1px solid #2E4161;
                border-radius: 4px;
                padding: 2px 8px;
                color: #E2E8F0;
                font-size: 11px;
                font-weight: 600;
            }
            QLabel#statusCoordPill {
                background-color: #0D1424;
                border: 1px solid #283854;
                border-radius: 4px;
                padding: 2px 9px;
                color: #7DD3FC;
                font-family: Consolas, monospace;
                font-size: 11px;
            }
            QProgressBar {
                background-color: #0D1424;
                border: 1px solid #334766;
                border-radius: 5px;
                text-align: center;
                color: #FFFFFF;
                font-weight: 700;
                font-size: 11px;
            }
            QProgressBar::chunk {
                background: qlineargradient(x1:0, y1:0, x2:1, y2:0,
                    stop:0 #F97316, stop:0.5 #FB923C, stop:1 #38BDF8);
                border-radius: 4px;
            }
            QMenu {
                background-color: #131C2E;
                color: #F1F5F9;
                border: 1px solid #334766;
                padding: 4px 0px;
            }
            QMenu::item {
                padding: 6px 22px;
            }
            QMenu::item:selected {
                background-color: #2563EB;
                color: #FFFFFF;
            }
            QMenu::item:disabled {
                color: #64748B;
            }
            QMenu::separator {
                height: 1px;
                background: #26354D;
                margin: 4px 8px;
            }
            QToolTip {
                background-color: #0F172A;
                color: #F8FAFC;
                border: 1px solid #38BDF8;
                padding: 4px 7px;
            }
        )");
    }

    // ==================== BRUSHED SILVER LIGHT (GLOSSY PLATINUM CAD) ====================
    return QStringLiteral(R"(
        QMainWindow, QDialog {
            background-color: #ECF1F7;
            color: #0F172A;
            font-family: "Segoe UI", sans-serif;
            font-size: 12px;
        }
        QWidget {
            color: #0F172A;
            font-family: "Segoe UI", sans-serif;
            font-size: 12px;
        }
        QLabel {
            background: transparent;
            color: #0F172A;
        }
        QLabel#mutedLabel {
            color: #64748B;
            font-size: 11px;
        }

        QWidget#industrialRibbon {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                stop:0 #FFFFFF, stop:0.48 #F3F6FA, stop:0.52 #E9EEF5, stop:1 #DFE6F0);
            border-bottom: 1px solid #B8C4D4;
        }
        QFrame#qatStrip {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                stop:0 #F8FAFC, stop:1 #E6ECF4);
            border-bottom: 1px solid #CBD5E1;
        }
        QLabel#brandBadge {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:1,
                stop:0 #0284C7, stop:1 #1D4ED8);
            color: #FFFFFF;
            font-weight: 800;
            font-size: 12px;
            letter-spacing: 0.8px;
            border: 1px solid #0369A1;
            border-radius: 5px;
            padding: 3px 10px;
        }
        QTabBar#ribbonTabBar {
            background: transparent;
        }
        QTabBar#ribbonTabBar::tab {
            background: transparent;
            color: #475569;
            font-weight: 600;
            font-size: 12px;
            padding: 6px 15px;
            margin-right: 2px;
            border-top-left-radius: 5px;
            border-top-right-radius: 5px;
            border: 1px solid transparent;
            border-bottom: 2px solid transparent;
        }
        QTabBar#ribbonTabBar::tab:hover {
            color: #0F172A;
            background: rgba(37, 99, 235, 0.08);
        }
        QTabBar#ribbonTabBar::tab:selected {
            color: #1D4ED8;
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                stop:0 #FFFFFF, stop:1 #EFF6FF);
            border: 1px solid #BFDBFE;
            border-bottom: 2px solid #2563EB;
        }

        QFrame#ribbonGroupCard {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                stop:0 #FFFFFF, stop:0.5 #F8FAFC, stop:1 #EEF2F7);
            border: 1px solid #CBD5E1;
            border-top: 1px solid #FFFFFF;
            border-radius: 7px;
        }
        QLabel#ribbonGroupTitle {
            color: #334155;
            font-size: 10px;
            font-weight: 700;
            letter-spacing: 0.5px;
        }

        QToolButton#ribbonLargeBtn, QToolButton#ribbonCompactBtn, QToolButton#qatBtn {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                stop:0 #FFFFFF, stop:1 #F1F5F9);
            color: #0F172A;
            border: 1px solid #CBD5E1;
            border-radius: 6px;
            font-weight: 600;
            padding: 4px 7px;
        }
        QToolButton#ribbonLargeBtn {
            font-size: 11px;
            padding: 5px 9px;
        }
        QToolButton#ribbonCompactBtn, QToolButton#qatBtn {
            font-size: 11px;
            padding: 3px 8px;
        }
        QToolButton#ribbonLargeBtn:hover, QToolButton#ribbonCompactBtn:hover, QToolButton#qatBtn:hover {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                stop:0 #FFFFFF, stop:1 #DBEAFE);
            border: 1px solid #3B82F6;
            color: #1E3A8A;
        }
        QToolButton#ribbonLargeBtn:pressed, QToolButton#ribbonCompactBtn:pressed, QToolButton#qatBtn:pressed,
        QToolButton#ribbonLargeBtn:checked, QToolButton#ribbonCompactBtn:checked, QToolButton#qatBtn:checked {
            background: #DBEAFE;
            border: 1px solid #2563EB;
            border-bottom: 2px solid #1D4ED8;
            color: #1E40AF;
        }
        QToolButton#ribbonLargeBtn:disabled, QToolButton#ribbonCompactBtn:disabled, QToolButton#qatBtn:disabled {
            background: #F1F5F9;
            border: 1px solid #E2E8F0;
            color: #94A3B8;
        }

        QToolButton#ribbonHeroSliceBtn, QToolButton#qatHeroSliceBtn {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                stop:0 #FB923C, stop:0.46 #F97316, stop:0.54 #EA580C, stop:1 #C2410C);
            color: #FFFFFF;
            font-weight: 800;
            border: 1px solid #EA580C;
            border-bottom: 2px solid #9A3412;
            border-radius: 7px;
            padding: 6px 14px;
        }
        QToolButton#qatHeroSliceBtn {
            padding: 3px 11px;
            font-size: 11px;
        }
        QToolButton#ribbonHeroSliceBtn:hover, QToolButton#qatHeroSliceBtn:hover {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                stop:0 #FDBA74, stop:0.5 #F97316, stop:1 #EA580C);
        }
        QToolButton#ribbonHeroSliceBtn:disabled, QToolButton#qatHeroSliceBtn:disabled {
            background: #CBD5E1;
            border: 1px solid #94A3B8;
            color: #64748B;
        }

        QDockWidget {
            background-color: #F8FAFC;
            color: #0F172A;
            font-weight: 700;
        }
        QDockWidget::title {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                stop:0 #FFFFFF, stop:1 #E2E8F0);
            color: #1E3A8A;
            padding: 6px 10px;
            border-top: 1px solid #FFFFFF;
            border-bottom: 1px solid #CBD5E1;
            font-weight: 700;
        }
        QFrame#dockBodyCard, QWidget#dialogHeaderCard {
            background-color: #FFFFFF;
            border: 1px solid #CBD5E1;
            border-radius: 6px;
        }
        QMainWindow::separator {
            background-color: #CBD5E1;
            width: 4px;
            height: 4px;
        }
        QMainWindow::separator:hover {
            background-color: #2563EB;
        }

        QPushButton {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                stop:0 #FFFFFF, stop:1 #E2E8F0);
            color: #0F172A;
            border: 1px solid #94A3B8;
            border-radius: 5px;
            padding: 5px 12px;
            font-weight: 600;
        }
        QPushButton:hover {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                stop:0 #FFFFFF, stop:1 #DBEAFE);
            border-color: #2563EB;
        }
        QPushButton:disabled {
            background: #F1F5F9;
            color: #94A3B8;
            border-color: #CBD5E1;
        }
        QPushButton#primaryApplyBtn {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                stop:0 #10B981, stop:1 #059669);
            color: #FFFFFF;
            border: 1px solid #047857;
            font-weight: 700;
            padding: 7px 20px;
        }

        QDoubleSpinBox, QSpinBox, QComboBox, QLineEdit {
            background-color: #FFFFFF;
            color: #0F172A;
            border: 1px solid #94A3B8;
            border-radius: 4px;
            padding: 4px 8px;
            min-height: 20px;
        }
        QDoubleSpinBox:hover, QSpinBox:hover, QComboBox:hover, QLineEdit:hover,
        QDoubleSpinBox:focus, QSpinBox:focus, QComboBox:focus, QLineEdit:focus {
            border: 1px solid #2563EB;
        }
        QDoubleSpinBox:disabled, QSpinBox:disabled, QComboBox:disabled, QLineEdit:disabled {
            background-color: #F1F5F9;
            color: #94A3B8;
        }
        QComboBox QAbstractItemView {
            background-color: #FFFFFF;
            color: #0F172A;
            border: 1px solid #2563EB;
            selection-background-color: #2563EB;
            selection-color: #FFFFFF;
            outline: 0;
        }
        QTreeWidget, QTableWidget {
            background-color: #FFFFFF;
            alternate-background-color: #F8FAFC;
            color: #0F172A;
            gridline-color: #E2E8F0;
            border: 1px solid #CBD5E1;
            border-radius: 5px;
        }
        QTreeWidget::item:selected, QTableWidget::item:selected {
            background-color: #2563EB;
            color: #FFFFFF;
        }
        QHeaderView::section {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                stop:0 #F8FAFC, stop:1 #E2E8F0);
            color: #1E293B;
            font-weight: 700;
            padding: 5px 8px;
            border: none;
            border-right: 1px solid #CBD5E1;
            border-bottom: 1px solid #CBD5E1;
        }

        QTabWidget::pane {
            border: 1px solid #CBD5E1;
            background-color: #FFFFFF;
            border-radius: 5px;
        }
        QTabBar::tab {
            background: #E2E8F0;
            color: #475569;
            padding: 7px 14px;
            border: 1px solid #CBD5E1;
            border-bottom: none;
            border-top-left-radius: 5px;
            border-top-right-radius: 5px;
            margin-right: 2px;
            font-weight: 600;
        }
        QTabBar::tab:selected {
            background: #FFFFFF;
            color: #1D4ED8;
        }
        QGroupBox {
            background-color: #F8FAFC;
            border: 1px solid #CBD5E1;
            border-radius: 6px;
            margin-top: 10px;
            padding-top: 10px;
            font-weight: 700;
            color: #1E3A8A;
        }
        QGroupBox::title {
            subcontrol-origin: margin;
            left: 12px;
            padding: 0 6px;
        }

        QTextEdit#consoleLogEdit {
            background-color: #111827;
            color: #E2E8F0;
            border: 1px solid #94A3B8;
            border-radius: 4px;
            font-family: Consolas, "Courier New", monospace;
            font-size: 11px;
            padding: 6px;
        }
        QStatusBar {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                stop:0 #F8FAFC, stop:1 #E2E8F0);
            border-top: 1px solid #B8C4D4;
            color: #1E293B;
        }
        QLabel#statusPill {
            background-color: #FFFFFF;
            border: 1px solid #CBD5E1;
            border-radius: 4px;
            padding: 2px 8px;
            color: #0F172A;
            font-size: 11px;
            font-weight: 600;
        }
        QLabel#statusCoordPill {
            background-color: #FFFFFF;
            border: 1px solid #94A3B8;
            border-radius: 4px;
            padding: 2px 9px;
            color: #1D4ED8;
            font-family: Consolas, monospace;
            font-size: 11px;
        }
        QProgressBar {
            background-color: #E2E8F0;
            border: 1px solid #94A3B8;
            border-radius: 5px;
            text-align: center;
            color: #0F172A;
            font-weight: 700;
            font-size: 11px;
        }
        QProgressBar::chunk {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:0,
                stop:0 #F97316, stop:1 #0284C7);
            border-radius: 4px;
        }
        QMenu {
            background-color: #FFFFFF;
            color: #0F172A;
            border: 1px solid #94A3B8;
            padding: 4px 0px;
        }
        QMenu::item {
            padding: 6px 22px;
        }
        QMenu::item:selected {
            background-color: #2563EB;
            color: #FFFFFF;
        }
        QMenu::item:disabled {
            color: #94A3B8;
        }
    )");
}

} // namespace Presentation
} // namespace MarcSLM
