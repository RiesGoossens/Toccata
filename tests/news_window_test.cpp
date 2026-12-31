// What's new, after an update and from the menu.
#include "app/news.h"
#include "window_helpers.h"

#include <QSettings>

using namespace toccata;

namespace {

const QString changes = QStringLiteral("# What's new\n\nAn introduction.\n\n## 2.0.0: Third\n\n**New**\n- **Bold** and `Ctrl+K`.\n\n"
                                       "## 1.10.0\n\nOnly words.\n\n## 1.9.0: First\n\n**Fixed**\n- A fault.\n");

QStringList versions(const QVariantList& news)
{
    QStringList out;
    for (const QVariant& version : news)
        out.append(version.toMap()[QStringLiteral("version")].toString());
    return out;
}

void remember(const QTemporaryDir& folder, const char* version)
{
    QSettings(folder.filePath(QStringLiteral("settings.ini")), QSettings::IniFormat).setValue(QStringLiteral("version"), QLatin1String(version));
}

} // namespace

TEST_CASE("The list of changes, by version", "[news]")
{
    const QVariantList all = newsAfter(changes, {});
    CHECK(versions(all) == QStringList{"2.0.0", "1.10.0", "1.9.0"});
    CHECK(versions(newsAfter(changes, QVersionNumber(1, 9, 0))) == QStringList{"2.0.0", "1.10.0"});
    CHECK(newsAfter(changes, QVersionNumber(2, 0, 0)).isEmpty());
    const QVariantMap first = all[0].toMap();
    CHECK(first[QStringLiteral("title")] == QStringLiteral("Third"));
    const QVariantList lines = first[QStringLiteral("lines")].toList();
    REQUIRE(lines.size() == 2);
    CHECK(lines[0].toMap()[QStringLiteral("kind")] == QStringLiteral("heading"));
    CHECK(lines[0].toMap()[QStringLiteral("text")] == QStringLiteral("New"));
    CHECK(lines[1].toMap()[QStringLiteral("kind")] == QStringLiteral("point"));
    CHECK(lines[1].toMap()[QStringLiteral("text")] == QStringLiteral("**Bold** and `Ctrl+K`."));

    // The real list starts with this version.
    CHECK(versions(newsAfter(listOfChanges(), {})).value(0) == QStringLiteral(TOCCATA_VERSION));
}

TEST_CASE("News comes once after an update, and not after a first install", "[news]")
{
    QTemporaryDir folder;
    CHECK(newsOnStart(folder.path(), "1.9.0", changes).isEmpty()); // new here
    CHECK(newsOnStart(folder.path(), "1.9.0", changes).isEmpty());
    CHECK(versions(newsOnStart(folder.path(), "2.0.0", changes)) == QStringList{"2.0.0", "1.10.0"});
    CHECK(newsOnStart(folder.path(), "2.0.0", changes).isEmpty());
    CHECK(newsOnStart(folder.path(), "1.9.0", changes).isEmpty()); // back to an older one

    // Versions before 1.0 did not say which they were.
    QTemporaryDir old;
    QSettings(old.filePath(QStringLiteral("recent.ini")), QSettings::IniFormat).setValue(QStringLiteral("files"), QStringList{"a"});
    CHECK(versions(newsOnStart(old.path(), "2.0.0", changes)) == QStringList{"2.0.0"});
    CHECK(newsOnStart(old.path(), "2.0.0", changes).isEmpty());
}

TEST_CASE("The news window by keyboard", "[news]")
{
    QTemporaryDir folder;
    remember(folder, "0.7.0");
    AppOptions options;
    options.tellNews = true;
    {
        App app(folder, true, options);
        QQuickWindow* window = app.window.window();
        REQUIRE(app.c().overlay() == Controller::NewsOverlay);
        CHECK(app.c().newsAfterUpdate());
        CHECK(versions(app.c().news()).last() == QStringLiteral("0.8.0"));
        QTest::qWait(100);
        CHECK(front(window)->title() == QStringLiteral("What’s new"));
        save(window, "80-news.png");
        auto* sheet = front(window)->findChild<QQuickItem*>(QStringLiteral("news"));
        REQUIRE(sheet);
        app.keys.press(Qt::Key_End);
        CHECK(sheet->property("contentY").toReal() > 0);
        app.keys.press(Qt::Key_Home);
        CHECK(sheet->property("contentY").toReal() == 0);
        app.keys.press(Qt::Key_Escape);
        CHECK(app.c().overlay() == Controller::NoOverlay);
        app.keys.type("n"); // the start screen has the keyboard again
        CHECK(app.c().page() == Controller::NewScorePage);
    }
    App app(folder, false, options);
    QQuickWindow* window = app.window.window();
    CHECK(app.c().overlay() == Controller::NoOverlay);
    app.keys.press(Qt::Key_K, Qt::ControlModifier);
    app.keys.type("whats");
    app.keys.enter();
    REQUIRE(app.c().overlay() == Controller::NewsOverlay);
    CHECK_FALSE(app.c().newsAfterUpdate());
    CHECK(versions(app.c().news()).last() == QStringLiteral("0.1.0"));
    app.keys.enter();
    CHECK(app.c().overlay() == Controller::NoOverlay);
    app.window.controller().viewPointer()->setTheme(Appearance::Dark);
    app.window.controller().viewPointer()->setSize(150);
    chooseMenu(window, {"&Help", "What’s new in Toccata"});
    REQUIRE(app.c().overlay() == Controller::NewsOverlay);
    QTest::qWait(100);
    save(window, "81-news-dark-large.png");
    click(window, QStringLiteral("Close"));
    CHECK(app.c().overlay() == Controller::NoOverlay);
}
