// Drives the real Main.qml in a headless window: which colour the picker edits, what clicks paint,
// what Apply sends. Loaded from the source tree (the QML module itself is part of the app binary).

#include <QtTest>

#include <QQmlApplicationEngine>
#include <QQmlContext>

#include "app/EffectCatalog.h"
#include "app/KeyboardController.h"
#include "app/PerKeyEditor.h"
#include "app/PreviewAnimator.h"
#include "backend/FakeBackend.h"

using namespace ccp;

namespace {

QColor colorProp(QObject *o, const char *name) { return o->property(name).value<QColor>(); }

// Compares colours ignoring tiny float rounding from the QML side.
bool same(const QColor &a, const QColor &b) {
    return std::abs(a.red() - b.red()) <= 1 && std::abs(a.green() - b.green()) <= 1 &&
           std::abs(a.blue() - b.blue()) <= 1;
}

} // namespace

class TstUiColours : public QObject {
    Q_OBJECT

    std::atomic<FakeBackend *> m_fake{nullptr};
    std::unique_ptr<KeyboardController> m_controller;
    std::unique_ptr<EffectCatalog> m_catalog;
    std::unique_ptr<PreviewAnimator> m_animator;
    std::unique_ptr<PerKeyEditor> m_editor;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
    QObject *m_root = nullptr;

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
        m_engine = std::make_unique<QQmlApplicationEngine>();
        m_engine->setInitialProperties({{"controller", QVariant::fromValue(m_controller.get())},
                                        {"catalog", QVariant::fromValue(m_catalog.get())},
                                        {"animator", QVariant::fromValue(m_animator.get())},
                                        {"editor", QVariant::fromValue(m_editor.get())}});
        m_engine->load(QUrl::fromLocalFile(QStringLiteral(CCP_APP_DIR "/Main.qml")));
        QVERIFY(!m_engine->rootObjects().isEmpty());
        m_root = m_engine->rootObjects().first();
        QTRY_VERIFY(m_controller->connected());
    }
    void cleanup() {
        m_engine.reset(); // the scene goes first, then the objects it reads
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
        const auto &sent = m_fake.load()->frames()[0];
        QCOMPARE(sent.frame[14], (Rgb{255, 0, 0}));   // W, the brush
        QCOMPARE(sent.frame[9], (Rgb{0, 0, 255}));    // A, the base
    }
};

QTEST_MAIN(TstUiColours)
#include "tst_ui_colours.moc"
