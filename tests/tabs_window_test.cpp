// Several open scores, and the notation of version 0.7, in the real window.
#include "app/scoreview.h"
#include "window_helpers.h"

#include <QDir>
#include <QFile>
#include <catch2/generators/catch_generators.hpp>

using namespace toccata;

namespace {

QStringList names(const Controller& c)
{
    QStringList out;
    for (const QVariant& tab : c.tabs())
        out.append(tab.toMap()[QStringLiteral("name")].toString() + (tab.toMap()[QStringLiteral("unsaved")].toBool() ? QStringLiteral("*") : QString()));
    return out;
}

QStringList copies(const QTemporaryDir& folder)
{
    return QDir(folder.path() + QStringLiteral("/recovery")).entryList({QStringLiteral("*.toccata")});
}

// The tab with this name, or a part of it.
QQuickItem* tab(QQuickWindow* window, const QString& name, const char* part = nullptr)
{
    QTest::qWait(30);
    QQuickItem* text = itemWithText(window->contentItem(), name);
    REQUIRE(text);
    QQuickItem* tab = text->parentItem();
    REQUIRE(tab->objectName() == QStringLiteral("tab"));
    if (!part)
        return tab;
    for (QQuickItem* child : tab->childItems()) {
        if (child->objectName() == QLatin1String(part))
            return child;
    }
    FAIL("no such part");
    return nullptr;
}

void click(QQuickWindow* window, QQuickItem* item, Qt::MouseButton button = Qt::LeftButton)
{
    QTest::mouseClick(window, button, {}, item->mapToScene({item->width() / 2, item->height() / 2}).toPoint());
}

void newScore(App& app, const char* title)
{
    app.keys.press(Qt::Key_N, Qt::ControlModifier);
    REQUIRE(app.c().page() == Controller::NewScorePage);
    app.keys.type(QString::fromLatin1(title));
    app.keys.press(Qt::Key_Return, Qt::ControlModifier);
    REQUIRE(app.c().page() == Controller::ScorePage);
}

void saveFile(const QString& path, const char* title)
{
    Score score = makeScore({violin()}, 4);
    score.title = title;
    REQUIRE(Documents::save(path, score).isEmpty());
}

} // namespace

TEST_CASE("Several scores are open at once, each with its own history", "[tabs]")
{
    QTemporaryDir folder;
    App app(folder);
    const Controller& c = app.c();
    QQuickWindow* window = app.window.window();
    app.keys.type("i5cd");
    app.keys.press(Qt::Key_Tab, Qt::ControlModifier);
    CHECK(c.messageIsError()); // there is no other
    newScore(app, "Second"); // without a question about the first
    CHECK(names(c) == QStringList{QStringLiteral("Untitled*"), QStringLiteral("Second")});
    CHECK(c.currentTab() == 1);
    CHECK(window->title() == QStringLiteral("Second \u2013 Toccata"));
    app.keys.type("i5efg");
    app.keys.press(Qt::Key_Escape);
    CHECK(app.part().starts_with("E5/4 F5/4 G5/4"));

    app.keys.press(Qt::Key_Tab, Qt::ControlModifier); // round to the first
    CHECK(c.currentTab() == 0);
    CHECK(c.message() == QStringLiteral("Untitled, score 1 of 2"));
    CHECK(c.writing()); // as it was left
    app.keys.type("e");
    CHECK(app.part().starts_with("C5/4 D5/4 E5/4"));
    app.keys.press(Qt::Key_Escape);
    app.keys.press(Qt::Key_Z, Qt::ControlModifier);
    app.keys.press(Qt::Key_Z, Qt::ControlModifier);
    CHECK(app.part().starts_with("C5/4 r/4"));

    app.keys.press(Qt::Key_Backtab, Qt::ControlModifier | Qt::ShiftModifier);
    CHECK(c.currentTab() == 1);
    CHECK_FALSE(c.writing());
    CHECK(app.part().starts_with("E5/4 F5/4 G5/4"));
    // Copy here, paste there.
    app.keys.type("hhhym");
    click(window, tab(window, QStringLiteral("Untitled")));
    CHECK(c.currentTab() == 0);
    app.keys.type("wp"); // the score has the keyboard
    CHECK(app.part().starts_with("C5/4 r/4 r/2 | E5/4 F5/4 G5/4 r/4 | -"));
    save(window, "51-tabs.png");
}

TEST_CASE("Closing scores one by one", "[tabs]")
{
    QTemporaryDir folder;
    const QString file = folder.filePath(QStringLiteral("First.toccata"));
    AppOptions options;
    options.chooseFile = [&](bool) { return file; };
    App app(folder, false, options);
    const Controller& c = app.c();
    QQuickWindow* window = app.window.window();
    app.keys.type("i5c");
    app.keys.press(Qt::Key_Escape);
    newScore(app, "Second");
    newScore(app, "Third");
    app.keys.type("i5d");
    app.keys.press(Qt::Key_Escape);
    CHECK(names(c) == QStringList{QStringLiteral("Untitled*"), QStringLiteral("Second"), QStringLiteral("Third*")});

    click(window, tab(window, QStringLiteral("Second"), "closeTab")); // nothing to save, so it just goes
    CHECK(names(c) == QStringList{QStringLiteral("Untitled*"), QStringLiteral("Third*")});
    CHECK(c.currentTab() == 1);
    CHECK(c.choice().isEmpty());

    click(window, tab(window, QStringLiteral("Untitled")), Qt::MiddleButton); // shows it and asks
    CHECK(c.currentTab() == 0);
    CHECK(c.choice()[QStringLiteral("text")].toString() == QStringLiteral("Save the changes to Untitled?"));
    save(window, "52-close.png");
    app.keys.press(Qt::Key_Tab, Qt::ControlModifier); // the question comes first
    CHECK(c.currentTab() == 0);
    app.keys.press(Qt::Key_Escape);
    CHECK(names(c).size() == 2);
    app.keys.press(Qt::Key_W, Qt::ControlModifier);
    app.keys.type("s");
    CHECK(QFile::exists(file));
    CHECK(names(c) == QStringList{QStringLiteral("Third*")});
    CHECK(app.part().starts_with("D5/4"));

    app.keys.press(Qt::Key_F4, Qt::ControlModifier);
    app.keys.type("d"); // does not save it
    CHECK(names(c).isEmpty());
    CHECK(c.page() == Controller::StartPage);
    CHECK(window->title() == QStringLiteral("Toccata"));
    CHECK(copies(folder).isEmpty());
    CHECK(c.startItems()[2].toMap()[QStringLiteral("title")].toString() == QStringLiteral("First"));
    app.keys.type("1"); // the start screen has the keyboard
    CHECK(names(c) == QStringList{QStringLiteral("First")});
    CHECK(app.part().starts_with("C5/4"));
}

TEST_CASE("A file is open in one tab only", "[tabs]")
{
    QTemporaryDir folder;
    const QString file = folder.filePath(QStringLiteral("Song.toccata"));
    REQUIRE(QDir(folder.path()).mkdir(QStringLiteral("Old")));
    const QString old = folder.filePath(QStringLiteral("Old/Song.toccata"));
    saveFile(file, "New song");
    saveFile(old, "Old song");
    QString chosen = file;
    AppOptions options;
    options.chooseFile = [&](bool) { return chosen; };
    App app(folder, false, options);
    const Controller& c = app.c();
    app.keys.press(Qt::Key_O, Qt::ControlModifier);
    CHECK(names(c) == QStringList{QStringLiteral("Untitled"), QStringLiteral("Song")});
    chosen = old;
    app.keys.press(Qt::Key_O, Qt::ControlModifier);
    // The same name twice: the folder tells them apart.
    CHECK(names(c)[1] == QStringLiteral("Song (%1)").arg(QDir(folder.path()).dirName()));
    CHECK(names(c)[2] == QStringLiteral("Song (Old)"));
    CHECK(c.currentTab() == 2);
    save(app.window.window(), "53-same-name.png");

    chosen = folder.filePath(QStringLiteral("Old/../Song.toccata")); // open already, and written in another way
    app.keys.press(Qt::Key_O, Qt::ControlModifier);
    CHECK(c.tabs().size() == 3);
    CHECK(c.currentTab() == 1);

    app.keys.type("i5c");
    app.keys.press(Qt::Key_Escape);
    chosen = old;
    app.keys.press(Qt::Key_S, Qt::ControlModifier | Qt::ShiftModifier); // would give two tabs one file
    CHECK(c.messageIsError());
    CHECK(c.hasUnsavedChanges());
    Score score;
    REQUIRE(Documents::load(old, score).isEmpty());
    CHECK(score.title == "Old song");
    CHECK(describeStaff(score, 0) == "- | - | - | -");
}

TEST_CASE("Leaving the app asks about each unsaved score", "[tabs]")
{
    QTemporaryDir folder;
    QString chosen;
    AppOptions options;
    options.chooseFile = [&](bool) { return chosen; };
    App app(folder, false, options);
    const Controller& c = app.c();
    QQuickWindow* window = app.window.window();
    app.keys.type("i5c");
    newScore(app, "Second");
    newScore(app, "Third");
    app.keys.type("i5d");
    const auto question = [&] { return c.choice()[QStringLiteral("text")].toString(); };

    window->close();
    CHECK(question() == QStringLiteral("Save the changes to Third?")); // the one that is shown
    app.keys.type("d");
    CHECK(question() == QStringLiteral("Save the changes to Untitled?"));
    CHECK(c.currentTab() == 0);
    app.keys.press(Qt::Key_Escape); // stops all of it: the first answer must not have thrown anything away
    CHECK(window->isVisible());
    CHECK(names(c) == QStringList{QStringLiteral("Untitled*"), QStringLiteral("Second"), QStringLiteral("Third*")});
    CHECK(copies(folder).size() == 2);

    chosen = folder.filePath(QStringLiteral("Saved.toccata"));
    window->close();
    app.keys.type("s");
    CHECK(QFile::exists(chosen));
    CHECK(question() == QStringLiteral("Save the changes to Third?"));
    CHECK(window->isVisible());
    app.keys.type("d");
    CHECK_FALSE(window->isVisible());
    CHECK(copies(folder).isEmpty());
}

TEST_CASE("After a crash every open score comes back", "[tabs]")
{
    QTemporaryDir folder;
    const QString file = folder.filePath(QStringLiteral("Known.toccata"));
    saveFile(file, "Known");
    {
        // Copies whose app is gone.
        const Documents documents(folder.path());
        for (const char* title : {"One", "Two", "Three"}) {
            Score score = makeScore({violin()}, 4);
            score.title = title;
            REQUIRE(documents.newCopy()->write(score, title[0] == 'O' ? QString() : file).isEmpty());
            QTest::qWait(20); // the order is by time
        }
    }
    App app(folder, true);
    const Controller& c = app.c();
    CHECK(c.startItems()[0].toMap()[QStringLiteral("title")].toString() == QStringLiteral("Recover all 3 scores"));
    CHECK(c.startItems()[1].toMap()[QStringLiteral("title")].toString() == QStringLiteral("Recover Three"));
    save(app.window.window(), "54-recover.png");
    app.keys.press(Qt::Key_Delete); // not for all of them at once
    CHECK(c.choice().isEmpty());
    app.keys.enter();
    // The newest copy of a file keeps its name.
    CHECK(names(c) == QStringList{QStringLiteral("Known*"), QStringLiteral("Two*"), QStringLiteral("One*")});
    CHECK(c.currentTab() == 0);
    CHECK(c.editor().score().title == "Three");
    CHECK(copies(folder).size() == 3); // this session's own
    CHECK(Documents(folder.path()).recovered().isEmpty()); // and not offered to another window
}

TEST_CASE("Many tabs, and where each score was", "[tabs]")
{
    QTemporaryDir folder;
    App app(folder);
    const Controller& c = app.c();
    QQuickWindow* window = app.window.window();
    auto* view = window->findChild<ScoreView*>();
    REQUIRE(view);
    // In a narrower window the bar at the bottom has more lines, and their number changes along the way.
    window->resize(GENERATE(820, 1200), 800);
    QTest::qWait(60);
    for (int i = 0; i < 6; ++i)
        app.keys.press(Qt::Key_Equal, Qt::ControlModifier);
    app.keys.type("g");
    app.answer("8");
    view->scrollTo(view->scroll() + QPointF(0, 40)); // not where the app would go by itself
    app.keys.press(Qt::Key_Escape); // only what the user sees is remembered
    const QPointF place = view->scroll();
    CHECK(place.y() > 40);
    for (int i = 1; i <= 15; ++i)
        newScore(app, i % 2 ? "Quite-a-long-title-for-a-score" : "B");
    CHECK(c.tabs().size() == 16);
    QTest::qWait(60);
    QQuickItem* last = tab(window, QStringLiteral("Quite-a-long-title-for-a-score"));
    const QRectF where = last->mapRectToScene(last->boundingRect());
    CHECK(where.right() <= window->width()); // it scrolled into view
    CHECK(where.left() >= 0);
    save(window, "55-many.png");
    app.keys.press(Qt::Key_Tab, Qt::ControlModifier);
    CHECK(c.currentTab() == 0);
    QTest::qWait(60);
    CHECK(view->scroll().x() == place.x());
    CHECK(view->scroll().y() == place.y());
    QQuickItem* first = tab(window, QStringLiteral("Untitled"));
    CHECK(first->mapToScene({0, 0}).x() >= 0);
    const auto* item = window->activeFocusItem();
    REQUIRE(item);
    CHECK(item->inherits("toccata::ScoreView"));
    window->resize(640, 420);
    QTest::qWait(60);
    save(window, "56-narrow.png");
}

TEST_CASE("Repeats, clefs and grace notes in the window", "[tabs]")
{
    QTemporaryDir folder;
    AppOptions options;
    options.ownTitleBar = true;
    App app(folder, false, options);
    QQuickWindow* window = app.window.window();
    app.keys.press(Qt::Key_T, Qt::ControlModifier);
    app.answer("Etude");
    app.keys.type("i4defg5a4fg6a 5bagf 5defg 6af 5gfed 7d");
    app.keys.press(Qt::Key_Escape);
    // A pickup bar with two eighth notes.
    app.keys.type("/p");
    app.answer("1");
    app.keys.type("i4ga");
    app.keys.press(Qt::Key_Escape);
    app.keys.type("w/["); // the repeat starts after it
    app.keys.type("w;g");
    app.answer("D E");
    app.keys.type("l;wl;nw/1");
    app.keys.type(";g");
    app.answer("F#");
    app.keys.type("w/2/s ;p l;o wj/bw/ak /u/fw/c w/o");
    newScore(app, "Duet");
    app.keys.press(Qt::Key_Tab, Qt::ControlModifier);
    app.keys.type("g");
    app.answer("1");
    QTest::qWait(100);
    save(window, "50-notation.png");
    CHECK(problemsIn(app.c().editor().score()) == "");
}
