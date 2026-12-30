#include "app/scoreview.h"
#include "files/musicxml.h"
#include "window_helpers.h"

#include <QFile>

using namespace toccata;

namespace {

QByteArray contentOf(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
int pagesOf(const QByteArray& pdf) { return int(pdf.count("/Type /Page\n")); }
QString valueOf(App& app, const char* id)
{
    QQuickItem* found = app.window.window()->contentItem()->findChild<QQuickItem*>(QStringLiteral("print-") + QLatin1String(id));
    if (found)
        return found->property("text").toString();
    for (const QVariant& row : app.window.controller().property("printing").value<PrintScreen*>()->rows()) {
        if (row.toMap().value(QStringLiteral("id")) == QLatin1String(id))
            return row.toMap().value(QStringLiteral("value")).toString();
    }
    return {};
}

} // namespace

TEST_CASE("Printing and PDF files by keyboard alone", "[exchange]")
{
    QTemporaryDir folder;
    QDir().mkpath(folder.filePath(QStringLiteral("parts")));
    QString wanted = folder.filePath(QStringLiteral("Song.pdf"));
    AppOptions options;
    options.chooseFile = [&](bool) { return wanted; };
    options.printToFile = folder.filePath(QStringLiteral("printed.pdf"));
    App app(folder, false, options);
    QQuickWindow* window = app.window.window();

    app.keys.press(Qt::Key_T, Qt::ControlModifier);
    app.answer("Evening Song");
    app.keys.press(Qt::Key_T, Qt::ControlModifier | Qt::ShiftModifier);
    app.answer("A. Composer");
    CHECK(app.c().editor().score().title == "Evening Song");
    CHECK(app.c().editor().score().composer == "A. Composer");
    for (const char* name : {"clar", "piano"}) {
        app.keys.press(Qt::Key_I, Qt::ControlModifier);
        app.answer(name);
    }
    app.keys.type("g");
    app.answer("violin");
    app.keys.type("i5cdef4gabagfed");
    app.keys.press(Qt::Key_Escape);
    app.keys.press(Qt::Key_A, Qt::ControlModifier);
    app.keys.type("rrr");
    app.keys.press(Qt::Key_Escape);
    app.keys.type("g");
    app.answer("clarinet");
    app.keys.type("i7c");
    app.keys.press(Qt::Key_Escape);

    app.keys.press(Qt::Key_P, Qt::ControlModifier);
    REQUIRE(app.c().overlay() == Controller::PrintOverlay);
    QTest::qWait(50);
    save(window, "30-print.png");
    CHECK(valueOf(app, "what") == "Full score");

    app.keys.type("s");
    const QByteArray full = contentOf(wanted);
    CHECK(full.startsWith("%PDF"));
    CHECK(pagesOf(full) >= 1);
    CHECK(app.c().message() == "Saved Song.pdf.");

    // Paper, orientation and staff size.
    app.keys.press(Qt::Key_Down);
    const QString paper = valueOf(app, "paper");
    app.keys.press(Qt::Key_Right);
    CHECK(valueOf(app, "paper") != paper);
    app.keys.press(Qt::Key_Left);
    CHECK(valueOf(app, "paper") == paper);
    app.keys.press(Qt::Key_Down);
    app.keys.press(Qt::Key_Right);
    CHECK(valueOf(app, "orientation") == "Landscape");
    QTest::qWait(50);
    save(window, "31-print-landscape.png");
    app.keys.press(Qt::Key_Right);
    app.keys.press(Qt::Key_Down);
    app.keys.press(Qt::Key_Right);
    CHECK(valueOf(app, "staff").startsWith("6"));
    app.keys.press(Qt::Key_Left);

    // All parts go to a folder, and the second time the app asks first.
    app.keys.press(Qt::Key_Up);
    app.keys.press(Qt::Key_Up);
    app.keys.press(Qt::Key_Up);
    app.keys.press(Qt::Key_Right);
    CHECK(valueOf(app, "what") == "All parts");
    app.keys.press(Qt::Key_PageDown);
    app.keys.press(Qt::Key_PageDown);
    QTest::qWait(50);
    save(window, "32-print-parts.png");
    wanted = folder.filePath(QStringLiteral("parts"));
    app.keys.type("s");
    const QStringList names = QDir(wanted).entryList(QDir::Files);
    CHECK(names.size() == 4);
    CHECK(names.contains(QStringLiteral("Evening Song - Violin.pdf")));
    CHECK(names.contains(QStringLiteral("Evening Song - Clarinet in B\u266D.pdf")));
    app.keys.type("s");
    CHECK(app.c().choice().value(QStringLiteral("text")).toString().startsWith("4 of these files"));
    app.keys.press(Qt::Key_Escape);
    CHECK(app.c().choice().isEmpty());
    REQUIRE(app.c().overlay() == Controller::PrintOverlay);
    CHECK(valueOf(app, "what") == "All parts");
    app.keys.type("s");
    app.keys.type("r");
    CHECK(app.c().message().startsWith("Saved 4 parts"));

    // One part.
    app.keys.press(Qt::Key_Right);
    CHECK(valueOf(app, "what") == "Violin");
    wanted = folder.filePath(QStringLiteral("One.pdf"));
    app.keys.type("s");
    CHECK(contentOf(wanted).startsWith("%PDF"));

    // To the printer. Windows has one that makes files, so that the real path is tried there.
    app.keys.type("p");
    INFO(app.c().message().toStdString());
    CHECK(app.c().message().startsWith("Sent to"));
    // Windows finishes the file in the background.
    CHECK(QTest::qWaitFor([&] { return contentOf(options.printToFile).size() > 1000; }, 20000));
    if (const QString pictures = qEnvironmentVariable("TOCCATA_SCREENSHOTS"); !pictures.isEmpty()) {
        QFile::remove(pictures + QStringLiteral("/printed.pdf"));
        QFile::copy(options.printToFile, pictures + QStringLiteral("/printed.pdf"));
    }

    app.keys.press(Qt::Key_Escape);
    CHECK(app.c().overlay() == Controller::NoOverlay);
    app.keys.type("g");
    app.answer("1"); // the score has the keyboard again
}

TEST_CASE("Printing with the mouse", "[exchange]")
{
    QTemporaryDir folder;
    AppOptions options;
    const QString wanted = folder.filePath(QStringLiteral("Mouse.pdf"));
    options.chooseFile = [&](bool) { return wanted; };
    App app(folder, false, options);
    app.keys.press(Qt::Key_P, Qt::ControlModifier);
    REQUIRE(app.c().overlay() == Controller::PrintOverlay);
    CHECK(valueOf(app, "copies") == "1");
    QTest::qWait(30);
    click(app.window.window(), QStringLiteral("\u2192")); // the last one: copies
    CHECK(valueOf(app, "copies") == "2");
    click(app.window.window(), QStringLiteral("Save as PDF\u2026 (S)"));
    CHECK(contentOf(wanted).startsWith("%PDF"));
    click(app.window.window(), QStringLiteral("Close (Esc)"));
    CHECK(app.c().overlay() == Controller::NoOverlay);
}

TEST_CASE("MusicXML out and in by keyboard alone", "[exchange]")
{
    QTemporaryDir folder;
    QString wanted = folder.filePath(QStringLiteral("Out.musicxml"));
    AppOptions options;
    options.chooseFile = [&](bool) { return wanted; };
    App app(folder, false, options);
    app.keys.type("i5cdef");
    app.keys.press(Qt::Key_Escape);
    const std::string part = app.part();
    app.keys.press(Qt::Key_E, Qt::ControlModifier | Qt::ShiftModifier);
    CHECK(app.c().message() == "Exported to Out.musicxml.");
    REQUIRE(contentOf(wanted).contains("<score-partwise"));

    app.keys.type("p"); // a change, so opening asks to save
    app.keys.press(Qt::Key_A, Qt::ControlModifier);
    app.keys.press(Qt::Key_Delete);
    app.keys.press(Qt::Key_O, Qt::ControlModifier);
    app.keys.type("d");
    CHECK(app.part() == part);
    CHECK(app.c().hasUnsavedChanges());
    CHECK(app.c().message().startsWith("Imported Out.musicxml."));

    // Saving asks for a name, so that the imported file stays as it is.
    const QByteArray before = contentOf(wanted);
    const QString imported = wanted;
    wanted = folder.filePath(QStringLiteral("Out.toccata"));
    app.keys.press(Qt::Key_S, Qt::ControlModifier);
    CHECK_FALSE(app.c().hasUnsavedChanges());
    CHECK(contentOf(imported) == before);

    // What could not be taken over is told.
    QByteArray other = before;
    other.replace("<type>quarter</type>", "<type>quarter</type><notations><ornaments><trill-mark/></ornaments></notations>");
    QFile file(folder.filePath(QStringLiteral("Other.xml")));
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write(other);
    file.close();
    wanted = file.fileName();
    app.keys.press(Qt::Key_O, Qt::ControlModifier);
    CHECK(app.c().choice().value(QStringLiteral("text")).toString().contains("ornaments"));
    QTest::qWait(50);
    save(app.window.window(), "33-imported.png");
    app.keys.enter();
    CHECK(app.c().choice().isEmpty());

    // A damaged file leaves the open score alone.
    REQUIRE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write("<score-partwise>");
    file.close();
    app.keys.press(Qt::Key_O, Qt::ControlModifier);
    app.keys.type("d");
    CHECK(app.c().messageIsError());
    CHECK(app.part() == part);
}

TEST_CASE("The cheat sheet leads to the page for changing keys", "[exchange]")
{
    QTemporaryDir folder;
    App app(folder);
    app.keys.press(Qt::Key_F1);
    app.keys.type("zoom"); // so that only the button has this text
    click(app.window.window(), QStringLiteral("Change keys"));
    CHECK(app.c().overlay() == Controller::KeysOverlay);
}
