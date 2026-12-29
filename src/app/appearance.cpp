#include "app/appearance.h"

#include <QAccessibilityHints>
#include <QGuiApplication>
#include <QSettings>
#include <QStyleHints>
#include <algorithm>
#include <iterator>

namespace toccata {
namespace {

constexpr int zooms[] = {50, 60, 75, 90, 100, 110, 125, 150, 175, 200, 250, 300};
constexpr int sizes[] = {100, 110, 125, 150, 175, 200};

template <typename Steps>
int step(const Steps& steps, int now, int by)
{
    if (by == 0)
        return 100;
    const auto at = std::lower_bound(std::begin(steps), std::end(steps), now) - std::begin(steps);
    return steps[std::clamp<ptrdiff_t>(at + by, 0, std::size(steps) - 1)];
}

template <typename Steps>
int known(const Steps& steps, int value)
{
    return std::find(std::begin(steps), std::end(steps), value) == std::end(steps) ? 100 : value;
}

} // namespace

Appearance::Appearance(const QString& folder) : m_file(folder + QStringLiteral("/settings.ini"))
{
    const QSettings settings(m_file, QSettings::IniFormat);
    m_zoom = known(zooms, settings.value(QStringLiteral("zoom"), 100).toInt());
    m_size = known(sizes, settings.value(QStringLiteral("size"), 100).toInt());
    m_keypad = settings.value(QStringLiteral("keypad"), false).toBool();
    // Follows the system until the user chooses.
    const bool system = QGuiApplication::styleHints()->accessibility()->contrastPreference() == Qt::ContrastPreference::HighContrast;
    m_highContrast = settings.value(QStringLiteral("highContrast"), system).toBool();
}

void Appearance::store(const char* name, const QVariant& value)
{
    QSettings(m_file, QSettings::IniFormat).setValue(QLatin1String(name), value);
    Q_EMIT changed();
}

int Appearance::changeZoom(int by)
{
    m_zoom = step(zooms, m_zoom, by);
    store("zoom", m_zoom);
    return m_zoom;
}

int Appearance::changeSize(int by)
{
    m_size = step(sizes, m_size, by);
    store("size", m_size);
    return m_size;
}

void Appearance::setHighContrast(bool on)
{
    m_highContrast = on;
    store("highContrast", on);
}

void Appearance::setKeypad(bool open)
{
    m_keypad = open;
    store("keypad", open);
}

} // namespace toccata
