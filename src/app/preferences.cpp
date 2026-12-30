// The settings in the Preferences window. A new setting needs a row here and a line in changePreference().

#include "app/controller.h"

#include <algorithm>

namespace toccata {
namespace {

QVariantMap setting(const char* id, const QString& section, const QString& title, const QString& detail, const QStringList& options, int chosen)
{
    return {{QStringLiteral("id"), QString::fromLatin1(id)}, {QStringLiteral("section"), section}, {QStringLiteral("title"), title},
            {QStringLiteral("detail"), detail}, {QStringLiteral("options"), options}, {QStringLiteral("chosen"), chosen}};
}

} // namespace

QVariantList Controller::preferences() const
{
    const QStringList offOn = {tr("Off"), tr("On")}; // shown as a switch
    const QString look = tr("Appearance");
    const QString keys = tr("Keys");
    QStringList percents;
    for (int size : Appearance::sizes())
        percents.append(tr("%1%").arg(size));
    const int size = int(std::ranges::find(Appearance::sizes(), int(std::lround(m_view.size() * 100))) - Appearance::sizes().begin());
    return {
        setting("theme", look, tr("Theme"), m_view.highContrast() ? tr("High contrast hides it until you turn that off") : QString(),
                {tr("Follow Windows"), tr("Light"), tr("Dark")}, int(m_view.theme())),
        setting("paper", look, tr("Score paper in the dark theme"), tr("Printing always uses white paper"), {tr("White"), tr("Dark")},
                m_view.whitePaper() ? 0 : 1),
        setting("contrast", look, tr("High contrast"), tr("Black, white and strong colors"), offOn, m_view.highContrast()),
        setting("size", look, tr("Size of the interface"), tr("Text and buttons; the score has its own zoom"), percents, size),
        setting("keymap", keys, tr("Key map"), m_keys.hasChanges() ? tr("With your own changes") : QString(), m_keys.presets(), m_keys.preset()),
        setting("keypad", keys, tr("Keypad"), tr("A small window with what the number pad does"), offOn, m_view.keypad()),
        setting("buttonKeys", keys, tr("Keys on the toolbars"), tr("The key for each button, below it"), offOn, m_view.buttonKeys()),
    };
}

void Controller::changePreference(const QString& id, int option)
{
    for (const QVariant& row : preferences()) {
        const QVariantMap entry = row.toMap();
        if (entry[QStringLiteral("id")] == id && (option < 0 || option >= entry[QStringLiteral("options")].toStringList().size()))
            return;
    }
    if (id == QLatin1String("theme"))
        m_view.setTheme(Appearance::Theme(option));
    else if (id == QLatin1String("paper"))
        m_view.setWhitePaper(option == 0);
    else if (id == QLatin1String("contrast"))
        m_view.setHighContrast(option == 1);
    else if (id == QLatin1String("size"))
        m_view.setSize(Appearance::sizes()[size_t(option)]);
    else if (id == QLatin1String("keymap"))
        m_keys.choosePreset(option);
    else if (id == QLatin1String("keypad") && m_view.keypad() != (option == 1))
        toggleKeypad();
    else if (id == QLatin1String("buttonKeys"))
        m_view.setButtonKeys(option == 1);
    update();
}

} // namespace toccata
