#include "app/scoreview.h"
#include "window_helpers.h"

#include <QGuiApplication>
#include <QImage>
#include <QScreen>
#include <QSettings>
#include <algorithm>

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
    app.keys.press(Qt::Key_Comma, Qt::ControlModifier);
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
    click(window, QStringLiteral("100% ▾"));
    QTest::qWait(60);
    click(window, QStringLiteral("Zoom in"));
    CHECK(app.c().view().zoom() == 1.1);
    click(window, QStringLiteral("Search all commands"));
    CHECK(app.c().overlay() == Controller::PaletteOverlay);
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

        auto* handle = pad->findChild<QQuickItem*>(QStringLiteral("keypadHandle"));
        REQUIRE(handle);
        const QPoint before = pad->position();
        QTest::mousePress(pad, Qt::LeftButton, {}, {40, 15});
        QTest::mouseMove(pad, {0, 5});
        QTest::mouseRelease(pad, Qt::LeftButton, {}, {40, 15});
        CHECK(pad->position() != before);
        left = pad->position();
        CHECK(app.c().view().keypadPlace() == left);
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
        auto* close = pad->findChild<QQuickItem*>(QStringLiteral("keypadClose"));
        REQUIRE(close);
        QTest::mouseClick(pad, Qt::LeftButton, {}, close->mapToScene({8, 8}).toPoint());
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
        CHECK(paper(app).lightness() < 60);
        save(app.window.window(), "34-dark.png");
        run(app, "score paper");
        CHECK(paper(app) == QColor(Qt::white));
        save(app.window.window(), "35-dark-white-paper.png");
    }
    App app(folder);
    CHECK(app.c().view().theme() == Appearance::Dark);
    CHECK_FALSE(app.c().view().darkPaper());
    run(app, "score paper");
    CHECK(paper(app).lightness() < 60);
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
