#include "app/keyscreen.h"

#include "app/controller.h"
#include "platform/keys.h"

#include <QDir>
#include <QFile>
#include <QKeyEvent>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QSaveFile>
#include <stdexcept>

namespace toccata {
namespace {

QString text(const std::string& s) { return QString::fromStdString(s); }

std::vector<Preset> loadPresets()
{
    std::vector<Preset> out;
    for (const char* id : {"default", "musescore", "sibelius"}) {
        QFile file(QStringLiteral(":/resources/keymaps/%1.json").arg(QLatin1String(id)));
        if (!file.open(QIODevice::ReadOnly))
            qFatal("Missing key map: %s", id);
        out.push_back({id, {}, KeyMap::fromJson(file.readAll().toStdString())});
    }
    out[0].title = "Toccata";
    out[1].title = "Like MuseScore";
    out[2].title = "Like Sibelius";
    return out;
}

QString writeFile(const QString& path, const std::string& content)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(content.data(), qint64(content.size())) != qint64(content.size())
        || !file.commit())
        return KeyScreen::tr("%1 could not be written: %2").arg(QDir::toNativeSeparators(path), file.errorString());
    return {};
}

bool matches(const Action& action, const std::vector<std::string>& keys, const QString& filter)
{
    if (searchScore(action, filter.toStdString()))
        return true;
    for (const std::string& k : keys) {
        if (text(k).contains(filter.trimmed(), Qt::CaseInsensitive) || text(keysForDisplay(k)).contains(filter.trimmed(), Qt::CaseInsensitive))
            return true;
    }
    return false;
}

QString titlesOf(const std::vector<Binding>& bindings)
{
    QStringList out;
    for (const Binding& b : bindings) {
        const QString title = QStringLiteral("\u201c%1\u201d").arg(text(b.what().title));
        if (!out.contains(title))
            out.append(title);
    }
    return out.join(QStringLiteral(", "));
}

} // namespace

KeyScreen::KeyScreen(Controller& app, const QString& folder)
    : m_app(app), m_file(folder + QStringLiteral("/keys.json")), m_settings(loadPresets())
{
    load();
}

void KeyScreen::load()
{
    QFile file(m_file);
    if (!file.exists())
        return;
    try {
        if (!file.open(QIODevice::ReadOnly))
            throw std::runtime_error(file.errorString().toStdString());
        m_settings.fromJson(file.readAll().toStdString());
    } catch (const std::runtime_error& e) {
        m_unreadable = true;
        m_app.notify(tr("Your key settings could not be read, so Toccata uses its own keys. %1").arg(QString::fromUtf8(e.what())), true);
    }
}

QStringList KeyScreen::presets() const
{
    QStringList out;
    for (const Preset& p : m_settings.presets())
        out.append(text(p.title));
    return out;
}

int KeyScreen::preset() const
{
    int index = 0;
    while (m_settings.presets()[size_t(index)].id != m_settings.preset())
        ++index;
    return index;
}

QVariantList KeyScreen::rows(const QString& filter) const
{
    QVariantList out;
    const std::vector<Action>& actions = allActions();
    for (int i = 0; i < int(actions.size()); ++i) {
        const std::vector<std::string> keys = m_settings.keysOf(i);
        if (!matches(actions[size_t(i)], keys, filter))
            continue;
        QVariantList caps;
        for (const std::string& k : keys) {
            caps.append(QVariantMap{{QStringLiteral("keys"), text(k)},
                                    {QStringLiteral("text"), text(keysForDisplay(k))},
                                    {QStringLiteral("fixed"), KeySettings::isFixed(k)}});
        }
        out.append(QVariantMap{{QStringLiteral("id"), i},
                               {QStringLiteral("section"), text(modeTitle(actions[size_t(i)].mode))},
                               {QStringLiteral("title"), text(actions[size_t(i)].title)},
                               {QStringLiteral("keys"), caps},
                               {QStringLiteral("changed"), m_settings.isChanged(i)}});
    }
    return out;
}

QVariantList KeyScreen::columns(const QString& filter, int count) const
{
    QVariantList lines;
    std::string mode;
    const std::vector<Action>& actions = allActions();
    for (int i = 0; i < int(actions.size()); ++i) {
        const Action& action = actions[size_t(i)];
        const std::vector<std::string> keys = m_settings.keysOf(i);
        if (keys.empty() || !matches(action, keys, filter))
            continue;
        if (action.mode != mode) {
            mode = action.mode;
            lines.append(QVariantMap{{QStringLiteral("section"), text(modeTitle(mode))}});
        }
        QStringList names;
        for (const std::string& k : keys)
            names.append(text(keysForDisplay(k)));
        lines.append(QVariantMap{{QStringLiteral("title"), text(action.title)}, {QStringLiteral("keys"), names}});
    }
    count = std::max(1, count);
    const qsizetype each = (lines.size() + count - 1) / count;
    QVariantList out;
    for (qsizetype from = 0; from < lines.size();) {
        qsizetype end = std::min(from + std::max<qsizetype>(each, 2), lines.size());
        // A heading must not stand alone at the bottom.
        if (end < lines.size() && lines[end - 1].toMap().contains(QStringLiteral("section")))
            --end;
        out.append(QVariant(lines.mid(from, end - from)));
        from = end;
    }
    return out;
}

void KeyScreen::change(int action, const QString& instead)
{
    if (action < 0 || action >= int(allActions().size()) || KeySettings::isFixed(instead.toStdString()))
        return;
    m_action = action;
    m_instead = instead.toStdString();
    m_keys.clear();
    m_more = false;
    m_canSave = false;
    m_message = takesSequences(allActions()[size_t(action)].mode)
        ? tr("For two keys after each other, press Tab in between.")
        : QString();
    Q_EMIT captureChanged();
}

QString KeyScreen::captureTitle() const
{
    return capturing() ? text(allActions()[size_t(m_action)].title) : QString();
}

QString KeyScreen::captureKeys() const
{
    return text(keysForDisplay(m_keys)) + (m_more ? QStringLiteral(" \u2026") : QString());
}

void KeyScreen::capture(const QKeyEvent& event)
{
    if (event.isAutoRepeat())
        return;
    const std::string name = keyName(event);
    if (name == "Esc") {
        cancelCapture();
        return;
    }
    if (event.key() == Qt::Key_Tab) {
        m_more = m_canSave && takesSequences(allActions()[size_t(m_action)].mode);
        Q_EMIT captureChanged();
        return;
    }
    if (name == "Enter" && m_canSave && !m_more) {
        saveCapture();
        return;
    }
    if (name.empty()) {
        if (event.key() >= Qt::Key_Dead_Grave && event.key() <= Qt::Key_Dead_Longsolidusoverlay) {
            m_message = tr("On your keyboard this key waits for the next letter, so it cannot be used.");
            Q_EMIT captureChanged();
        }
        return; // Shift alone, and so on
    }
    m_keys = m_more ? m_keys + " " + name : name;
    m_more = false;
    const std::string problem = KeySettings::problemWith(m_action, m_keys);
    m_canSave = problem.empty();
    if (!problem.empty()) {
        m_message = text(problem);
    } else if (const auto taken = m_settings.conflicts(m_action, m_keys); !taken.empty()) {
        QStringList uses;
        for (const Binding& b : taken)
            uses.append(tr("%1 is used for \u201c%2\u201d (%3)").arg(text(keysForDisplay(b.keys)), text(b.what().title), text(modeTitle(b.what().mode))));
        m_message = tr("%1. If you save, it stops working there.").arg(uses.join(QStringLiteral(", ")));
    } else {
        m_message = tr("This key is free.");
    }
    Q_EMIT captureChanged();
}

void KeyScreen::saveCapture()
{
    if (!m_canSave || m_action < 0)
        return;
    const int action = std::exchange(m_action, -1);
    const auto taken = m_settings.assign(action, m_instead, m_keys);
    QString message = tr("\u201c%1\u201d is now on %2.").arg(text(allActions()[size_t(action)].title), text(keysForDisplay(m_keys)));
    if (!taken.empty())
        message += u' ' + tr("Taken from %1.").arg(titlesOf(taken));
    Q_EMIT captureChanged();
    keysChanged(message);
}

void KeyScreen::cancelCapture()
{
    m_action = -1;
    Q_EMIT captureChanged();
}

void KeyScreen::remove(int action, const QString& keys)
{
    if (keys.isEmpty() || KeySettings::isFixed(keys.toStdString()))
        return;
    m_settings.remove(action, keys.toStdString());
    keysChanged(tr("Removed %1 from \u201c%2\u201d.").arg(text(keysForDisplay(keys.toStdString())), text(allActions()[size_t(action)].title)));
}

void KeyScreen::reset(int action)
{
    if (!m_settings.isChanged(action))
        return;
    const auto taken = m_settings.reset(action);
    QString message = tr("\u201c%1\u201d has its original keys again.").arg(text(allActions()[size_t(action)].title));
    if (!taken.empty())
        message += u' ' + tr("Taken from %1.").arg(titlesOf(taken));
    keysChanged(message);
}

void KeyScreen::startOver(const QString& question, const QString& button, const std::string& preset)
{
    const auto go = [this, preset] {
        m_settings.choosePreset(preset);
        keysChanged(tr("The keys are now: %1.").arg(presets()[this->preset()]));
    };
    if (!m_settings.hasChanges()) {
        go();
        return;
    }
    m_app.ask({question, {{QStringLiteral("R"), button, go}, {QStringLiteral("Esc"), tr("Cancel"), {}}}});
}

void KeyScreen::resetAll()
{
    if (m_settings.hasChanges())
        startOver(tr("Reset all keys that you changed?"), tr("Reset"), m_settings.preset());
}

void KeyScreen::choosePreset(int index)
{
    if (index < 0 || index >= int(m_settings.presets().size()) || index == preset())
        return;
    startOver(tr("Replace all keys, including those that you changed? Export them first if you want to keep them."),
              tr("Replace"), m_settings.presets()[size_t(index)].id);
}

void KeyScreen::keysChanged(const QString& message)
{
    ++m_version;
    if (m_unreadable) {
        QString kept = m_file;
        kept.replace(QStringLiteral("keys.json"), QStringLiteral("keys-unreadable.json"));
        QFile::remove(kept);
        QFile::rename(m_file, kept);
        m_unreadable = false;
    }
    const QString error = writeFile(m_file, m_settings.toJson());
    if (error.isEmpty())
        m_app.notify(message);
    else
        m_app.notify(tr("The keys work now, but could not be saved. %1").arg(error), true);
    Q_EMIT changed();
    m_app.update();
}

void KeyScreen::importKeys()
{
    m_app.pickFile({false, false, {}, tr("Toccata keys (*.json)"), QStringLiteral("json"), [this](const QString& path) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly) || file.size() > 1024 * 1024) {
            m_app.notify(tr("%1 could not be read.").arg(QDir::toNativeSeparators(path)), true);
            return;
        }
        try {
            const int unknown = m_settings.fromJson(file.readAll().toStdString());
            keysChanged(tr("Imported %1.").arg(QFileInfo(path).fileName())
                        + (unknown ? u' ' + tr("Left out %n action(s) that this version does not know.", nullptr, unknown) : QString()));
        } catch (const std::runtime_error& e) {
            m_app.notify(tr("%1 was not imported. %2").arg(QFileInfo(path).fileName(), QString::fromUtf8(e.what())), true);
        }
    }});
}

void KeyScreen::exportKeys()
{
    m_app.pickFile({true, false, QStringLiteral("Toccata keys.json"), tr("Toccata keys (*.json)"), QStringLiteral("json"),
                    [this](const QString& path) {
        const QString error = writeFile(path, m_settings.toJson());
        m_app.notify(error.isEmpty() ? tr("Exported to %1.").arg(QFileInfo(path).fileName()) : error, !error.isEmpty());
    }});
}

void KeyScreen::printSheet()
{
    m_app.pickFile({true, false, QStringLiteral("Toccata cheat sheet.pdf"), tr("PDF files (*.pdf)"), QStringLiteral("pdf"),
                    [this](const QString& path) {
        const QString error = writeSheet(path);
        m_app.notify(error.isEmpty() ? tr("Saved %1. Open it to print.").arg(QFileInfo(path).fileName()) : error, !error.isEmpty());
    }});
}

QString KeyScreen::writeSheet(const QString& path) const
{
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly)) {
        QPdfWriter pdf(&file);
        pdf.setTitle(tr("Toccata cheat sheet"));
        pdf.setPageSize(QPageSize(QPageSize::A4));
        pdf.setPageMargins(QMarginsF(12, 12, 12, 12), QPageLayout::Millimeter);
        pdf.setResolution(300);
        QPainter painter(&pdf);
        const double mm = 300 / 25.4;
        const double line = 4.2 * mm;
        const double gap = 8 * mm;
        const double width = (pdf.width() - gap) / 2;
        const double top = 14 * mm;
        const int fit = int((pdf.height() - top) / line);
        const auto font = [&](double size, bool bold) {
            QFont f = painter.font();
            f.setPixelSize(int(size * mm));
            f.setBold(bold);
            painter.setFont(f);
        };
        // As many columns as it takes for each to fit on a page, two to a page.
        QVariantList all;
        const auto fits = [&] {
            return std::ranges::all_of(all, [&](const QVariant& c) { return c.toList().size() <= fit; });
        };
        for (int count = 2; all.isEmpty() || !fits(); count += 2)
            all = columns({}, count);
        for (qsizetype c = 0; c < all.size(); ++c) {
            if (c > 0 && c % 2 == 0)
                pdf.newPage();
            if (c % 2 == 0) {
                font(6, true);
                painter.drawText(QRectF(0, 0, pdf.width(), 10 * mm), Qt::AlignVCenter,
                                 preset() == 0 ? tr("Toccata keys") : tr("Toccata keys (%1)").arg(presets()[preset()]));
            }
            const double x = c % 2 ? width + gap : 0;
            double y = top;
            for (const QVariant& entry : all[c].toList()) {
                const QVariantMap row = entry.toMap();
                const QRectF box(x, y, width, line);
                if (row.contains(QStringLiteral("section"))) {
                    font(3.3, true);
                    painter.drawText(box, Qt::AlignVCenter, row.value(QStringLiteral("section")).toString());
                    painter.drawLine(box.bottomLeft(), box.bottomRight());
                } else {
                    font(2.9, false);
                    const QString title = row.value(QStringLiteral("title")).toString();
                    const QFontMetricsF metrics(painter.font(), &pdf);
                    painter.drawText(box, Qt::AlignVCenter, title);
                    const double left = width - metrics.horizontalAdvance(title) - 3 * mm;
                    font(2.9, true);
                    const QString keys = row.value(QStringLiteral("keys")).toStringList().join(QStringLiteral("   "));
                    painter.drawText(box, Qt::AlignVCenter | Qt::AlignRight,
                                     QFontMetricsF(painter.font(), &pdf).elidedText(keys, Qt::ElideRight, left));
                }
                y += line;
            }
        }
        painter.end();
        if (file.commit())
            return {};
    }
    return tr("%1 could not be written: %2").arg(QDir::toNativeSeparators(path), file.errorString());
}

} // namespace toccata
