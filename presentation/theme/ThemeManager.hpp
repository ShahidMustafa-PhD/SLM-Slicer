#ifndef MARCSLM_PRESENTATION_THEME_THEMEMANAGER_HPP
#define MARCSLM_PRESENTATION_THEME_THEMEMANAGER_HPP

#include <QObject>
#include <QString>

namespace MarcSLM {
namespace Presentation {

enum class AppTheme {
    MidnightDark = 0,      // Primary executive dark slate/midnight glossy CAD theme
    BrushedSilverLight = 1 // Secondary metallic platinum light lab theme
};

/**
 * @brief Centralized UI Design-System & Glossy Stylesheet Manager.
 *
 * Single source of truth for all application colors, glossy linear gradients,
 * specular highlights, dock/ribbon/dialog/input styling, and QSettings persistence.
 */
class ThemeManager : public QObject {
    Q_OBJECT

public:
    static ThemeManager& instance();

    AppTheme currentTheme() const noexcept { return m_theme; }
    bool isDark() const noexcept { return m_theme == AppTheme::MidnightDark; }
    QString currentThemeDisplayName() const;

    void applySavedTheme();
    void setTheme(AppTheme theme, bool persist = true);
    void toggleTheme();

    static QString buildStylesheet(AppTheme theme);

signals:
    void themeChanged(AppTheme newTheme);

private:
    explicit ThemeManager(QObject* parent = nullptr);
    ~ThemeManager() override = default;

    ThemeManager(const ThemeManager&) = delete;
    ThemeManager& operator=(const ThemeManager&) = delete;

    AppTheme m_theme = AppTheme::MidnightDark;
};

} // namespace Presentation
} // namespace MarcSLM

#endif // MARCSLM_PRESENTATION_THEME_THEMEMANAGER_HPP
