// The second milestone in the real window: new score, saving, crash recovery, and the mouse.
#include "helpers.h"
#include "layout/layout.h"
#include "app/scoreview.h"
#include "window_helpers.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QQuickItem>

namespace toccata {

namespace {
QString recoveryFolder(const QString& data) { return data + QStringLiteral("/recovery"); }

QStringList recoveryFiles(const QString& data)
{
    return QDir(recoveryFolder(data)).entryList({QStringLiteral("*.toccata")});
}

QString titleOf(const Controller& c, int item)
{
    return c.startItems()[item].toMap()[QStringLiteral("title")].toString();
}
}

// Another process: writes some notes and waits to be killed. The test below starts it.
int writeAndWait()
{
    Window app(testOptions(qEnvironmentVariable("TOCCATA_DATA"), true));
    if (!QTest::qWaitForWindowActive(app.window()))
        return 1;
    Typist keys(app.window());
    keys.type("n");
    keys.type("Crash");
    keys.press(Qt::Key_Return, Qt::ControlModifier);
    keys.type("i5cdef7g");
    return QCoreApplication::exec();
}

TEST_CASE("A score by keyboard alone: new, write, edit, save, close, open again", "[safe]")
{
    QTemporaryDir folder;
    const QString file = folder.filePath(QStringLiteral("My piece.toccata"));
    std::string piano;
    std::string cello;
    {
        AppOptions options = testOptions(folder.path(), true);
        options.chooseFile = [&](bool) { return file; };
        Window app(options);
        QQuickWindow* window = app.window();
        REQUIRE(QTest::qWaitForWindowActive(window));
        const Controller& c = app.controller();
        Typist keys(window);
        CHECK(c.page() == Controller::StartPage);
        CHECK(titleOf(c, 0) == QStringLiteral("New score"));
        save(window, "1-start.png");

        keys.type("n");
        CHECK(c.page() == Controller::NewScorePage);
        keys.type("Etude");
        keys.enter();
        keys.type("Me");
        keys.enter();
        keys.type("pia");
        save(window, "2-new.png");
        keys.enter();
        keys.type("cel");
        keys.enter(2);
        keys.type("D"); // each field's text is selected, so typing replaces it
        keys.enter();
        keys.type("3/4");
        keys.enter();
        keys.type("90");
        keys.enter();
        keys.type("8");
        keys.enter();
        REQUIRE(c.page() == Controller::ScorePage);
        const Editor& editor = c.editor();
        CHECK(editor.score().title == "Etude");
        CHECK(editor.score().composer == "Me");
        CHECK(editor.score().staffCount() == 3);
        CHECK(editor.score().barCount() == 8);
        CHECK(editor.score().barInfo[7] == BarInfo{3, 4, 2});
        CHECK(editor.score().tempoAt(0) == 90);
        CHECK_FALSE(c.hasUnsavedChanges());

        keys.type("i5def6.a");
        keys.press(Qt::Key_Escape);
        keys.type("g1");
        keys.enter();
        keys.type("y2m");
        keys.type("ww");
        keys.type("p");
        CHECK(describeStaff(editor.score(), 0).starts_with("D5/4 E5/4 F#5/4 | A5/2. | D5/4 E5/4 F#5/4 | A5/2. | -"));
        keys.type("d");
        CHECK(describeStaff(editor.score(), 0).starts_with("D5/4 E5/4 F#5/4 | A5/2. | - | - | -"));
        keys.press(Qt::Key_Escape);
        keys.type("jji5dt4.a3b5g");
        keys.press(Qt::Key_Escape);
        CHECK(c.hasUnsavedChanges());
        CHECK(window->title().contains(u'*'));
        save(window, "3-score.png");

        keys.press(Qt::Key_S, Qt::ControlModifier);
        CHECK(c.message() == QStringLiteral("Saved My piece.toccata."));
        CHECK_FALSE(c.hasUnsavedChanges());
        CHECK(window->title() == QStringLiteral("My piece \u2013 Toccata"));
        piano = describeStaff(editor.score(), 0);
        cello = describeStaff(editor.score(), 2);
        CHECK(window->close());
    }
    CHECK(recoveryFiles(folder.path()).isEmpty());
    Window app(testOptions(folder.path(), true));
    REQUIRE(QTest::qWaitForWindowActive(app.window()));
    const Controller& c = app.controller();
    CHECK(c.page() == Controller::StartPage);
    Typist(app.window()).type("1");
    REQUIRE(c.page() == Controller::ScorePage);
    CHECK(describeStaff(c.editor().score(), 0) == piano);
    CHECK(describeStaff(c.editor().score(), 2) == cello);
    CHECK(c.editor().score().title == "Etude");
}

TEST_CASE("Work survives when the app is killed", "[safe]")
{
    QTemporaryDir folder;
    QProcess other;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("TOCCATA_DATA"), folder.path());
    other.setProcessEnvironment(environment);
    other.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--write-and-wait")});
    REQUIRE(other.waitForStarted());
    REQUIRE(QTest::qWaitFor([&] { return !recoveryFiles(folder.path()).isEmpty(); }, 20000));
    {
        // While it runs, its work is not offered to another window.
        Window second(testOptions(folder.path(), true));
        CHECK(titleOf(second.controller(), 0) == QStringLiteral("New score"));
    }
    REQUIRE(other.state() == QProcess::Running);
    other.kill();
    REQUIRE(other.waitForFinished());

    Window app(testOptions(folder.path(), true));
    REQUIRE(QTest::qWaitForWindowActive(app.window()));
    const Controller& c = app.controller();
    CHECK(titleOf(c, 0) == QStringLiteral("Recover Crash"));
    save(app.window(), "4-recover.png");
    Typist(app.window()).enter();
    REQUIRE(c.page() == Controller::ScorePage);
    CHECK(describeStaff(c.editor().score(), 0).starts_with("C5/4 D5/4 E5/4 F5/4 | G5/1 | -"));
    CHECK(c.hasUnsavedChanges());
    CHECK(recoveryFiles(folder.path()).size() == 1); // this session's own copy replaced the old one
}

TEST_CASE("Closing with unsaved changes asks first", "[safe]")
{
    QTemporaryDir folder;
    QString file;
    AppOptions options = testOptions(folder.path(), false);
    options.chooseFile = [&](bool) { return file; };
    Window app(options);
    QQuickWindow* window = app.window();
    REQUIRE(QTest::qWaitForWindowActive(window));
    const Controller& c = app.controller();
    Typist keys(window);
    keys.type("i5c");
    REQUIRE(QTest::qWaitFor([&] { return !recoveryFiles(folder.path()).isEmpty(); }, 10000));

    window->close();
    CHECK(window->isVisible());
    CHECK_FALSE(c.choice().isEmpty());
    save(window, "5-close.png");
    keys.press(Qt::Key_Escape);
    CHECK(c.choice().isEmpty());
    CHECK(window->isVisible());
    keys.type("d"); // the score has the keyboard again
    CHECK(describeStaff(c.editor().score(), 0).starts_with("C5/4 D5/4"));

    window->close();
    keys.type("s"); // no file chosen: still open and unsaved
    CHECK(window->isVisible());
    CHECK(c.hasUnsavedChanges());

    file = folder.filePath(QStringLiteral("no such folder/x.toccata"));
    window->close();
    keys.type("s"); // cannot be written: still open, and says so
    CHECK(window->isVisible());
    CHECK(c.messageIsError());
    CHECK(c.hasUnsavedChanges());
    CHECK(recoveryFiles(folder.path()).size() == 1);

    file = folder.filePath(QStringLiteral("good.toccata"));
    window->close();
    keys.type("s");
    CHECK_FALSE(window->isVisible());
    CHECK(QFile::exists(file));
    CHECK(recoveryFiles(folder.path()).isEmpty());
}

TEST_CASE("Changes that were undone leave no recovery copy", "[safe]")
{
    QTemporaryDir folder;
    Window app(testOptions(folder.path(), false));
    REQUIRE(QTest::qWaitForWindowActive(app.window()));
    Typist keys(app.window());
    keys.type("i5c");
    REQUIRE(QTest::qWaitFor([&] { return !recoveryFiles(folder.path()).isEmpty(); }, 10000));
    keys.press(Qt::Key_Z, Qt::ControlModifier);
    CHECK_FALSE(app.controller().hasUnsavedChanges());
    CHECK(app.window()->close());
    CHECK(recoveryFiles(folder.path()).isEmpty());
}

TEST_CASE("Not saving closes and removes the recovery copy", "[safe]")
{
    QTemporaryDir folder;
    Window app(testOptions(folder.path(), false));
    REQUIRE(QTest::qWaitForWindowActive(app.window()));
    Typist keys(app.window());
    keys.type("i5c");
    REQUIRE(QTest::qWaitFor([&] { return !recoveryFiles(folder.path()).isEmpty(); }, 10000));
    app.window()->close();
    keys.type("d");
    CHECK_FALSE(app.window()->isVisible());
    CHECK(recoveryFiles(folder.path()).isEmpty());
}

TEST_CASE("A damaged file is refused and left alone", "[safe]")
{
    QTemporaryDir folder;
    const QString path = folder.filePath(QStringLiteral("bad.toccata"));
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write("{\"format\": \"toccata\", \"version\": 1, ");
    file.close();
    AppOptions options = testOptions(folder.path(), false);
    options.chooseFile = [&](bool) { return path; };
    Window app(options);
    REQUIRE(QTest::qWaitForWindowActive(app.window()));
    const Controller& c = app.controller();
    Typist keys(app.window());
    keys.type("i5c");
    keys.press(Qt::Key_O, Qt::ControlModifier);
    keys.type("d"); // do not save
    CHECK(c.messageIsError());
    CHECK(c.hasUnsavedChanges());
    CHECK(describeStaff(c.editor().score(), 0).starts_with("C5/4")); // still the old score
    REQUIRE(file.open(QIODevice::ReadOnly));
    CHECK(file.readAll() == "{\"format\": \"toccata\", \"version\": 1, ");
}

TEST_CASE("The new-score page points at what is wrong", "[safe]")
{
    QTemporaryDir folder;
    Window app(testOptions(folder.path(), true));
    REQUIRE(QTest::qWaitForWindowActive(app.window()));
    const Controller& c = app.controller();
    Typist keys(app.window());
    keys.type("n");
    keys.enter(3);
    keys.type("H");
    keys.enter(4);
    CHECK(c.page() == Controller::NewScorePage);
    keys.type("G"); // the key field has the keyboard, with its text selected
    keys.press(Qt::Key_Return, Qt::ControlModifier);
    REQUIRE(c.page() == Controller::ScorePage);
    CHECK(c.editor().score().staffCount() == 2);
    CHECK(c.editor().score().barInfo[0].fifths == 1);
}

TEST_CASE("The file dialog opens and gives the keyboard back", "[safe]")
{
    QTemporaryDir folder;
    Window app(testOptions(folder.path(), false));
    REQUIRE(QTest::qWaitForWindowActive(app.window()));
    QObject* dialog = app.window()->findChild<QObject*>(QStringLiteral("fileDialog"));
    REQUIRE(dialog);
    Typist keys(app.window());
    keys.press(Qt::Key_S, Qt::ControlModifier);
    CHECK(dialog->property("visible").toBool());
    QMetaObject::invokeMethod(dialog, "reject");
    CHECK(QTest::qWaitFor([&] { return !dialog->property("visible").toBool(); }));
    CHECK(QTest::qWaitFor([&] {
        const QQuickItem* item = app.window()->activeFocusItem();
        return item && item->inherits("toccata::ScoreView");
    }));
    keys.type("i5c");
    CHECK(describeStaff(app.controller().editor().score(), 0).starts_with("C5/4"));
}

TEST_CASE("Hints and the menu work with the mouse", "[safe]")
{
    QTemporaryDir folder;
    Window app(testOptions(folder.path(), false));
    QQuickWindow* window = app.window();
    REQUIRE(QTest::qWaitForWindowActive(window));
    const Controller& c = app.controller();
    // Items made by a Repeater are children in the scene, not in the object tree.
    const std::function<QQuickItem*(QQuickItem*, const QString&)> withText = [&](QQuickItem* item, const QString& text) -> QQuickItem* {
        if (item->isVisible() && item->property("text").toString() == text)
            return item;
        for (QQuickItem* child : item->childItems()) {
            if (QQuickItem* found = withText(child, text))
                return found;
        }
        return nullptr;
    };
    const auto click = [&](const QString& text) {
        QQuickItem* item = withText(window->contentItem(), text);
        INFO(text.toStdString());
        REQUIRE(item);
        QTest::mouseClick(window, Qt::LeftButton, {}, item->mapToScene({item->width() / 2, item->height() / 2}).toPoint());
    };
    click(QStringLiteral("I"));
    CHECK(c.writing());
    QTest::qWait(50); // the hints for write mode replace the others
    click(QStringLiteral("A"));
    CHECK(describeStaff(c.editor().score(), 0).starts_with("A4/4"));
    Typist(window).type("b"); // the score still has the keyboard
    CHECK(describeStaff(c.editor().score(), 0).starts_with("A4/4 B4/4"));
    click(QStringLiteral("&File"));
    CHECK(QTest::qWaitFor([&] { return withText(window->contentItem(), QStringLiteral("New score")) != nullptr; }));
    QTest::qWait(50);
    save(window, "8-menu.png");
}

TEST_CASE("Signatures and clefs on the page", "[safe]")
{
    QTemporaryDir folder;
    Window app(testOptions(folder.path(), true));
    REQUIRE(QTest::qWaitForWindowActive(app.window()));
    Typist keys(app.window());
    keys.type("n");
    keys.enter(2);
    for (const char* name : {"ten", "vio", "dou", "pia"}) {
        keys.type(QString::fromLatin1(name));
        keys.enter();
    }
    keys.enter();
    keys.type("Eb");
    keys.press(Qt::Key_Return, Qt::ControlModifier);
    REQUIRE(app.controller().page() == Controller::ScorePage);
    keys.type("i4efgabcde5fgab");
    keys.press(Qt::Key_Escape);
    const auto ask = [&](Qt::Key key, const char* text) {
        keys.press(key, Qt::ShiftModifier);
        keys.type(QString::fromLatin1(text));
        keys.enter();
    };
    keys.type("w");
    ask(Qt::Key_T, "6/8");
    ask(Qt::Key_K, "F#");
    keys.type("i4fgabcdefgabc");
    keys.press(Qt::Key_Escape);
    keys.type("w");
    ask(Qt::Key_K, "C");
    ask(Qt::Key_T, "12/8");
    save(app.window(), "9-signatures.png");
    CHECK(problemsIn(app.controller().editor().score()) == "");
}

TEST_CASE("Selecting and writing with the mouse", "[safe]")
{
    QTemporaryDir folder;
    Window app(testOptions(folder.path(), false));
    QQuickWindow* window = app.window();
    REQUIRE(QTest::qWaitForWindowActive(window));
    const Editor& editor = app.controller().editor();
    Typist keys(window);
    keys.type("i5cdef7g");
    keys.press(Qt::Key_Escape);
    const auto* view = window->findChild<ScoreView*>();
    REQUIRE(view);
    CHECK(view->space() == 8); // at 100%, with the usual staff of 6 mm
    const auto pixels = [&](int staff, Moment at, double y) {
        const Layout& l = view->layout();
        const Slot* slot = l.slotAt(staff, at);
        return view->mapToScene(view->toItem({(slot->at == at ? slot->x : l.xAt(at)) + 0.7, slot->top + y}));
    };

    QTest::mouseClick(window, Qt::LeftButton, {}, pixels(0, {0, {1, 4}}, 1).toPoint());
    CHECK(editor.doc.cursor == Moment{0, {1, 4}});
    CHECK_FALSE(editor.doc.selection);
    QTest::mouseClick(window, Qt::LeftButton, Qt::ShiftModifier, pixels(0, {0, {3, 4}}, 1).toPoint());
    CHECK(editor.doc.selection == Range{0, {0, {1, 4}}, {1, 0}});

    QTest::mousePress(window, Qt::LeftButton, {}, pixels(0, {0, 0}, 1).toPoint());
    QTest::mouseMove(window, pixels(0, {0, {1, 2}}, 1).toPoint());
    QTest::mouseMove(window, pixels(1, {1, 0}, 2).toPoint());
    QTest::mouseRelease(window, Qt::LeftButton, {}, pixels(1, {1, 0}, 2).toPoint());
    CHECK(editor.doc.selection == Range{0, {0, 0}, {2, 0}, 1});
    save(window, "6-drag.png");

    keys.press(Qt::Key_Escape);
    keys.type("i5");
    QTest::mouseMove(window, pixels(1, {0, 0}, 2).toPoint());
    save(window, "7-pointer.png");
    // The middle line of the viola is C4. In an empty bar, the place follows the note length.
    QTest::mouseClick(window, Qt::LeftButton, {}, pixels(1, {2, {1, 2}}, 2).toPoint());
    CHECK(describeStaff(editor.score(), 1).starts_with("- | - | r/2 C4/4 r/4"));
    QTest::mouseClick(window, Qt::LeftButton, {}, pixels(1, {2, {1, 2}}, 1).toPoint());
    CHECK(describeStaff(editor.score(), 1).starts_with("- | - | r/2 [C4 E4]/4 r/4"));
    keys.type("d");
    CHECK(describeStaff(editor.score(), 1).starts_with("- | - | r/2 [C4 E4]/4 D4/4"));
}

} // namespace toccata
