// Drives the real Main.qml in a headless window: which colour the picker edits, what clicks paint,
// what Apply sends. Loaded from the source tree (the QML module itself is part of the app binary).

#include <QtTest>

#include <QClipboard>
#include <QGuiApplication>

#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QQmlContext>

#include "app/EffectCatalog.h"
#include "app/GradientEditor.h"
#include "app/KeyboardController.h"
#include "app/PerKeyEditor.h"
#include "app/PreviewAnimator.h"
#include "core/KeySlots.h"
#include "tests/support/FakeBackend.h"

using namespace ccp;

namespace {

QColor colorProp(QObject *o, const char *name) { return o->property(name).value<QColor>(); }

// Compares colours ignoring tiny float rounding from the QML side.
bool same(const QColor &a, const QColor &b, int tolerance = 1) {
    return std::abs(a.red() - b.red()) <= tolerance && std::abs(a.green() - b.green()) <= tolerance &&
           std::abs(a.blue() - b.blue()) <= tolerance;
}

} // namespace

class TstUiColours : public QObject {
    Q_OBJECT

    std::atomic<FakeBackend *> m_fake{nullptr};
    std::unique_ptr<KeyboardController> m_controller;
    std::unique_ptr<EffectCatalog> m_catalog;
    std::unique_ptr<PreviewAnimator> m_animator;
    std::unique_ptr<PerKeyEditor> m_editor;
    std::unique_ptr<GradientEditor> m_gradient;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
    QObject *m_root = nullptr;

    // Delegates created by a Repeater hang off the VISUAL tree, which findChild (QObject tree) misses.
    static QQuickItem *findVisual(QQuickItem *item, const QString &name) {
        if (item->objectName() == name) return item;
        for (QQuickItem *c : item->childItems())
            if (QQuickItem *found = findVisual(c, name)) return found;
        return nullptr;
    }
    QQuickItem *visual(const char *name) {
        auto *window = qobject_cast<QQuickWindow *>(m_root);
        return window ? findVisual(window->contentItem(), QString::fromLatin1(name)) : nullptr;
    }
    // A real drag needs the move events to carry "left button held"; send them explicitly.
    static void mouse(QQuickWindow *w, QEvent::Type type, const QPointF &p, Qt::MouseButton button, Qt::MouseButtons held) {
        QMouseEvent e(type, p, w->mapToGlobal(p), button, held, Qt::NoModifier);
        QCoreApplication::sendEvent(w, &e);
    }
    static void dragFromTo(QQuickWindow *w, const QPointF &from, const QPointF &to) {
        mouse(w, QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
        const int steps = 6;
        for (int i = 1; i <= steps; ++i)
            mouse(w, QEvent::MouseMove, from + (to - from) * (double(i) / steps), Qt::NoButton, Qt::LeftButton);
        mouse(w, QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
    }
    // Switching tabs only schedules the layout; wait for it before measuring anything.
    QQuickItem *laidOutBar() {
        auto *window = qobject_cast<QQuickWindow *>(m_root);
        window->show();
        if (!QTest::qWaitForWindowExposed(window)) return nullptr;
        QQuickItem *bar = visual("gradientBar");
        if (!bar) return nullptr;
        for (int i = 0; i < 100 && bar->width() < 100; ++i) QTest::qWait(20);
        return bar->width() >= 100 ? bar : nullptr;
    }
    QObject *child(const char *name) { return m_root->findChild<QObject *>(name); }
    void click(const char *name) { QVERIFY(QMetaObject::invokeMethod(child(name), "clicked")); }
    void pickColour(const QColor &c) {
        QVERIFY(QMetaObject::invokeMethod(child("picker"), "setColor", Q_ARG(QVariant, QVariant::fromValue(c))));
    }
    void selectTab(int i) { child("modeTabs")->setProperty("currentIndex", i); }
    void pressKey(int index, Qt::MouseButton button) {
        QVERIFY(QMetaObject::invokeMethod(child("preview"), "keyPressed", Q_ARG(int, index),
                                          Q_ARG(int, int(button))));
    }
    QColor shownKey(int index) { return m_editor->colors().at(index).value<QColor>(); }

private slots:
    void initTestCase() {
        QCoreApplication::setApplicationVersion("9.9.9"); // what the About dialog shows
    }
    void init() {
        m_fake = nullptr;
        m_controller = std::make_unique<KeyboardController>(
            [this] {
                auto f = std::make_unique<FakeBackend>();
                m_fake = f.get();
                return f;
            },
            0);
        m_catalog = std::make_unique<EffectCatalog>();
        m_animator = std::make_unique<PreviewAnimator>();
        m_editor = std::make_unique<PerKeyEditor>();
        m_gradient = std::make_unique<GradientEditor>();
        m_engine = std::make_unique<QQmlApplicationEngine>();
        m_engine->setInitialProperties({{"controller", QVariant::fromValue(m_controller.get())},
                                        {"catalog", QVariant::fromValue(m_catalog.get())},
                                        {"animator", QVariant::fromValue(m_animator.get())},
                                        {"editor", QVariant::fromValue(m_editor.get())},
                                        {"gradient", QVariant::fromValue(m_gradient.get())}});
        m_engine->load(QUrl::fromLocalFile(QStringLiteral(CCP_APP_DIR "/Main.qml")));
        QVERIFY(!m_engine->rootObjects().isEmpty());
        m_root = m_engine->rootObjects().first();
        QTRY_VERIFY(m_controller->connected());
    }
    void cleanup() {
        m_engine.reset(); // the scene goes first, then the objects it reads
        m_gradient.reset();
        m_editor.reset();
        m_animator.reset();
        m_catalog.reset();
        m_controller.reset();
    }

    void savedStartValuesReachTheControls() {
        m_engine.reset();
        m_engine = std::make_unique<QQmlApplicationEngine>();
        const int ripples = [&] {
            for (int i = 0; i < m_catalog->modes().size(); ++i)
                if (m_catalog->modes().at(i).toMap().value("mode").toInt() == int(proto::Mode::Ripples)) return i;
            return -1;
        }();
        m_engine->setInitialProperties({{"controller", QVariant::fromValue(m_controller.get())},
                                        {"catalog", QVariant::fromValue(m_catalog.get())},
                                        {"animator", QVariant::fromValue(m_animator.get())},
                                        {"editor", QVariant::fromValue(m_editor.get())},
                                        {"gradient", QVariant::fromValue(m_gradient.get())},
                                        {"initialIndex", ripples},
                                        {"initialEffectColor", QColor("#112233")},
                                        {"initialRainbow", true},
                                        {"initialSpeedValue", 1},
                                        {"initialBrightness", 4},
                                        {"restored", true}});
        m_engine->load(QUrl::fromLocalFile(QStringLiteral(CCP_APP_DIR "/Main.qml")));
        QVERIFY(!m_engine->rootObjects().isEmpty());
        m_root = m_engine->rootObjects().first();
        QCOMPARE(colorProp(m_root, "effectColor"), QColor("#112233"));
        QCOMPARE(child("modeBox")->property("currentIndex").toInt(), ripples);
        QCOMPARE(child("speedSlider")->property("value").toInt(), 1);
        QCOMPARE(child("brightnessSlider")->property("value").toInt(), 4);
        QVERIFY(child("rainbowSwitch")->property("checked").toBool());
        QVERIFY(m_root->property("restored").toBool());
    }
    // ------------------------------- gradient tab --------------------------------------------
    void gradientTabEditsOnlyTheSelectedStop() {
        selectTab(2);
        QTRY_VERIFY(m_root->property("gradientTab").toBool());
        QVERIFY(same(colorProp(child("picker"), "value"), QColor("#ff0000"))); // stop 0
        pickColour(QColor("#00ff00"));
        QCOMPARE(m_gradient->stops().at(0).toMap().value("color").value<QColor>(), QColor("#00ff00"));
        QCOMPARE(colorProp(m_root, "effectColor"), QColor("#00ff00"));   // untouched (it happens to be green)
        QCOMPARE(colorProp(m_root, "brushColor"), QColor("#ff0000"));
        QCOMPARE(colorProp(m_root, "baseColor"), QColor("#0000ff"));
        m_root->setProperty("selectedStop", 1);
        QVERIFY(same(colorProp(child("picker"), "value"), QColor("#0000ff")));
        pickColour(QColor("#ffff00"));
        QCOMPARE(m_gradient->stops().at(1).toMap().value("color").value<QColor>(), QColor("#ffff00"));
        QCOMPARE(m_gradient->stops().at(0).toMap().value("color").value<QColor>(), QColor("#00ff00"));
    }
    void addColourSelectsTheNewStopAndShowsItsColour() {
        selectTab(2);
        QTRY_VERIFY(m_root->property("gradientTab").toBool());
        click("addStop");
        QCOMPARE(m_gradient->stops().size(), 3);
        QCOMPARE(m_root->property("selectedStop").toInt(), 1);
        QVERIFY(same(colorProp(child("picker"), "value"), QColor(128, 0, 128), 2)); // what was there before
        while (m_gradient->canAdd()) click("addStop");
        QCOMPARE(m_gradient->stops().size(), 6);
        QVERIFY(!child("addStop")->property("enabled").toBool());   // no seventh colour
    }
    void removeColourKeepsAtLeastTwoAndSelectsAValidStop() {
        selectTab(2);
        QTRY_VERIFY(m_root->property("gradientTab").toBool());
        click("addStop");
        click("addStop");
        QCOMPARE(m_gradient->stops().size(), 4);
        m_root->setProperty("selectedStop", 3);
        click("removeStop");
        QCOMPARE(m_gradient->stops().size(), 3);
        QVERIFY(m_root->property("selectedStop").toInt() <= 2); // not left pointing past the end
        click("removeStop");
        QCOMPARE(m_gradient->stops().size(), 2);
        QVERIFY(!child("removeStop")->property("enabled").toBool());
    }
    void draggingAMarkerWithTheMouseMovesTheStop() {
        selectTab(2);
        QTRY_VERIFY(m_root->property("gradientTab").toBool());
        click("addStop"); // stops at 0, 0.5, 1
        auto *window = qobject_cast<QQuickWindow *>(m_root);
        QVERIFY(window);
        QQuickItem *barItem = laidOutBar();
        QVERIFY2(barItem, "the gradient bar was never laid out");
        QQuickItem *markerItem = visual("stopMarker1");
        QVERIFY(markerItem);
        const QPointF start = markerItem->mapToScene(QPointF(markerItem->width() / 2, 6));
        const double before = m_gradient->stops().at(1).toMap().value("position").toDouble();
        const double dx = barItem->width() * 0.25; // a quarter of the bar to the right
        dragFromTo(window, start, start + QPointF(dx, 0));
        const double after = m_gradient->stops().at(1).toMap().value("position").toDouble();
        QVERIFY2(after > before + 0.15 && after < before + 0.35, qPrintable(QString("before %1 after %2").arg(before).arg(after)));
        QCOMPARE(m_root->property("selectedStop").toInt(), 1); // pressing the marker selected it
    }
    void pressingAMarkerSelectsIt() {
        selectTab(2);
        QTRY_VERIFY(m_root->property("gradientTab").toBool());
        click("addStop"); // selects stop 1
        auto *window = qobject_cast<QQuickWindow *>(m_root);
        QVERIFY2(laidOutBar(), "the gradient bar was never laid out");
        QQuickItem *last = visual("stopMarker2");
        QVERIFY(last);
        const QPointF p = last->mapToScene(QPointF(last->width() / 2, 6));
        mouse(window, QEvent::MouseButtonPress, p, Qt::LeftButton, Qt::LeftButton);
        mouse(window, QEvent::MouseButtonRelease, p, Qt::LeftButton, Qt::NoButton);
        QCOMPARE(m_root->property("selectedStop").toInt(), 2);
    }
    void aMarkerCannotBeDraggedPastItsNeighbourWithTheMouse() {
        selectTab(2);
        QTRY_VERIFY(m_root->property("gradientTab").toBool());
        click("addStop");
        auto *window = qobject_cast<QQuickWindow *>(m_root);
        QQuickItem *barItem = laidOutBar();
        QVERIFY2(barItem, "the gradient bar was never laid out");
        QQuickItem *markerItem = visual("stopMarker1");
        QVERIFY(markerItem);
        const QPointF start = markerItem->mapToScene(QPointF(markerItem->width() / 2, 6));
        dragFromTo(window, start, start + QPointF(barItem->width() * 2, 0)); // far beyond the end
        const double pos = m_gradient->stops().at(1).toMap().value("position").toDouble();
        QVERIFY(pos <= m_gradient->stops().at(2).toMap().value("position").toDouble());
        QCOMPARE(m_gradient->stops().size(), 3);
    }
    void theAngleSliderTurnsTheGradient() {
        selectTab(2);
        QTRY_VERIFY(m_root->property("gradientTab").toBool());
        auto *slider = child("angleSlider");
        slider->setProperty("value", 180);
        QMetaObject::invokeMethod(slider, "moved"); // what a user drag emits
        QCOMPARE(m_gradient->angle(), 180.0);
    }
    void applyOnTheGradientTabSendsOneFrameOfTheGradient() {
        selectTab(2);
        QTRY_VERIFY(m_root->property("gradientTab").toBool());
        click("applyButton");
        QTRY_VERIFY(!m_controller->busy());
        QCOMPARE(m_fake.load()->frames().size(), std::size_t(1));
        QVERIFY(m_fake.load()->applied().empty());             // a frame, never an effect
        const auto frame = m_fake.load()->frames()[0].frame;
        const auto &keys = previewKeys();
        std::size_t left = 0, right = 0;
        for (std::size_t i = 0; i < keys.size(); ++i) {
            if (keys[i].x < keys[left].x) left = i;
            if (keys[i].x > keys[right].x) right = i;
        }
        QVERIFY(frame[*keySlot(keys[left])].r > 200);   // the red end
        QVERIFY(frame[*keySlot(keys[right])].b > 200);  // the blue end
        int lit = 0;
        for (const Rgb &c : frame) lit += (c == Rgb{}) ? 0 : 1;
        QCOMPARE(lit, int(keys.size()));                // every key with a slot
    }
    void editKeysCopiesTheGradientAndOpensThePerKeyTab() {
        selectTab(2);
        QTRY_VERIFY(m_root->property("gradientTab").toBool());
        m_editor->setBrightness(4);
        m_gradient->result()->setBrightness(4);
        click("editKeys");
        QTRY_VERIFY(m_root->property("perKey").toBool());
        for (int i : {0, 10, 60}) QCOMPARE(m_editor->colors().at(i), m_gradient->result()->colors().at(i));
    }
    void editKeysAsksBeforeReplacingWhatWasPaintedByHand() {
        selectTab(1);
        QTRY_VERIFY(m_root->property("perKey").toBool());
        m_editor->setBrightness(4);
        pressKey(7, Qt::LeftButton); // the user painted a key
        const QColor painted = shownKey(7);
        QVERIFY(painted != QColor(0, 0, 0));
        selectTab(2);
        QTRY_VERIFY(m_root->property("gradientTab").toBool());
        QObject *dialog = child("replaceDialog");
        QVERIFY(dialog);
        click("editKeys");
        QTRY_VERIFY(dialog->property("visible").toBool());
        QVERIFY(m_root->property("gradientTab").toBool());     // still on the gradient tab
        QCOMPARE(shownKey(7), painted);                        // nothing replaced yet
        QMetaObject::invokeMethod(dialog, "reject");           // No
        QTRY_VERIFY(!dialog->property("visible").toBool());
        QCOMPARE(shownKey(7), painted);
        QVERIFY(m_root->property("gradientTab").toBool());
        click("editKeys");
        QTRY_VERIFY(dialog->property("visible").toBool());
        QMetaObject::invokeMethod(dialog, "accept");           // Yes
        QTRY_VERIFY(m_root->property("perKey").toBool());
        QVERIFY(shownKey(7) != painted);                       // now it is the gradient
    }
    // ---- layout (owner review, round 2) -----------------------------------------------------------------
    void theColourPickerStartsAtTheSameHeightInEveryMode() {
        auto *window = qobject_cast<QQuickWindow *>(m_root);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        qreal y[3];
        for (int tab = 0; tab < 3; ++tab) {
            selectTab(tab);
            QTRY_VERIFY(m_root->property(tab == 0 ? "effectsTab" : tab == 1 ? "perKey" : "gradientTab").toBool());
            QTest::qWait(30);
            auto *picker = qobject_cast<QQuickItem *>(child("picker"));
            QVERIFY(picker);
            y[tab] = picker->mapToItem(window->contentItem(), QPointF(0, 0)).y();
        }
        QCOMPARE(y[1], y[0]);
        QCOMPARE(y[2], y[0]);
    }
    void thePickerStaysInPlaceAndSaysWhyWhenAnEffectHasNoColour() {
        auto *window = qobject_cast<QQuickWindow *>(m_root);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        auto *picker = qobject_cast<QQuickItem *>(child("picker"));
        QVERIFY(picker);
        const QPointF before = picker->mapToItem(window->contentItem(), QPointF(0, 0));
        const qreal height = picker->height();
        // Spectrum has no colour setting (the firmware cycles the rainbow).
        QObject *box = child("modeBox");
        int spectrum = -1;
        for (int i = 0; i < m_catalog->modes().size(); ++i)
            if (m_catalog->modes().at(i).toMap().value("name").toString() == "Spectrum") spectrum = i;
        QVERIFY(spectrum >= 0);
        box->setProperty("currentIndex", spectrum);
        QTRY_VERIFY(!picker->isEnabled());
        QCOMPARE(picker->mapToItem(window->contentItem(), QPointF(0, 0)), before); // no jump
        QCOMPARE(picker->height(), height);
    }
    void theAboutButtonOpensADialogWithTheVersionHowToAndThanks() {
        auto *window = qobject_cast<QQuickWindow *>(m_root);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QObject *dialog = child("aboutDialog");
        QVERIFY(dialog);
        QVERIFY(!dialog->property("visible").toBool());
        click("aboutButton");
        QTRY_VERIFY(dialog->property("visible").toBool());
        QObject *version = child("aboutVersion");
        QVERIFY(version);
        QVERIFY2(version->property("text").toString().contains("9.9.9"), qPrintable(version->property("text").toString()));
        QMetaObject::invokeMethod(dialog, "close");
        QTRY_VERIFY(!dialog->property("visible").toBool());
    }
    void theHexFieldAcceptsPastedTextWithSpaces() {
        selectTab(1);
        QTRY_VERIFY(m_root->property("perKey").toBool());
        QObject *field = child("hexField");
        QVERIFY(field);
        field->setProperty("text", "  #1a2b3c \n");
        QMetaObject::invokeMethod(field, "editingFinished");
        QCOMPARE(colorProp(child("picker"), "value").name(), QString("#1a2b3c"));
    }
    void theGradientTabNeverTouchesThePerKeyPicture() {
        selectTab(1);
        QTRY_VERIFY(m_root->property("perKey").toBool());
        m_editor->setBrightness(4);
        pressKey(7, Qt::LeftButton); // paint a key by hand
        const QColor painted = shownKey(7);
        QVERIFY(painted != QColor(0, 0, 0));
        selectTab(2);
        QTRY_VERIFY(m_root->property("gradientTab").toBool());
        pickColour(QColor("#123456"));
        click("addStop");
        pressKey(7, Qt::LeftButton); // clicks on the preview do nothing here
        selectTab(1);
        QTRY_VERIFY(m_root->property("perKey").toBool());
        QCOMPARE(shownKey(7), painted);
        QCOMPARE(shownKey(8), QColor(0, 0, 0));
    }
    void brightnessReachesTheGradientPreview() {
        selectTab(2);
        QTRY_VERIFY(m_root->property("gradientTab").toBool());
        child("brightnessSlider")->setProperty("value", 1);
        QCOMPARE(m_gradient->result()->brightness(), 1);
    }
    void theUnverifiedModelQuestionOpensAndNamesTheModel() {
        auto *window = qobject_cast<QQuickWindow *>(m_root);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QObject *dialog = child("unverifiedDialog");
        QVERIFY(dialog);
        QVERIFY(!dialog->property("visible").toBool());
        emit m_controller->confirmationNeeded("Some TKL board");
        QTRY_VERIFY(dialog->property("visible").toBool());
        QCOMPARE(dialog->property("modelName").toString(), QString("Some TKL board"));
        QMetaObject::invokeMethod(dialog, "reject"); // answering no must be safe with nothing waiting
        QTRY_VERIFY(!dialog->property("visible").toBool());
    }
    void theQuestionClosesWhenItNoLongerAppliesAndIgnoresEscape() {
        auto *window = qobject_cast<QQuickWindow *>(m_root);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QObject *dialog = child("unverifiedDialog");
        QVERIFY(dialog);
        emit m_controller->confirmationNeeded("Some TKL board");
        QTRY_VERIFY(dialog->property("visible").toBool());
        QTest::keyClick(window, Qt::Key_Escape); // must not answer the question by accident
        QTest::qWait(50);
        QVERIFY(dialog->property("visible").toBool());
        emit m_controller->confirmationCancelled(); // the keyboard went away
        QTRY_VERIFY(!dialog->property("visible").toBool());
    }
    void theBannerOffersACopyOfAReadyMadeIssueReportAndSoDoesTheAboutDialog() {
        auto *window = qobject_cast<QQuickWindow *>(m_root);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QTRY_VERIFY(!m_controller->deviceName().isEmpty());
        QGuiApplication::clipboard()->clear();
        m_fake.load()->script({fake::failNext(fake::Op::Any, 1, ErrorCode::IoError)});
        click("applyButton");
        QTRY_VERIFY(m_controller->problem());
        click("copyReportButton");
        QString text = QGuiApplication::clipboard()->text();
        QVERIFY2(text.contains("**What happened?**"), qPrintable(text));
        QVERIFY(text.contains(m_controller->errorText()));
        // the About dialog has one too, for any other time
        QGuiApplication::clipboard()->clear();
        click("aboutButton");
        QObject *dialog = child("aboutDialog");
        QTRY_VERIFY(dialog->property("visible").toBool());
        click("aboutCopyReportButton");
        QVERIFY(QGuiApplication::clipboard()->text().contains("**Keyboard model:**"));
        QMetaObject::invokeMethod(dialog, "close");
    }
    void looseCheckingIsOfferedAfterAnUnexpectedAnswerAskedFirstAndCanBeTurnedOff() {
        auto *window = qobject_cast<QQuickWindow *>(m_root);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QTRY_VERIFY(!m_controller->deviceName().isEmpty());
        QObject *button = child("looseButton");
        QObject *dialog = child("looseDialog");
        QVERIFY(button && dialog);
        QVERIFY(!button->property("visible").toBool()); // not offered unless something failed that way
        m_fake.load()->script({fake::failWhileStrict()});
        click("applyButton");
        QTRY_VERIFY(button->property("visible").toBool());
        QVERIFY(!m_controller->looseEcho());
        click("looseButton");
        QTRY_VERIFY(dialog->property("visible").toBool());
        QMetaObject::invokeMethod(dialog, "reject"); // No: nothing changes
        QTRY_VERIFY(!dialog->property("visible").toBool());
        QVERIFY(!m_controller->looseEcho());
        click("looseButton");
        QTRY_VERIFY(dialog->property("visible").toBool());
        QMetaObject::invokeMethod(dialog, "accept"); // Yes
        QTRY_VERIFY(m_controller->looseEcho());
        QObject *note = child("looseNote");
        QVERIFY(note);
        QTRY_VERIFY(note->property("visible").toBool());
        click("strictAgainButton");
        QTRY_VERIFY(!m_controller->looseEcho());
    }
    void aKeyboardChoiceAppearsOnlyWhenSeveralAreConnected() {
        auto *window = qobject_cast<QQuickWindow *>(m_root);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QObject *box = child("deviceBox");
        QVERIFY(box);
        QTRY_VERIFY(!m_controller->deviceName().isEmpty());
        QVERIFY(!box->property("visible").toBool()); // one keyboard: no choice to make
        m_fake.load()->setAvailableDevices({{0x046a, 0x00C4, "port-a"}, {0x046a, 0x00B7, "port-b"}});
        m_controller->reconnect(); // the list is refreshed on every connect and poll
        QTRY_VERIFY(box->property("visible").toBool());
        QCOMPARE(box->property("count").toInt(), 2);
        QMetaObject::invokeMethod(box, "activated", Q_ARG(int, 1)); // the user picks the second one
        QTRY_COMPARE(m_controller->selectedPort(), QString("port-b"));
        QTRY_COMPARE(m_controller->deviceName(), QString("MX BOARD 8.0 TKL RGB"));
        QCOMPARE(box->property("currentIndex").toInt(), 1);
    }
    void theFooterNamesTheKeyboardAndItsStatus() {
        QTRY_VERIFY(!m_controller->deviceName().isEmpty());
        QObject *label = child("deviceLabel");
        QVERIFY(label);
        const QString text = label->property("text").toString();
        QVERIFY2(text.contains("MX BOARD 2.0S FL RGB"), qPrintable(text));
        QVERIFY2(text.contains("\u00b7 verified"), qPrintable(text)); // not "not verified"
    }
    void startsWithThreeSeparateColours() {
        QCOMPARE(colorProp(m_root, "effectColor"), QColor("#00ff00"));
        QCOMPARE(colorProp(m_root, "brushColor"), QColor("#ff0000"));
        QCOMPARE(colorProp(m_root, "baseColor"), QColor("#0000ff"));
    }
    void effectsTabEditsOnlyTheEffectColour() {
        pickColour(QColor("#123456"));
        QCOMPARE(colorProp(m_root, "effectColor"), QColor("#123456"));
        QCOMPARE(colorProp(m_root, "brushColor"), QColor("#ff0000"));
        QCOMPARE(colorProp(m_root, "baseColor"), QColor("#0000ff"));
    }
    void perKeyTabEditsTheBrushAndLeavesTheEffectColourAlone() {
        selectTab(1);
        QTRY_VERIFY(m_root->property("perKey").toBool());
        // switching shows the brush colour in the picker
        QVERIFY(same(colorProp(child("picker"), "value"), QColor("#ff0000")));
        pickColour(QColor("#00ffff"));
        QCOMPARE(colorProp(m_root, "brushColor"), QColor("#00ffff"));
        QCOMPARE(colorProp(m_root, "effectColor"), QColor("#00ff00"));
        selectTab(0); // and back: the picker shows the effect colour again
        QTRY_VERIFY(!m_root->property("perKey").toBool());
        QVERIFY(same(colorProp(child("picker"), "value"), QColor("#00ff00")));
    }
    void selectingBaseEditsTheBaseNotTheBrush() {
        selectTab(1);
        QTRY_VERIFY(m_root->property("perKey").toBool());
        m_root->setProperty("editingBase", true);
        QVERIFY(same(colorProp(child("picker"), "value"), QColor("#0000ff")));
        pickColour(QColor("#202040"));
        QCOMPARE(colorProp(m_root, "baseColor"), QColor("#202040"));
        QCOMPARE(colorProp(m_root, "brushColor"), QColor("#ff0000"));
        m_root->setProperty("editingBase", false);
        QVERIFY(same(colorProp(child("picker"), "value"), QColor("#ff0000")));
        QCOMPARE(colorProp(m_root, "baseColor"), QColor("#202040")); // the base survived the round trip
    }
    void fillAllWithBaseThenDrawOnTop() {
        selectTab(1);
        QTRY_VERIFY(m_root->property("perKey").toBool());
        m_editor->setBrightness(4);
        click("fillBase");
        for (const QVariant &c : m_editor->colors()) QVERIFY(same(c.value<QColor>(), QColor("#0000ff")));
        // draw on top: a left click paints the brush colour
        const int w = int(*previewKeyIndexByHid(0x1A));
        pressKey(w, Qt::LeftButton);
        QVERIFY(same(shownKey(w), QColor("#ff0000")));
        QVERIFY(same(shownKey(w + 1), QColor("#0000ff"))); // neighbours keep the base
        // a right click puts the key back to the base colour
        pressKey(w, Qt::RightButton);
        QVERIFY(same(shownKey(w), QColor("#0000ff")));
    }
    void clicksOnTheEffectsTabNeverPaintTheEditor() {
        pressKey(5, Qt::LeftButton);
        pressKey(5, Qt::RightButton);
        for (const QVariant &c : m_editor->colors()) QCOMPARE(c.value<QColor>(), QColor(0, 0, 0));
    }
    void applyOnTheEffectsTabSendsTheEffectColour() {
        selectTab(0);
        pickColour(QColor("#102030"));
        click("applyButton");
        QTRY_VERIFY(!m_controller->busy());
        QVERIFY(m_fake.load() != nullptr);
        QCOMPARE(m_fake.load()->applied().size(), std::size_t(1));
        QCOMPARE(m_fake.load()->applied()[0].color, (Rgb{0x10, 0x20, 0x30}));
        QVERIFY(m_fake.load()->frames().empty());
    }
    void applyOnThePerKeyTabSendsOneFrameWithTheBaseAndTheBrush() {
        selectTab(1);
        QTRY_VERIFY(m_root->property("perKey").toBool());
        click("fillBase");
        pressKey(int(*previewKeyIndexByHid(0x1A)), Qt::LeftButton); // W in the brush colour
        click("applyButton");
        QTRY_VERIFY(!m_controller->busy());
        QCOMPARE(m_fake.load()->frames().size(), std::size_t(1));
        QVERIFY(m_fake.load()->applied().empty()); // a frame, never an effect
        const auto sent = m_fake.load()->frames()[0];
        QCOMPARE(sent.frame[14], (Rgb{255, 0, 0}));   // W, the brush
        QCOMPARE(sent.frame[9], (Rgb{0, 0, 255}));    // A, the base
    }
};

QTEST_MAIN(TstUiColours)
#include "tst_ui_colours.moc"
