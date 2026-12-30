#include "helpers.h"
#include "window_helpers.h"

#include <QAccessible>
#include <QQmlEngine>
#include <QQuickItem>
#include <cmath>

using namespace toccata;

namespace {

QStringList spoken;
QStringList problems;

void listen(QAccessibleEvent* event)
{
    if (event->type() == QAccessible::Announcement)
        spoken.append(static_cast<QAccessibleAnnouncementEvent*>(event)->message());
}

// Everything that a screen reader can press or type in must have a name.
void checkNames(QAccessibleInterface* item, int& count)
{
    if (!item || item->state().invisible)
        return;
    const QAccessible::Role role = item->role();
    if (role == QAccessible::Button || role == QAccessible::EditableText || role == QAccessible::ListItem || role == QAccessible::Dialog) {
        ++count;
        if (item->text(QAccessible::Name).trimmed().isEmpty())
            problems.append(QString::fromLatin1(item->object()->metaObject()->className()) + u' ' + item->object()->objectName());
    }
    for (int i = 0; i < item->childCount(); ++i)
        checkNames(item->child(i), count);
}

double contrast(const QColor& a, const QColor& b)
{
    const auto light = [](const QColor& c) {
        const auto part = [](double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
        return 0.2126 * part(c.redF()) + 0.7152 * part(c.greenF()) + 0.0722 * part(c.blueF());
    };
    const double x = light(a);
    const double y = light(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}

} // namespace

TEST_CASE("The command palette finds and runs commands by keyboard and mouse", "[keys]")
{
    QTemporaryDir folder;
    App app(folder);
    app.keys.type("i7cd");
    app.keys.press(Qt::Key_Escape);
    app.keys.press(Qt::Key_K, Qt::ControlModifier);
    REQUIRE(app.c().overlay() == Controller::PaletteOverlay);
    save(app.window.window(), "10-palette.png");
    app.keys.type("octave");
    save(app.window.window(), "11-palette-search.png");
    app.keys.press(Qt::Key_Down); // up, then down
    app.keys.press(Qt::Key_Up);
    app.keys.enter();
    CHECK(app.c().overlay() == Controller::NoOverlay);
    CHECK(app.part().starts_with("C5/1 | D6/1"));

    // A command that asks something goes on asking, and the score has the keyboard.
    app.keys.press(Qt::Key_K, Qt::ControlModifier);
    app.keys.type("repeatmusic"); // spaces do not matter to Typist
    CHECK(app.c().paletteItems(QStringLiteral("repeatmusic")).isEmpty());
    app.keys.enter(); // nothing found, so nothing happens
    CHECK(app.c().overlay() == Controller::PaletteOverlay);
    app.keys.press(Qt::Key_A, Qt::ControlModifier);
    app.keys.type("repe");
    app.keys.enter();
    app.keys.type("1m");
    CHECK(app.part().starts_with("C5/1 | D6/1 | D6/1"));
    app.keys.press(Qt::Key_K, Qt::ControlModifier);
    app.keys.type("goto");
    app.keys.press(Qt::Key_Escape);
    CHECK(app.c().overlay() == Controller::NoOverlay);

    app.keys.press(Qt::Key_K, Qt::ControlModifier);
    app.keys.type("bar");
    click(app.window.window(), QStringLiteral("Go to a bar, instrument or rehearsal mark"));
    CHECK(app.c().asking());
    app.keys.type("3");
    app.keys.enter();
    CHECK(app.c().editor().doc.cursor == Moment{2, 0});
}

TEST_CASE("Keys are changed by keyboard and stay after a restart", "[keys]")
{
    QTemporaryDir folder;
    {
        App app(folder);
        app.keys.press(Qt::Key_F1, Qt::ControlModifier);
        REQUIRE(app.c().overlay() == Controller::KeysOverlay);
        QTest::qWait(30);
        save(app.window.window(), "12-keys.png");
        app.keys.type("goto");
        CHECK(app.window.controller().keys()->rows(QStringLiteral("goto")).isEmpty());
        app.keys.press(Qt::Key_A, Qt::ControlModifier);
        app.keys.type("jump"); // another name for "Go to bar"
        app.keys.enter();
        KeyScreen& keys = *app.window.controller().keys();
        REQUIRE(keys.capturing());
        CHECK(keys.captureTitle() == QStringLiteral("Go to a bar, instrument or rehearsal mark"));
        app.keys.type("r"); // taken by Repeat music
        CHECK(keys.captureMessage().contains(QStringLiteral("Repeat music")));
        QTest::qWait(30);
        save(app.window.window(), "13-keys-conflict.png");
        app.keys.enter();
        CHECK_FALSE(keys.capturing());
        CHECK(app.c().message().contains(QStringLiteral("Taken from")));

        // Two keys after each other, for an action that now has none.
        app.keys.press(Qt::Key_A, Qt::ControlModifier);
        app.keys.type("duplicate");
        app.keys.enter();
        app.keys.type("x");
        app.keys.press(Qt::Key_Tab);
        app.keys.type("y");
        CHECK(keys.captureKeys() == QStringLiteral("X Y"));
        app.keys.enter();
        app.keys.press(Qt::Key_Escape);
        REQUIRE(app.c().overlay() == Controller::NoOverlay);
        app.keys.type("i7c");
        app.keys.press(Qt::Key_Escape);
        app.keys.type("xy1m");
        CHECK(app.part().starts_with("C5/1 | C5/1"));
        CHECK(app.window.window()->title().startsWith(QStringLiteral("Untitled")));
    }
    App app(folder);
    app.keys.type("r");
    CHECK(app.c().asking());
    app.keys.type("4");
    app.keys.enter();
    CHECK(app.c().editor().doc.cursor == Moment{3, 0});

    // Remove, and reset one.
    KeyScreen& keys = *app.window.controller().keys();
    app.keys.press(Qt::Key_F1, Qt::ControlModifier);
    app.keys.type("jump");
    app.keys.press(Qt::Key_Delete);
    CHECK(keys.rows(QStringLiteral("jump"))[0].toMap()[QStringLiteral("keys")].toList().isEmpty());
    app.keys.press(Qt::Key_Backspace, Qt::ControlModifier);
    CHECK_FALSE(keys.rows(QStringLiteral("jump"))[0].toMap()[QStringLiteral("changed")].toBool());
    CHECK(keys.hasChanges()); // Repeat music still has its own
}

TEST_CASE("Keys are changed with the mouse", "[keys]")
{
    QTemporaryDir folder;
    App app(folder);
    QQuickWindow* window = app.window.window();
    chooseMenu(window, {"&Tools", "Change keys"});
    REQUIRE(app.c().overlay() == Controller::KeysOverlay);
    app.keys.type("jump");
    click(window, QStringLiteral("G"));
    REQUIRE(app.window.controller().keys()->capturing());
    app.keys.type("x");
    click(window, QStringLiteral("Save"));
    INFO(app.c().message().toStdString());
    CHECK(app.window.controller().keys()->rows(QStringLiteral("jump"))[0].toMap()[QStringLiteral("changed")].toBool());
    click(window, QStringLiteral("Close (Esc)"));
    CHECK(app.c().overlay() == Controller::NoOverlay);
    app.keys.type("x");
    CHECK(app.c().asking());
}

TEST_CASE("Presets, reset, export and import", "[keys]")
{
    QTemporaryDir folder;
    const QString file = folder.filePath(QStringLiteral("exported.json"));
    AppOptions options;
    options.chooseFile = [&](bool) { return file; };
    App app(folder, false, options);
    KeyScreen& keys = *app.window.controller().keys();
    app.keys.press(Qt::Key_F1, Qt::ControlModifier);
    // Backwards from the search field: Close, Export, Import, Like Sibelius. "Reset all" is off.
    for (int i = 0; i < 4; ++i)
        app.keys.press(Qt::Key_Backtab, Qt::ShiftModifier);
    app.keys.press(Qt::Key_Space);
    REQUIRE(keys.preset() == 2);
    app.keys.press(Qt::Key_Escape);
    REQUIRE(app.c().overlay() == Controller::NoOverlay);
    app.keys.type("n4cd");
    CHECK(app.part().starts_with("C5/4 D5/4"));
    app.keys.type("n");
    app.keys.type("k"); // the key signature, as in Sibelius
    CHECK(app.c().asking());
    app.keys.press(Qt::Key_Escape);

    keys.change(findAction("edit", "cursor.goto", {}), {});
    app.keys.type("x");
    app.keys.enter();
    keys.exportKeys();
    REQUIRE(QFile::exists(file));
    keys.choosePreset(0); // asks first, because there are changes
    CHECK(app.c().choice()[QStringLiteral("text")].toString().contains(QStringLiteral("Replace all keys")));
    app.keys.press(Qt::Key_Escape);
    CHECK(keys.preset() == 2);
    keys.choosePreset(0);
    app.keys.type("r");
    CHECK(keys.preset() == 0);
    CHECK_FALSE(keys.hasChanges());
    keys.importKeys();
    CHECK(keys.preset() == 2);
    app.keys.type("x");
    CHECK(app.c().asking());
    app.keys.press(Qt::Key_Escape);
    keys.resetAll();
    app.keys.enter();
    CHECK(keys.preset() == 2);
    CHECK_FALSE(keys.hasChanges());
}

TEST_CASE("Damaged key settings are kept aside and the app still starts", "[keys]")
{
    QTemporaryDir folder;
    QFile file(folder.filePath(QStringLiteral("keys.json")));
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write("{ damaged");
    file.close();
    App app(folder, true);
    CHECK(app.c().messageIsError());
    CHECK(app.c().message().contains(QStringLiteral("key settings")));
    CHECK(readFile(file.fileName().toStdString()) == "{ damaged");
    app.window.controller().keys()->choosePreset(1);
    CHECK(readFile(folder.filePath(QStringLiteral("keys-unreadable.json")).toStdString()) == "{ damaged");
    CHECK(readFile(file.fileName().toStdString()).find("musescore") != std::string::npos);
}

TEST_CASE("The cheat sheet shows the user's keys and makes a PDF", "[keys]")
{
    QTemporaryDir folder;
    const QString file = folder.filePath(QStringLiteral("sheet.pdf"));
    AppOptions options;
    options.chooseFile = [&](bool) { return file; };
    App app(folder, false, options);
    KeyScreen& keys = *app.window.controller().keys();
    keys.change(findAction("edit", "cursor.goto", {}), QStringLiteral("G"));
    app.keys.type("x");
    app.keys.enter();
    app.keys.press(Qt::Key_F1);
    REQUIRE(app.c().overlay() == Controller::CheatSheetOverlay);
    QTest::qWait(30);
    save(app.window.window(), "14-cheat-sheet.png");
    int lines = 0;
    bool found = false;
    for (const QVariant& column : keys.columns({}, 3)) {
        const QVariantList list = column.toList();
        CHECK_FALSE(list.last().toMap().contains(QStringLiteral("section")));
        for (const QVariant& line : list) {
            ++lines;
            found = found || (line.toMap()[QStringLiteral("title")] == QStringLiteral("Go to a bar, instrument or rehearsal mark")
                              && line.toMap()[QStringLiteral("keys")].toStringList() == QStringList{QStringLiteral("X")});
        }
    }
    CHECK(lines > 80);
    CHECK(found);
    app.keys.press(Qt::Key_P, Qt::ControlModifier);
    const std::string pdf = readFile(file.toStdString());
    CHECK(pdf.starts_with("%PDF"));
    CHECK(pdf.size() > 5000);
    if (const QString shots = qEnvironmentVariable("TOCCATA_SCREENSHOTS"); !shots.isEmpty()) {
        QFile::remove(shots + QStringLiteral("/sheet.pdf"));
        QFile::copy(file, shots + QStringLiteral("/sheet.pdf"));
    }
    app.keys.press(Qt::Key_Escape);
    CHECK(app.c().overlay() == Controller::NoOverlay);
}

TEST_CASE("The Keypad shows and does what the number pad does", "[keys]")
{
    QTemporaryDir folder;
    App app(folder);
    QQuickWindow* window = app.window.window();
    CHECK(app.c().keypad().isEmpty());
    app.keys.press(Qt::Key_F2);
    const auto cell = [&](const char* key) {
        for (const QVariant& entry : app.c().keypad()) {
            if (entry.toMap()[QStringLiteral("key")] == QLatin1String(key))
                return entry.toMap();
        }
        return QVariantMap();
    };
    app.keys.type("i6");
    CHECK(cell("Num6")[QStringLiteral("on")].toBool());
    CHECK(cell("Num5")[QStringLiteral("other")] == QStringLiteral("5"));
    app.keys.type("c");
    save(window, "15-keypad.png");
    QQuickWindow* pad = window->findChild<QQuickWindow*>(QStringLiteral("keypad"));
    REQUIRE(pad);
    CHECK(pad->isVisible());
    save(pad, "15-keypad-window.png");
    click(pad, QStringLiteral("4")); // the number in the corner of the eighth note
    app.keys.type("d");
    CHECK(app.part().starts_with("C5/2 D5/8"));
    app.keys.press(Qt::Key_Escape);
    CHECK(cell("Num5")[QStringLiteral("other")] == QStringLiteral("Q 5"));

    app.keys.press(Qt::Key_Plus, Qt::KeypadModifier);
    CHECK(app.c().keypadPage() == 2);
    app.keys.press(Qt::Key_8, Qt::KeypadModifier);
    CHECK(app.part().starts_with("C5/2 E5/8"));
    save(window, "16-keypad-page-2.png");
    app.keys.press(Qt::Key_F2); // closing it also goes back to the first page
    CHECK(app.c().keypadPage() == 1);
    app.keys.press(Qt::Key_5, Qt::KeypadModifier);
    CHECK(app.part().starts_with("C5/2 E5/4"));
}

TEST_CASE("Zoom, size and contrast work and are remembered", "[keys]")
{
    QTemporaryDir folder;
    {
        App app(folder);
        app.keys.type("i5cdef");
        app.keys.press(Qt::Key_Equal, Qt::ControlModifier);
        CHECK(app.c().view().zoom() == 1.1);
        app.keys.press(Qt::Key_0, Qt::ControlModifier);
        CHECK(app.c().view().zoom() == 1);
        for (int i = 0; i < 20; ++i)
            app.keys.press(Qt::Key_Equal, Qt::ControlModifier);
        CHECK(app.c().view().zoom() == 3);
        for (int i = 0; i < 4; ++i)
            app.keys.press(Qt::Key_Minus, Qt::ControlModifier);
        CHECK(app.c().view().zoom() == 1.5);
        app.keys.press(Qt::Key_K, Qt::ControlModifier);
        app.keys.type("contrast");
        app.keys.enter();
        for (int i = 0; i < 2; ++i) {
            app.keys.press(Qt::Key_K, Qt::ControlModifier);
            app.keys.type("larger");
            app.keys.press(Qt::Key_Down);
            if (app.c().paletteItems(QStringLiteral("larger"))[1].toMap()[QStringLiteral("title")] != QStringLiteral("Larger interface"))
                app.keys.press(Qt::Key_Up);
            app.keys.enter();
        }
        app.keys.press(Qt::Key_F2);
        QTest::qWait(30);
        save(app.window.window(), "17-contrast.png");
    }
    App app(folder, true);
    CHECK(app.c().view().zoom() == 1.5);
    CHECK(app.c().view().size() == 1.25);
    CHECK(app.c().view().highContrast());
    CHECK(app.c().view().keypad());
    QQuickWindow* window = app.window.window();
    save(window, "18-contrast-start.png");
    // Window commands also work outside a score, but others do not.
    app.keys.press(Qt::Key_F1, Qt::ControlModifier);
    CHECK(app.c().overlay() == Controller::KeysOverlay);
    QTest::qWait(30);
    save(window, "19-contrast-keys.png");
    app.keys.press(Qt::Key_Escape);
    app.keys.press(Qt::Key_K, Qt::ControlModifier);
    for (const QVariant& item : app.c().paletteItems({}))
        CHECK(item.toMap()[QStringLiteral("title")] != QStringLiteral("Undo"));
    app.keys.press(Qt::Key_Escape);
    app.keys.type("n");
    REQUIRE(app.c().page() == Controller::NewScorePage);
    app.keys.press(Qt::Key_Escape);
    CHECK(app.c().page() == Controller::StartPage);
    app.keys.type("n");
    app.window.controller().viewPointer()->changeSize(9);
    for (int i = 0; i < 6; ++i)
        app.keys.enter();
    QTest::qWait(30);
    save(window, "20-large-new.png");
    QQuickItem* field = window->activeFocusItem();
    REQUIRE(field);
    CHECK(field->property("text").toString() == QStringLiteral("16")); // the last field, scrolled into view
    CHECK(field->mapToScene({0, field->height()}).y() <= window->height());
}

TEST_CASE("Text stands out enough from what is behind it", "[keys]")
{
    QTemporaryDir folder;
    App app(folder);
    QQmlEngine& engine = app.window.engine();
    QObject* theme = engine.singletonInstance<QObject*>(qmlTypeId("Toccata", 1, 0, "Theme"));
    REQUIRE(theme);
    struct Look {
        const char* name;
        Appearance::Theme theme;
        bool whitePaper;
        bool high;
    };
    for (const Look& look : {Look{"light", Appearance::Light, false, false}, Look{"dark", Appearance::Dark, false, false},
                             Look{"dark, white paper", Appearance::Dark, true, false}, Look{"high contrast", Appearance::Light, false, true},
                             Look{"high contrast, dark", Appearance::Dark, true, true}}) {
        INFO(look.name);
        const bool high = look.high;
        app.window.controller().viewPointer()->setTheme(look.theme);
        app.window.controller().viewPointer()->setWhitePaper(look.whitePaper);
        app.window.controller().viewPointer()->setHighContrast(high);
        CHECK(theme->property("dark").toBool() == (look.theme == Appearance::Dark));
        REQUIRE(theme->property("highContrast").toBool() == high);
        const auto color = [&](const char* name) { return theme->property(name).value<QColor>(); };
        const double least = high ? 7 : 4.5; // WCAG AAA and AA
        for (const char* text : {"ink", "quiet"}) {
            for (const char* behind : {"paper", "chosen", "chosenWrite", "cap", "toolbar", "track", "hover", "card"}) {
                INFO(high << " " << text << " on " << behind);
                CHECK(contrast(color(text), color(behind)) >= least);
            }
        }
        for (const char* text : {"accent", "error", "play", "writeText"}) {
            for (const char* behind : {"paper", "toolbar"}) {
                INFO(text << " on " << behind);
                CHECK(contrast(color(text), color(behind)) >= least);
            }
        }
        for (const char* text : {"music", "scoreEdit", "scoreWrite", "scorePlay", "voice2", "voice3", "voice4", "outOfRange"}) {
            INFO(text << " on the score");
            CHECK(contrast(color(text), color("scorePaper")) >= least);
        }
        for (const char* shape : {"accent", "writeLine"}) // lines and borders
            CHECK(contrast(color(shape), color("toolbar")) >= 3);
        for (const char* badge : {"edit", "write"})
            CHECK(contrast(color("onBadge"), color(badge)) >= least);
    }
}

TEST_CASE("A screen reader hears what happens and finds a name for everything", "[keys]")
{
    QTemporaryDir folder;
    App app(folder);
    QAccessible::setActive(true);
    const auto before = QAccessible::installUpdateHandler(listen);
    const auto heard = [](const QString& text) {
        const bool found = std::ranges::any_of(spoken, [&](const QString& s) { return s.contains(text); });
        if (!found)
            UNSCOPED_INFO("Said: " << spoken.join(QStringLiteral(" / ")).toStdString());
        spoken.clear();
        return found;
    };
    const auto names = [&](const char* where) {
        QTest::qWait(30);
        int count = 0;
        problems.clear();
        checkNames(QAccessible::queryAccessibleInterface(app.window.window()), count);
        INFO(where << ": " << problems.join(QStringLiteral(", ")).toStdString());
        CHECK(count > 2);
        CHECK(problems.isEmpty());
    };
    spoken.clear();
    app.keys.type("i");
    CHECK(heard(QStringLiteral("Write mode, Quarter")));
    app.keys.type("c");
    CHECK(heard(QStringLiteral("C5 quarter")));
    app.keys.press(Qt::Key_Escape);
    CHECK(heard(QStringLiteral("Edit mode")));
    app.keys.type("r");
    CHECK(heard(QStringLiteral("R")));
    app.keys.type("1m");
    CHECK(heard(QStringLiteral("Repeated 1 bar")));
    app.keys.press(Qt::Key_F2);
    names("score");
    int inKeypad = 0;
    checkNames(QAccessible::queryAccessibleInterface(app.window.window()->findChild<QQuickWindow*>(QStringLiteral("keypad"))), inKeypad);
    CHECK(inKeypad > 10);
    CHECK(problems.isEmpty());
    app.keys.press(Qt::Key_K, Qt::ControlModifier);
    app.keys.type("transp");
    CHECK(heard(QStringLiteral("Transpose by an interval or to a key, T")));
    names("palette");
    app.keys.press(Qt::Key_Escape);
    app.keys.press(Qt::Key_F1, Qt::ControlModifier);
    app.keys.type("jump");
    CHECK(heard(QStringLiteral("Go to a bar, instrument or rehearsal mark, Edit mode, G")));
    app.keys.enter();
    app.keys.type("r");
    CHECK(heard(QStringLiteral("Repeat music")));
    names("keys");
    app.keys.press(Qt::Key_Escape);
    app.keys.press(Qt::Key_Escape);
    app.keys.press(Qt::Key_F1);
    app.keys.type("undo");
    CHECK(heard(QStringLiteral("Undo: Ctrl+Z")));
    names("cheat sheet");
    app.keys.press(Qt::Key_Escape);
    QAccessible::installUpdateHandler(before);
}
