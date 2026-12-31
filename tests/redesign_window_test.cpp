#include "app/scoreview.h"
#include "window_helpers.h"

#include <QGuiApplication>
#include <QImage>
#include <QScreen>
#include <QSettings>
#include <algorithm>
#include <functional>

#ifdef Q_OS_WIN
#include <thread>
#include <windows.h>
#endif

using namespace toccata;

namespace {

// Alt alone, pressed and let go.
void tapAlt(QQuickWindow* window)
{
    QTest::keyPress(window, Qt::Key_Alt);
    QTest::keyRelease(window, Qt::Key_Alt);
    QTest::qWait(60);
}

bool shows(QQuickWindow* window, const char* text) { return itemWithText(window->contentItem(), QString::fromLatin1(text)) != nullptr; }

QQuickWindow* keypadOf(App& app)
{
    auto* pad = app.window.window()->findChild<QQuickWindow*>(QStringLiteral("keypad"));
    REQUIRE(pad);
    return pad;
}

ScoreView* scoreOf(App& app)
{
    auto* view = app.window.window()->findChild<ScoreView*>();
    REQUIRE(view);
    return view;
}

// A song for the pictures.
void writeSong(App& app)
{
    app.keys.press(Qt::Key_T, Qt::ControlModifier);
    app.answer("Etude");
    app.keys.press(Qt::Key_T, Qt::ControlModifier | Qt::ShiftModifier);
    app.answer("Me");
    app.keys.type("i5defg7a5gfed");
    app.keys.press(Qt::Key_Escape);
}

} // namespace

TEST_CASE("The menu bar works by keyboard alone", "[redesign]")
{
    QTemporaryDir folder;
    App app(folder);
    QQuickWindow* window = app.window.window();
    writeSong(app);

    app.keys.press(Qt::Key_V, Qt::AltModifier);
    QTest::qWait(60);
    save(window, "30-menu.png");
    REQUIRE(shows(window, "Theme"));
    // Down past zooming to "Theme", into its menu, and down to "Dark".
    for (int i = 0; i < 3; ++i) // the first item is chosen already
        app.keys.press(Qt::Key_Down);
    app.keys.press(Qt::Key_Right);
    QTest::qWait(60);
    REQUIRE(shows(window, "Dark"));
    save(window, "31-submenu.png");
    app.keys.press(Qt::Key_Down);
    app.keys.enter();
    QTest::qWait(60);
    CHECK(app.c().view().dark());
    CHECK_FALSE(shows(window, "Dark"));

    // The score has the keyboard again.
    const std::string before = app.part();
    app.keys.type("i5c");
    CHECK(app.part() != before);
    app.keys.press(Qt::Key_Escape);

    // Alt alone and F10 open it, and Esc closes it.
    tapAlt(window);
    CHECK(shows(window, "New score"));
    tapAlt(window); // and closes it
    CHECK_FALSE(shows(window, "New score"));
    tapAlt(window);
    app.keys.press(Qt::Key_Right);
    QTest::qWait(60);
    CHECK(shows(window, "Select everything"));
    CHECK_FALSE(shows(window, "New score"));
    app.keys.press(Qt::Key_Escape);
    QTest::qWait(60);
    CHECK_FALSE(shows(window, "Select everything"));
    // Up from the first item goes to the last, and down from there to the first.
    tapAlt(window);
    app.keys.press(Qt::Key_Up);
    QTest::qWait(60);
    REQUIRE(shows(window, "New score"));
    CHECK(itemWithText(window->contentItem(), QStringLiteral("Print or save as PDF"))->property("highlighted").toBool());
    app.keys.press(Qt::Key_Down);
    CHECK(itemWithText(window->contentItem(), QStringLiteral("New score"))->property("highlighted").toBool());
    app.keys.press(Qt::Key_Escape);
    QTest::qWait(60);
    app.keys.press(Qt::Key_F10);
    QTest::qWait(60);
    CHECK(shows(window, "New score"));
    app.keys.press(Qt::Key_Escape);
    QTest::qWait(60);

    // Alt as part of another key does not.
    QTest::keyPress(window, Qt::Key_Alt, Qt::AltModifier);
    app.keys.press(Qt::Key_Down, Qt::AltModifier);
    QTest::keyRelease(window, Qt::Key_Alt);
    QTest::qWait(60);
    CHECK(app.c().editor().doc.staff == 1);
    CHECK_FALSE(shows(window, "New score"));
    app.keys.press(Qt::Key_2, Qt::AltModifier);
    CHECK(app.c().editor().doc.voice == 1);
}

TEST_CASE("A key of the user's own goes before a menu's letter", "[redesign]")
{
    QTemporaryDir folder;
    App app(folder);
    QQuickWindow* window = app.window.window();
    app.keys.press(Qt::Key_F1, Qt::ControlModifier);
    app.keys.type("concert");
    app.keys.enter(); // its key
    REQUIRE(app.window.controller().keys()->capturing());
    app.keys.press(Qt::Key_F, Qt::AltModifier);
    INFO(app.window.controller().keys()->property("captureKeys").toString().toStdString());
    INFO(app.window.controller().keys()->property("captureMessage").toString().toStdString());
    app.keys.enter();
    CHECK_FALSE(app.window.controller().keys()->capturing());
    INFO(app.c().message().toStdString());
    app.keys.press(Qt::Key_Escape);
    REQUIRE(app.c().overlay() == Controller::NoOverlay);
    app.keys.press(Qt::Key_F, Qt::AltModifier);
    QTest::qWait(60);
    CHECK(app.c().editor().score().concertPitch);
    CHECK_FALSE(shows(window, "New score"));
}

TEST_CASE("Every item of the menus names its action, and can be reached", "[redesign]")
{
    QTemporaryDir folder;
    App app(folder);
    QStringList titles;
    const std::function<void(const QVariantList&)> walk = [&](const QVariantList& items) {
        for (const QVariant& value : items) {
            const QVariantMap item = value.toMap();
            if (item.contains(QStringLiteral("place"))) {
                const QVariantMap info = app.c().menuItem(item[QStringLiteral("place")].toInt());
                CHECK_FALSE(info[QStringLiteral("title")].toString().isEmpty());
                CHECK(info[QStringLiteral("action")].toInt() >= 0);
                titles.append(info[QStringLiteral("title")].toString());
            }
            walk(item[QStringLiteral("items")].toList());
        }
    };
    walk(app.c().menus());
    CHECK(titles.size() > 60);
    app.keys.type("i"); // in write mode they stand for that mode's actions
    walk(app.c().menus());
}

TEST_CASE("The toolbars work with the mouse and leave the keyboard to the score", "[redesign]")
{
    QTemporaryDir folder;
    App app(folder);
    QQuickWindow* window = app.window.window();
    const auto button = [&](const char* title) {
        QTest::qWait(30);
        const std::function<QQuickItem*(QQuickItem*)> find = [&](QQuickItem* item) -> QQuickItem* {
            if (item->isVisible() && item->property("entry").toMap()[QStringLiteral("title")] == QLatin1String(title))
                return item;
            for (QQuickItem* child : item->childItems()) {
                if (QQuickItem* found = find(child))
                    return found;
            }
            return nullptr;
        };
        INFO(title);
        QQuickItem* item = find(window->contentItem());
        REQUIRE(item);
        QTest::mouseClick(window, Qt::LeftButton, {}, item->mapToScene({item->width() / 2, item->height() / 2}).toPoint());
        CHECK(window->activeFocusItem() == scoreOf(app));
    };
    button("Write mode");
    CHECK(app.c().writing());
    button("Half note");
    app.keys.type("c");
    button("Write a rest");
    CHECK(app.part().starts_with("C5/2 r/2"));
    save(window, "32-write.png");
    button("Undo");
    CHECK(app.c().editor().canRedo());
    app.keys.type("d");
    app.keys.press(Qt::Key_Escape);
    app.keys.type("ww");
    CHECK(app.c().editor().doc.cursor.bar > 0);
    button("Go to the start");
    CHECK(app.c().editor().doc.cursor == Moment{0, 0});
    app.keys.type("w");
    app.keys.press(Qt::Key_Home, Qt::ControlModifier);
    CHECK(app.c().editor().doc.cursor == Moment{0, 0});
    button("Play or stop");
    CHECK(app.c().playing());
    button("Go to the start"); // goes on from there
    CHECK(app.c().playing());
    button("Play or stop");
    CHECK_FALSE(app.c().playing());
    click(window, QStringLiteral("100%"));
    QTest::qWait(60);
    click(window, QStringLiteral("Zoom in"));
    CHECK(app.c().view().zoom() == 1.1);
    QQuickItem* search = nullptr; // a narrow window shows only its icon and key
    const std::function<void(QQuickItem*)> look = [&](QQuickItem* item) {
        if (item->objectName() == QLatin1String("searchButton"))
            search = item;
        for (QQuickItem* child : item->childItems())
            look(child);
    };
    look(window->contentItem());
    REQUIRE(search);
    QTest::mouseClick(window, Qt::LeftButton, {}, search->mapToScene({search->width() / 2, search->height() / 2}).toPoint());
    CHECK(app.c().overlay() == Controller::PaletteOverlay);
}

TEST_CASE("The bottom of the window tells what your keys did, and the next keys show above", "[redesign]")
{
    QTemporaryDir folder;
    App app(folder);
    QQuickWindow* window = app.window.window();
    writeSong(app);
    auto* guide = window->findChild<QQuickItem*>(QStringLiteral("guide"));
    REQUIRE(guide);
    QTest::qWait(300);
    CHECK_FALSE(guide->isVisible());
    CHECK_FALSE(shows(window, "Transpose")); // no list of keys

    // Whoever knows the keys does not see the card.
    app.keys.type(";");
    QTest::qWait(30);
    CHECK_FALSE(guide->isVisible());
    CHECK(shows(window, "Markings"));
    app.keys.type("f");
    QTest::qWait(300);
    CHECK_FALSE(guide->isVisible());

    // It stays away from the note, at the top of the page as well as further down.
    const auto awayFromCursor = [&] {
        const ScoreView* view = scoreOf(app);
        const QRectF card = guide->mapRectToScene(guide->boundingRect());
        const QRectF cursor = view->mapRectToScene(view->cursorArea());
        UNSCOPED_INFO("card " << card.y() << " to " << card.bottom() << ", cursor " << cursor.y() << " to " << cursor.bottom());
        return !card.intersects(cursor);
    };
    app.keys.type(";");
    REQUIRE(QTest::qWaitFor([&] { return guide->isVisible(); }));
    CHECK(shows(window, "Staccato"));
    CHECK(awayFromCursor());
    save(window, "60-markings.png");
    app.keys.press(Qt::Key_Escape);
    CHECK_FALSE(guide->isVisible());
    app.keys.type("d");
    REQUIRE(QTest::qWaitFor([&] { return guide->isVisible(); }));
    CHECK(awayFromCursor());
    save(window, "61-delete.png");
    app.keys.press(Qt::Key_Escape);
    app.keys.type("i4");
    QTest::qWait(200);
    save(window, "62-write.png");
    app.window.controller().viewPointer()->setTheme(Appearance::Dark);
    app.keys.type("/");
    REQUIRE(QTest::qWaitFor([&] { return guide->isVisible(); }));
    CHECK(awayFromCursor());
    save(window, "63-repeats-dark.png");
    app.keys.press(Qt::Key_Escape);

    // In a small window it has less room, and its keys scroll.
    window->resize(800, 600);
    QTest::qWait(60);
    app.keys.type(";");
    REQUIRE(QTest::qWaitFor([&] { return guide->isVisible(); }));
    CHECK(awayFromCursor());
    save(window, "65-markings-small.png");
    app.keys.press(Qt::Key_Escape);
    window->resize(1200, 800);
    QTest::qWait(60);

    // Without the keys on the buttons, the toolbars are lower.
    const double height = scoreOf(app)->height();
    app.window.controller().viewPointer()->setButtonKeys(false);
    app.window.controller().viewPointer()->setTheme(Appearance::Light);
    QTest::qWait(60);
    CHECK(scoreOf(app)->height() > height);
    save(window, "64-no-keys.png");
}

TEST_CASE("The text on a key is in its middle", "[redesign]")
{
#ifdef Q_OS_WIN
    if (QGuiApplication::platformName() != QLatin1String("windows"))
        SKIP("without a real display there are no fonts on Windows, only empty boxes");
#endif
    QTemporaryDir folder;
    App app(folder);
    QQuickWindow* window = app.window.window();
    app.keys.press(Qt::Key_F1);
    QTest::qWait(100);
    QQuickWindow* sheet = front(window);
    REQUIRE(sheet != window);
    QImage picture = sheet->grabWindow();
    const double scale = picture.width() / double(sheet->width());
    int measured = 0;
    const std::function<void(QQuickItem*)> measure = [&](QQuickItem* item) {
        const QString text = item->property("text").toString();
        // Capitals and digits only: others are higher, lower or not as wide on both sides.
        static const QString even = QStringLiteral("HIMNTUVWXY");
        if (item->isVisible() && QByteArray(item->metaObject()->className()).startsWith("KeyCap") && text.size() == 1 && even.contains(text)) {
            const QRectF at = item->mapRectToScene(item->boundingRect());
            if (at.top() > 100 && at.bottom() < sheet->height() - 40) {
                const QRect box = QRectF(at.topLeft() * scale, at.size() * scale).toRect().adjusted(3, 3, -3, -3);
                QRect ink;
                for (int y = box.top(); y <= box.bottom(); ++y) {
                    for (int x = box.left(); x <= box.right(); ++x) {
                        if (picture.pixelColor(x, y).lightness() < 140)
                            ink |= QRect(x, y, 1, 1);
                    }
                }
                INFO(text.toStdString() << " " << ink.left() - box.left() << " " << box.right() - ink.right() << " " << ink.top() - box.top() << " " << box.bottom() - ink.bottom());
                CHECK(std::abs((ink.left() - box.left()) - (box.right() - ink.right())) <= 1);
                CHECK(std::abs((ink.top() - box.top()) - (box.bottom() - ink.bottom())) <= 1);
                ++measured;
            }
        }
        for (QQuickItem* child : item->childItems())
            measure(child);
    };
    for (int i = 0; i < 4; ++i) {
        measure(sheet->contentItem());
        app.keys.press(Qt::Key_PageDown);
        QTest::qWait(30);
        picture = sheet->grabWindow();
    }
    CHECK(measured > 3);
}

TEST_CASE("The Keypad floats, remembers its place and never takes the keyboard", "[redesign]")
{
    QTemporaryDir folder;
    QPoint left;
    {
        App app(folder);
        QQuickWindow* window = app.window.window();
        window->resize(760, 700); // the screen in the tests is small
        QQuickWindow* pad = keypadOf(app);
        CHECK_FALSE(pad->isVisible());
        app.keys.press(Qt::Key_F2);
        REQUIRE(pad->isVisible());
        CHECK(pad->flags().testFlag(Qt::WindowDoesNotAcceptFocus));
        CHECK(QGuiApplication::focusWindow() == window);
        app.keys.type("i6c");
        CHECK(app.part().starts_with("C5/2"));

        // Dragged by its title bar.
        QTest::qWait(400);
        pad->setPosition(pad->position() - QPoint(40, 30));
        CHECK(QTest::qWaitFor([&] { return app.c().view().keypadPlace() == pad->position(); }));
        left = pad->position();
        app.keys.type("d"); // still in the score
        CHECK(app.part().starts_with("C5/2 D5/2"));

        // It steps aside for a page over the score.
        app.keys.press(Qt::Key_F1);
        CHECK_FALSE(pad->isVisible());
        app.keys.press(Qt::Key_Escape);
        CHECK(pad->isVisible());
    }
    {
        App app(folder);
        app.window.window()->resize(760, 700);
        QQuickWindow* pad = keypadOf(app);
        CHECK(pad->isVisible());
        INFO(pad->x() << ", " << pad->y() << " not " << left.x() << ", " << left.y());
        CHECK(pad->position() == left);
        pad->close(); // the button in its title bar
        CHECK_FALSE(pad->isVisible());
        CHECK_FALSE(app.c().view().keypad());
        // By keyboard to another corner.
        app.keys.press(Qt::Key_F2);
        const QPoint before = pad->position();
        app.keys.press(Qt::Key_K, Qt::ControlModifier);
        app.keys.type("corner");
        app.keys.enter();
        CHECK(pad->isVisible());
        CHECK(pad->position() != before);
    }
    // A screen that is no longer there.
    QSettings(folder.path() + QStringLiteral("/settings.ini"), QSettings::IniFormat).setValue(QStringLiteral("keypadPlace"), QPoint(20000, 20000));
    App app(folder);
    QQuickWindow* pad = keypadOf(app);
    CHECK(pad->isVisible());
    const QRect screen = QGuiApplication::primaryScreen()->availableGeometry();
    CHECK(screen.intersects(pad->geometry()));
}

TEST_CASE("Themes and score paper by keyboard, remembered", "[redesign]")
{
    QTemporaryDir folder;
    const auto run = [](App& app, const char* name) {
        app.keys.press(Qt::Key_K, Qt::ControlModifier);
        for (const char* t = name; *t; ++t)
            QTest::keyClick(app.window.window(), *t);
        app.keys.enter();
        QTest::qWait(30);
    };
    // The colour of the paper, just inside the first page.
    const auto paper = [](App& app) {
        ScoreView* view = scoreOf(app);
        const QPointF at = view->mapToScene(view->toItem({-4, 2}));
        const QImage picture = app.window.window()->grabWindow();
        return picture.pixelColor((at * picture.devicePixelRatio()).toPoint());
    };
    {
        App app(folder);
        CHECK(app.c().view().theme() == Appearance::System);
        writeSong(app);
        run(app, "theme: light");
        CHECK(paper(app) == QColor(Qt::white));
        save(app.window.window(), "33-light.png");
        run(app, "score paper");
        CHECK(app.c().messageIsError()); // light has only white paper
        run(app, "theme: dark");
        CHECK(paper(app) == QColor(Qt::white)); // until the user wants it dark
        save(app.window.window(), "34-dark.png");
        run(app, "score paper");
        CHECK(paper(app).lightness() < 60);
        save(app.window.window(), "35-dark-paper.png");
    }
    App app(folder);
    CHECK(app.c().view().theme() == Appearance::Dark);
    CHECK(app.c().view().darkPaper());
    run(app, "score paper");
    CHECK(paper(app) == QColor(Qt::white));
    run(app, "high contrast");
    CHECK(paper(app) == QColor(Qt::black));
    save(app.window.window(), "36-contrast.png");
    run(app, "theme: follow");
    CHECK(app.c().view().theme() == Appearance::System);
}

namespace {

// What happened to the score during a click, for the report of a check that fails.
class ClickLog : public QObject {
public:
    ClickLog(App& app, ScoreView* view)
        : m_app(app)
        , m_view(view)
    {
        view->installEventFilter(this);
        connect(view, &QQuickItem::heightChanged, this, [this] { add("height"); });
        connect(view, &QQuickItem::widthChanged, this, [this] { add("width"); });
    }
    void add(const char* what)
    {
        const Document& doc = m_app.c().editor().doc;
        const QPointF origin = m_view->toItem({0, 0});
        m_text += QStringLiteral("%1: score %2 by %3, first page at %4, %5, cursor in bar %6 at %7 of staff %8\n")
                      .arg(QLatin1String(what))
                      .arg(m_view->width())
                      .arg(m_view->height())
                      .arg(origin.x())
                      .arg(origin.y())
                      .arg(doc.cursor.bar)
                      .arg(doc.cursor.offset.toDouble())
                      .arg(doc.staff);
    }
    void clear() { m_text.clear(); }
    std::string text() const { return m_text.toStdString(); }

protected:
    bool eventFilter(QObject*, QEvent* event) override
    {
        if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseMove || event->type() == QEvent::MouseButtonRelease) {
            const auto* mouse = static_cast<QMouseEvent*>(event);
            m_text += QStringLiteral("mouse event %1 at %2, %3, buttons %4\n")
                          .arg(int(event->type()))
                          .arg(mouse->position().x())
                          .arg(mouse->position().y())
                          .arg(int(mouse->buttons()));
        }
        return false;
    }

private:
    App& m_app;
    ScoreView* m_view;
    QString m_text;
};

} // namespace

TEST_CASE("Pages on the screen are the printed ones, and the cursor stays in view", "[redesign]")
{
    QTemporaryDir folder;
    App app(folder);
    QQuickWindow* window = app.window.window();
    writeSong(app);
    for (int i = 0; i < 230; ++i)
        app.window.controller().runCommand(QStringLiteral("bars.append"));
    ScoreView* view = scoreOf(app);
    REQUIRE(view->layout().pages > 1);
    const PrintScreen::Book book = app.c().paper().scoreBook(app.c().editor().score());
    CHECK(book.layout.pages == view->layout().pages);
    CHECK(book.layout.systems.size() == view->layout().systems.size());

    const auto cursorInView = [&] {
        const Document& doc = app.c().editor().doc;
        const Slot* slot = view->layout().slotAt(doc.staff, doc.cursor);
        REQUIRE(slot);
        const QPointF at = view->toItem({slot->x, slot->top + 2});
        INFO("at " << at.x() << ", " << at.y() << " in " << view->width() << " by " << view->height());
        CHECK(QRectF(0, 0, view->width(), view->height()).contains(at));
    };
    ClickLog log(app, view);
    for (const int zoom : {0, 3, 9}) {
        app.window.controller().viewPointer()->changeZoom(0);
        app.window.controller().viewPointer()->changeZoom(zoom);
        for (const char* bar : {"1", "90", "231", "3", "140"}) {
            app.keys.type("g");
            app.answer(bar);
            cursorInView();
            app.keys.press(Qt::Key_Down, Qt::AltModifier);
            cursorInView();
            // A click on what is shown finds the same place.
            const Moment here = app.c().editor().doc.cursor;
            const Slot* slot = view->layout().slotAt(1, here);
            const QPointF at = view->toItem({slot->x + 0.5, slot->top + 2});
            log.clear();
            log.add("before");
            QTest::mouseClick(window, Qt::LeftButton, {}, view->mapToScene(at).toPoint());
            log.add("after");
            INFO("zoom " << zoom << ", bar " << bar << ", click at " << at.x() << ", " << at.y() << "\n" << log.text());
            CHECK(app.c().editor().doc.cursor == here);
            CHECK(app.c().editor().doc.staff == 1);
        }
    }
    app.window.controller().viewPointer()->changeZoom(0);
    save(window, "37-page-2.png");
    // On a narrow screen the score can be scrolled to the right here. The size of this display is worth a line in the report.
    log.clear();
    log.add("the last bar");
    WARN("window " << window->width() << " by " << window->height() << ", " << log.text());
    // Beside the paper there is nothing to click. The first bar brings the paper's left edge into view.
    app.keys.type("g");
    app.answer("1");
    REQUIRE(view->toItem({0, 0}).x() - PrintScreen::margin * 16 / 3.0 > 6);
    const Moment here = app.c().editor().doc.cursor;
    log.clear();
    log.add("before");
    QTest::mouseClick(window, Qt::LeftButton, {}, view->mapToScene({6, view->height() / 2}).toPoint());
    log.add("after");
    INFO(log.text());
    CHECK(app.c().editor().doc.cursor == here);
}

TEST_CASE("Nothing is cut off in a small window or at twice the size", "[redesign]")
{
    QTemporaryDir folder;
    App app(folder);
    QQuickWindow* window = app.window.window();
    writeSong(app);
    struct Size {
        int width, height, steps;
        const char* picture;
    };
    for (const Size& size : {Size{1200, 800, 0, "38-usual.png"}, Size{640, 420, 0, "39-small.png"}, Size{1200, 800, 9, "40-twice.png"},
                             Size{640, 420, 9, "41-small-twice.png"}, Size{800, 600, 2, "42-medium.png"}}) {
        INFO(size.picture);
        app.window.controller().viewPointer()->changeSize(0);
        app.window.controller().viewPointer()->changeSize(size.steps);
        window->resize(size.width, size.height);
        QTest::qWait(80);
        save(window, size.picture);
        const ScoreView* view = scoreOf(app);
        CHECK(view->height() >= size.height * 0.25);
        const std::function<void(QQuickItem*)> check = [&](QQuickItem* item) {
            if (!item->isVisible())
                return;
            if (item->objectName() == QLatin1String("hints")) { // in a low window these scroll
                CHECK(item->mapRectToScene(item->boundingRect()).bottom() <= size.height);
                return;
            }
            if (item->property("entry").isValid() || QByteArray(item->metaObject()->className()).startsWith("KeyCap")) {
                const QRectF at = item->mapRectToScene(item->boundingRect());
                INFO(item->metaObject()->className() << " " << item->property("text").toString().toStdString() << " at " << at.x() << ", " << at.y());
                CHECK(QRectF(0, 0, size.width, size.height).contains(at));
            }
            for (QQuickItem* child : item->childItems())
                check(child);
        };
        check(window->contentItem());
    }
}

TEST_CASE("The start screen in each look", "[redesign]")
{
    QTemporaryDir folder;
    {
        App app(folder);
        app.keys.type("i5c");
        QTest::qWait(2200); // until the recovery copy is there
    }
    App app(folder, true);
    QQuickWindow* window = app.window.window();
    QTest::qWait(50);
    save(window, "43-start.png");
    app.window.controller().viewPointer()->setTheme(Appearance::Dark);
    QTest::qWait(50);
    save(window, "44-start-dark.png");
    window->resize(640, 420);
    app.window.controller().viewPointer()->changeSize(9);
    QTest::qWait(80);
    save(window, "45-start-small.png");
    QQuickItem* first = itemWithText(window->contentItem(), QStringLiteral("Recover Untitled"));
    REQUIRE(first);
    CHECK(QRectF(0, 0, 640, 420).contains(first->mapRectToScene(first->boundingRect())));
    app.keys.type("n");
    CHECK(app.c().page() == Controller::NewScorePage);
}

TEST_CASE("Preferences by keyboard and by mouse, remembered", "[redesign]")
{
    QTemporaryDir folder;
    const auto option = [](App& app, const char* id) {
        for (const QVariant& row : app.c().preferences()) {
            if (row.toMap()[QStringLiteral("id")] == QLatin1String(id))
                return row.toMap()[QStringLiteral("chosen")].toInt();
        }
        return -1;
    };
    {
        App app(folder);
        QQuickWindow* window = app.window.window();
        writeSong(app);
        app.keys.press(Qt::Key_Comma, Qt::ControlModifier);
        REQUIRE(app.c().overlay() == Controller::PreferencesOverlay);
        CHECK(front(window)->title() == QStringLiteral("Preferences"));
        app.keys.press(Qt::Key_Right); // the theme: Light
        app.keys.press(Qt::Key_Right); // Dark
        CHECK(app.c().view().theme() == Appearance::Dark);
        CHECK_FALSE(app.c().view().darkPaper());
        QTest::qWait(50);
        save(window, "46-preferences-dark.png");
        app.keys.press(Qt::Key_Down);
        app.keys.press(Qt::Key_Right);
        CHECK(app.c().view().darkPaper());
        app.keys.press(Qt::Key_Left);
        CHECK_FALSE(app.c().view().darkPaper());
        app.keys.press(Qt::Key_Down);
        app.keys.press(Qt::Key_Space);
        CHECK(app.c().view().highContrast());
        app.keys.press(Qt::Key_Space);
        CHECK_FALSE(app.c().view().highContrast());
        app.keys.press(Qt::Key_Down);
        app.keys.press(Qt::Key_Right);
        CHECK(app.c().view().size() == 1.1);
        app.keys.press(Qt::Key_Tab);
        app.keys.press(Qt::Key_Right);
        CHECK(option(app, "keymap") == 1);
        app.keys.press(Qt::Key_Down);
        app.keys.press(Qt::Key_Space);
        CHECK(app.c().view().keypad());
        app.keys.press(Qt::Key_Space);
        app.keys.press(Qt::Key_Escape);
        CHECK(app.c().overlay() == Controller::NoOverlay);
        CHECK(front(window) == window);
    }
    App app(folder);
    QQuickWindow* window = app.window.window();
    CHECK(app.c().view().theme() == Appearance::Dark);
    CHECK(option(app, "keymap") == 1);
    chooseMenu(window, {"&Edit", "Preferences"});
    REQUIRE(app.c().overlay() == Controller::PreferencesOverlay);
    click(window, QStringLiteral("Light"));
    CHECK(app.c().view().theme() == Appearance::Light);
    click(window, QStringLiteral("100%"));
    CHECK(app.c().view().size() == 1);
    QTest::qWait(50);
    auto* toggle = front(window)->contentItem()->findChild<QQuickItem*>(QStringLiteral("contrast-switch"));
    if (!toggle) { // made by a Repeater, so only a child in the scene
        const std::function<void(QQuickItem*)> look = [&](QQuickItem* item) {
            if (item->objectName() == QLatin1String("contrast-switch"))
                toggle = item;
            for (QQuickItem* child : item->childItems())
                look(child);
        };
        look(front(window)->contentItem());
    }
    REQUIRE(toggle);
    QTest::mouseClick(front(window), Qt::LeftButton, {}, toggle->mapToScene({5, 5}).toPoint());
    CHECK(app.c().view().highContrast());
    QTest::qWait(50);
    save(window, "47-preferences-contrast.png");
    QTest::mouseClick(front(window), Qt::LeftButton, {}, toggle->mapToScene({5, 5}).toPoint());
    QTest::qWait(50);
    save(window, "48-preferences-light.png");
    click(window, QStringLiteral("Change keys\u2026"));
    CHECK(app.c().overlay() == Controller::KeysOverlay);
}

TEST_CASE("Pop-ups are windows of their own, and get what is typed at once", "[redesign]")
{
    QTemporaryDir folder;
    App app(folder);
    QQuickWindow* window = app.window.window();
    writeSong(app);
    const std::string music = app.part();
    struct Pop {
        Qt::Key key;
        Qt::KeyboardModifiers mods;
        const char* title;
        const char* picture;
    };
    for (const Pop& pop : {Pop{Qt::Key_G, {}, "Toccata", "50-question.png"}, Pop{Qt::Key_K, Qt::ControlModifier, "All commands", "51-commands.png"},
                           Pop{Qt::Key_F1, {}, "All keys", "52-all-keys.png"}, Pop{Qt::Key_F1, Qt::ControlModifier, "Change keys", "53-change-keys.png"},
                           Pop{Qt::Key_P, Qt::ControlModifier, "Print and PDF", "54-print.png"}, Pop{Qt::Key_Comma, Qt::ControlModifier, "Preferences", "55-preferences.png"}}) {
        INFO(pop.title);
        // Closed with the button in its title bar, and then with Esc.
        for (const bool button : {true, false}) {
            app.keys.press(pop.key, pop.mods);
            QQuickWindow* dialog = front(window);
            REQUIRE(dialog != window);
            CHECK(dialog->isVisible());
            CHECK(dialog->title() == QLatin1String(pop.title));
            CHECK(dialog->transientParent() == window);
            CHECK(dialog->flags().testFlag(Qt::WindowCloseButtonHint));
            CHECK_FALSE(dialog->flags().testFlag(Qt::FramelessWindowHint));
            CHECK(QTest::qWaitFor([&] { return QGuiApplication::focusWindow() == dialog; }));
            QTest::qWait(50);
            save(window, pop.picture);
            if (button)
                dialog->close();
            else
                app.keys.press(Qt::Key_Escape);
            CHECK_FALSE(dialog->isVisible());
            CHECK(front(window) == window);
            CHECK(QTest::qWaitFor([&] { return QGuiApplication::focusWindow() == window; }));
        }
    }
    CHECK(app.part() == music); // nothing went to the score
    // The main window waits: a click there does nothing but bring the question forward.
    app.keys.type("g");
    const Moment here = app.c().editor().doc.cursor;
    QTest::mouseClick(window, Qt::LeftButton, {}, {400, 400});
    CHECK(app.c().asking());
    CHECK(app.c().editor().doc.cursor == here);
    app.answer("2");
    CHECK(app.c().editor().doc.cursor.bar == 1);
    // A click beside the list of commands closes it.
    app.keys.press(Qt::Key_K, Qt::ControlModifier);
    QTest::mouseClick(window, Qt::LeftButton, {}, {400, 400});
    CHECK(app.c().overlay() == Controller::NoOverlay);
    app.keys.type("i5c");
    window->close();
    REQUIRE(front(window) != window);
    QTest::qWait(50);
    save(window, "56-save-changes.png");
    front(window)->close(); // the same as Cancel
    CHECK(window->isVisible());
    CHECK(app.c().choice().isEmpty());
}

TEST_CASE("The menu bar is in the title bar", "[redesign]")
{
    QTemporaryDir folder;
    AppOptions options;
    options.ownTitleBar = true;
    App app(folder, false, options);
    QQuickWindow* window = app.window.window();
    const WindowFrame& frame = app.window.frame();
    REQUIRE(frame.custom());
    writeSong(app);
    QTest::qWait(50);
    save(window, "57-title-bar.png");
    const auto middle = [&](const QString& name) {
        QQuickItem* item = window->findChild<QQuickItem*>(name);
        REQUIRE(item);
        return item->mapToScene({item->width() / 2, item->height() / 2});
    };
    const auto file = [&] {
        QQuickItem* item = itemWithText(window->contentItem(), QStringLiteral("&File"));
        REQUIRE(item);
        return item->mapToScene({item->width() / 2, item->height() / 2});
    };
    CHECK(frame.partAt(middle(QStringLiteral("minimize"))) == WindowFrame::Minimize);
    CHECK(frame.partAt(middle(QStringLiteral("maximize"))) == WindowFrame::Maximize);
    CHECK(frame.partAt(middle(QStringLiteral("closeWindow"))) == WindowFrame::Close);
    CHECK(frame.partAt(QPointF(window->width() - 1, 0)) == WindowFrame::Close); // the very corner
    CHECK(frame.partAt(file()) == WindowFrame::Menu);
    CHECK(frame.partAt(QPointF(window->width() * 0.75, 10)) == WindowFrame::Caption);
    CHECK(frame.partAt(QPointF(300, 200)) == WindowFrame::Nothing);
    CHECK(std::abs(file().y() - middle(QStringLiteral("closeWindow")).y()) < 3); // on one line
    chooseMenu(window, {"&Tools", "Change keys"});
    CHECK(app.c().overlay() == Controller::KeysOverlay);
    app.keys.press(Qt::Key_Escape);

    // Too little room for both: the menu bar goes below.
    window->resize(640, 420);
    app.window.controller().viewPointer()->changeSize(9);
    QTest::qWait(80);
    save(window, "58-title-bar-small.png");
    CHECK(file().y() > middle(QStringLiteral("closeWindow")).y() + 20);
    CHECK(frame.partAt(file()) == WindowFrame::Menu);
    CHECK(frame.partAt(QPointF(200, 10)) == WindowFrame::Caption);
    app.window.controller().viewPointer()->changeSize(0);
    window->resize(1000, 700);
    QTest::qWait(80);

    QTest::mouseClick(window, Qt::LeftButton, {}, middle(QStringLiteral("closeWindow")).toPoint());
    // Asks to save; on Windows only after the system has passed the press on.
    CHECK(QTest::qWaitFor([&] { return !app.c().choice().isEmpty(); }, 2000));
    app.keys.press(Qt::Key_Escape);
}

#ifdef Q_OS_WIN
TEST_CASE("Windows finds the title bar where it is drawn", "[redesign]")
{
    if (QGuiApplication::platformName() != QLatin1String("windows"))
        SKIP("needs a real display");
    QTemporaryDir folder;
    App app(folder);
    QQuickWindow* window = app.window.window();
    const WindowFrame& frame = app.window.frame();
    REQUIRE(frame.custom());
    const HWND handle = reinterpret_cast<HWND>(window->winId());
    writeSong(app);
    window->resize(960, 640);
    window->setPosition(20, 10);
    QTest::qWait(300);

    RECT outer, inner;
    GetWindowRect(handle, &outer);
    GetClientRect(handle, &inner);
    POINT origin{0, 0};
    ClientToScreen(handle, &origin);
    CHECK(origin.y == outer.top); // nothing of the old title bar is left above
    CHECK(inner.right == std::lround(window->width() * window->devicePixelRatio()));
    CHECK(inner.bottom == std::lround(window->height() * window->devicePixelRatio()));

    const auto hit = [&](QPointF at) {
        POINT p{LONG(std::lround(at.x() * window->devicePixelRatio())), LONG(std::lround(at.y() * window->devicePixelRatio()))};
        ClientToScreen(handle, &p);
        return SendMessageW(handle, WM_NCHITTEST, 0, MAKELPARAM(p.x, p.y));
    };
    const auto middle = [&](const char* name) {
        QQuickItem* item = window->findChild<QQuickItem*>(QLatin1String(name));
        REQUIRE(item);
        return item->mapToScene({item->width() / 2, item->height() / 2});
    };
    CHECK(hit(middle("minimize")) == HTMINBUTTON);
    CHECK(hit(middle("maximize")) == HTMAXBUTTON); // Windows 11 shows its snap layouts here
    CHECK(hit(middle("closeWindow")) == HTCLOSE);
    CHECK(hit({window->width() * 0.7, 16}) == HTCAPTION);
    CHECK(hit({window->width() * 0.7, 1}) == HTTOP);
    CHECK(hit({400, 300}) == HTCLIENT);
    QQuickItem* file = itemWithText(window->contentItem(), QStringLiteral("&File"));
    REQUIRE(file);
    CHECK(hit(file->mapToScene({10, 10})) == HTCLIENT);

    // The real mouse from here on. A message sent to the window would pass by the app's own handling.
    const auto moveTo = [&](QPointF at) {
        POINT p{LONG(std::lround(at.x() * window->devicePixelRatio())), LONG(std::lround(at.y() * window->devicePixelRatio()))};
        ClientToScreen(handle, &p);
        SetCursorPos(p.x, p.y);
        QTest::qWait(150);
        return p;
    };
    const auto button = [](DWORD what) {
        INPUT input{};
        input.type = INPUT_MOUSE;
        input.mi.dwFlags = what;
        SendInput(1, &input, sizeof input);
    };
    const auto press = [&](const char* name) {
        moveTo(middle(name));
        button(MOUSEEVENTF_LEFTDOWN);
        QTest::qWait(100);
        button(MOUSEEVENTF_LEFTUP);
        QTest::qWait(600);
    };
    // The buttons work, and the window comes back as it was.
    window->requestActivate();
    QTest::qWait(300);
    const QRect before = window->geometry();
    moveTo(middle("maximize"));
    CHECK(frame.hovered() == WindowFrame::Maximize);
    press("maximize");
    CHECK(window->visibility() == QWindow::Maximized);
    CHECK(frame.inset() > 0);
    CHECK(hit(middle("closeWindow")) == HTCLOSE);
    saveScreen(window, "60-maximized.png");
    press("maximize");
    CHECK(window->visibility() == QWindow::Windowed);
    CHECK(window->geometry() == before);
    CHECK(frame.inset() == 0);
    press("minimize");
    CHECK(window->visibility() == QWindow::Minimized);
    window->showNormal();
    QTest::qWait(500);
    CHECK(window->geometry() == before);

    // A real drag with the mouse.
    window->requestActivate();
    QTest::qWait(600); // or it would count as a double click
    const POINT grip = moveTo({window->width() * 0.7, 16});
    // The system runs its own loop while a window is dragged, so another thread moves the mouse.
    std::thread hand([&] {
        Sleep(300);
        SetCursorPos(grip.x + 30, grip.y + 25);
        Sleep(300);
        button(MOUSEEVENTF_LEFTUP);
    });
    button(MOUSEEVENTF_LEFTDOWN);
    QTest::qWait(800);
    hand.join();
    CHECK(window->position() == before.topLeft() + QPoint(30, 25));

    // For the eye: every kind of window on the real desktop.
    app.keys.press(Qt::Key_F2);
    QTest::qWait(300);
    saveScreen(window, "61-main.png");
    app.keys.press(Qt::Key_V, Qt::AltModifier);
    QTest::qWait(300);
    saveScreen(window, "62-menu.png");
    app.keys.press(Qt::Key_Escape);
    app.keys.press(Qt::Key_Escape);
    for (const auto& [key, mods, name] : {std::tuple(Qt::Key_G, Qt::KeyboardModifiers(), "63-question.png"), {Qt::Key_K, Qt::ControlModifier, "64-commands.png"},
                                          {Qt::Key_F1, {}, "65-all-keys.png"}, {Qt::Key_F1, Qt::ControlModifier, "66-change-keys.png"},
                                          {Qt::Key_P, Qt::ControlModifier, "67-print.png"}, {Qt::Key_Comma, Qt::ControlModifier, "68-preferences.png"}}) {
        app.keys.press(key, mods);
        QTest::qWait(400);
        saveScreen(window, name);
        app.keys.press(Qt::Key_Escape);
        QTest::qWait(200);
    }
    app.window.controller().viewPointer()->setTheme(Appearance::Dark);
    app.keys.press(Qt::Key_Comma, Qt::ControlModifier);
    QTest::qWait(400);
    saveScreen(window, "69-dark-preferences.png");
    app.keys.press(Qt::Key_Escape);
    window->close();
    QTest::qWait(400);
    saveScreen(window, "70-dark-save-changes.png");
    app.keys.press(Qt::Key_Escape);
}
#endif
