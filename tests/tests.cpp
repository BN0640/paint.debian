// Testes de ponta a ponta: janela real, com eventos de mouse e teclado simulados.
#include "icons.h"
#include "mainwindow.h"
#include "modal.h"
#include <QShortcutEvent>
#include <QProcess>
#include <QTemporaryDir>
#include <cstdio>
#include <unistd.h>

static int fails = 0, total = 0;
#define CHECK(c) do { ++total; if (!(c)) { ++fails; printf("FALHOU %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

static MainWindow *W;
static Document *D() { return W->doc(); }
static void pump(int ms = 0) { QElapsedTimer t; t.start(); do QApplication::processEvents(QEventLoop::AllEvents, 10); while (t.elapsed() < ms); }
static void mouse(QEvent::Type ty, QPointF doc, Qt::MouseButton b, Qt::KeyboardModifiers m, bool down) {
    Canvas *c = W->canvas();
    const QPointF v = c->toView(doc);
    QMouseEvent e(ty, v, c->mapToGlobal(v), ty == QEvent::MouseMove ? Qt::NoButton : b, down ? Qt::MouseButtons(b) : Qt::NoButton, m);
    QApplication::sendEvent(c, &e);
}
static void drag(QPointF a, QPointF b, Qt::MouseButton btn = Qt::LeftButton, Qt::KeyboardModifiers m = Qt::NoModifier) {
    mouse(QEvent::MouseMove, a, btn, m, false);
    mouse(QEvent::MouseButtonPress, a, btn, m, true);
    for (int i = 1; i <= 5; ++i) mouse(QEvent::MouseMove, a + (b - a) * (i / 5.0), btn, m, true);
    mouse(QEvent::MouseButtonRelease, b, btn, m, false);
}
static void click(QPointF a, Qt::MouseButton b = Qt::LeftButton, Qt::KeyboardModifiers m = Qt::NoModifier) {
    mouse(QEvent::MouseButtonPress, a, b, m, true);
    mouse(QEvent::MouseButtonRelease, a, b, m, false);
}
static void key(int k, Qt::KeyboardModifiers m = Qt::NoModifier, const QString &t = QString()) {
    QKeyEvent e(QEvent::KeyPress, k, m, t);
    QApplication::sendEvent(W->canvas(), &e);
}
static QRgb px(int x, int y) { return D()->compositeAt({x, y}); }
static void fresh(QSize s = {400, 300}) {
    W->newDocument(s);
    W->canvas()->setZoom(1);
    App::get()->opt = ToolOptions();
    App::get()->resetColors();
    App::get()->notifyOptions();
}
static bool act(const char *n) { const bool r = W->triggerAction(n); pump(); return r; }
static QImage snap() { return D()->flattened(D()->rect()); }
static QImage photo(QSize s) {
    QImage i(s, QImage::Format_ARGB32);
    for (int y = 0; y < s.height(); ++y)
        for (int x = 0; x < s.width(); ++x)
            i.setPixel(x, y, qRgba((x * 255 / s.width()) ^ ((y / 9) & 15), (y * 255) / s.height(), ((x + y) * 3) & 255, x < 8 ? 100 : 255));
    return i;
}

static void testCore() {
    const QRgb a = qRgb(100, 150, 200), b = qRgb(200, 100, 50);
    CHECK(blendPixel(BlendMode::Normal, a, b) == b);
    CHECK(qRed(blendPixel(BlendMode::Multiply, a, b)) == 78);
    CHECK(blendPixel(BlendMode::Additive, a, b) == qRgb(255, 250, 250));
    CHECK(blendPixel(BlendMode::Difference, a, b) == qRgb(100, 50, 150));
    CHECK(blendPixel(BlendMode::Xor, a, b) == qRgb(100 ^ 200, 150 ^ 100, 200 ^ 50));
    for (int m = 0; m < int(BlendMode::Count); ++m) {
        CHECK(blendPixel(BlendMode(m), a, 0x00123456) == a);        // topo transparente não muda nada
        CHECK(blendPixel(BlendMode(m), 0x00FFFFFF, b) == b);        // fundo transparente mostra o topo
    }
    CHECK(blendPixel(BlendMode::Normal, 0xFF000000, 0xFFFFFFFF, 128) == qRgb(128, 128, 128));

    QPainterPath p;
    p.addRect(10, 10, 20, 20);
    QPainterPath q;
    q.addRect(20, 20, 20, 20);
    const QRect clip(0, 0, 100, 100);
    const Selection s = Selection::fromPath(p, false, clip), t = Selection::fromPath(q, false, clip);
    CHECK(s.bounds == QRect(10, 10, 20, 20));
    CHECK(s.combined(t, SelMode::Add, clip).bounds == QRect(10, 10, 30, 30));
    CHECK(s.combined(t, SelMode::Intersect, clip).bounds == QRect(20, 20, 10, 10));
    CHECK(s.combined(t, SelMode::Subtract, clip).at(25, 25) == 0 && s.combined(t, SelMode::Subtract, clip).at(12, 12) == 255);
    CHECK(s.combined(t, SelMode::Invert, clip).at(25, 25) == 0 && s.combined(t, SelMode::Invert, clip).at(35, 35) == 255);
    // O contorno traçado, quando preenchido, reproduz a máscara (inclusive com furo).
    QPainterPath hole;
    hole.addRect(15, 15, 5, 5);
    const Selection h = s.combined(Selection::fromPath(hole, false, clip), SelMode::Subtract, clip);
    const Selection back = Selection::fromPath(traceMask(h.mask, h.bounds.topLeft()), false, clip);
    CHECK(back.bounds == h.bounds && back.mask == h.mask);

    const QImage img = photo({200, 120});
    for (Resample r : {Resample::NearestNeighbor, Resample::Bilinear, Resample::Bicubic, Resample::Lanczos, Resample::Fant}) {
        QImage flat = newImage({50, 40}, qRgb(10, 120, 240));
        const QImage o = resampleImage(flat, {133, 17}, r);
        bool same = o.size() == QSize(133, 17);
        for (int y = 0; y < o.height(); ++y) for (int x = 0; x < o.width(); ++x) same &= o.pixel(x, y) == qRgb(10, 120, 240);
        CHECK(same);
        CHECK(resampleImage(img, {77, 99}, r).size() == QSize(77, 99));
    }
}

static void testPainting() {
    fresh();
    W->selectTool(ToolId::Paintbrush);
    App::get()->opt.brushSize = 20;
    App::get()->opt.hardness = 100;
    App::get()->setColor(true, qRgb(255, 0, 0));
    App::get()->setColor(false, qRgb(0, 0, 255));
    const QImage blank = snap();
    drag({100, 100}, {200, 100});
    CHECK(px(150, 100) == qRgb(255, 0, 0));
    CHECK(px(150, 108) == qRgb(255, 0, 0));
    CHECK(px(150, 115) == 0xFFFFFFFF);
    drag({100, 150}, {200, 150}, Qt::RightButton);
    CHECK(px(150, 150) == qRgb(0, 0, 255));
    const QImage painted = snap();
    CHECK(D()->history().size() == 2 && D()->isDirty());
    act("Undo");
    CHECK(px(150, 150) == 0xFFFFFFFF && px(150, 100) == qRgb(255, 0, 0));
    act("Undo");
    CHECK(snap() == blank && !D()->isDirty());
    act("Redo");
    act("Redo");
    CHECK(snap() == painted);

    // Um único traço semitransparente não acumula sobre si mesmo.
    fresh();
    W->selectTool(ToolId::Paintbrush);
    App::get()->opt.brushSize = 20;
    App::get()->opt.hardness = 100;
    App::get()->setColor(true, qRgba(0, 0, 0, 128));
    mouse(QEvent::MouseButtonPress, {50, 50}, Qt::LeftButton, {}, true);
    for (int i = 0; i < 4; ++i) { mouse(QEvent::MouseMove, {150, 50}, Qt::LeftButton, {}, true); mouse(QEvent::MouseMove, {50, 50}, Qt::LeftButton, {}, true); }
    mouse(QEvent::MouseButtonRelease, {50, 50}, Qt::LeftButton, {}, false);
    CHECK(qAbs(qRed(px(100, 50)) - 127) <= 1);

    // Pincel macio: centro forte, borda suave.
    fresh();
    W->selectTool(ToolId::Paintbrush);
    App::get()->opt.brushSize = 60;
    App::get()->opt.hardness = 20;
    drag({100, 100}, {250, 100});
    CHECK(qRed(px(170, 100)) < 10);
    CHECK(qRed(px(170, 124)) > qRed(px(170, 110)));

    // Lápis: um pixel, sem suavização. Borracha: deixa transparente.
    fresh();
    W->selectTool(ToolId::Pencil);
    drag({10.5, 10.5}, {50.5, 10.5});
    CHECK(px(30, 10) == 0xFF000000 && px(30, 9) == 0xFFFFFFFF && px(30, 11) == 0xFFFFFFFF);
    W->selectTool(ToolId::Eraser);
    App::get()->opt.brushSize = 30;
    App::get()->opt.hardness = 100;
    drag({100, 100}, {150, 100});
    CHECK(qAlpha(px(120, 100)) == 0);

    // Carimbo e recolorir
    fresh();
    W->selectTool(ToolId::Paintbrush);
    App::get()->opt.brushSize = 20;
    App::get()->opt.hardness = 100;
    App::get()->setColor(true, qRgb(0, 200, 0));
    drag({50, 50}, {60, 50});
    W->selectTool(ToolId::CloneStamp);
    click({55, 50}, Qt::LeftButton, Qt::ControlModifier);
    drag({200, 200}, {205, 200});
    CHECK(px(200, 200) == qRgb(0, 200, 0));
    W->selectTool(ToolId::Recolor);
    App::get()->setColor(false, qRgb(0, 200, 0));
    App::get()->setColor(true, qRgb(200, 0, 200));
    drag({50, 50}, {60, 50});
    CHECK(px(55, 50) == qRgb(200, 0, 200) && px(90, 50) == 0xFFFFFFFF);

    W->selectTool(ToolId::ColorPicker);
    App::get()->opt.pickAfter = 1;
    click({200, 200});
    CHECK(App::get()->primary == qRgb(0, 200, 0));
    CHECK(W->canvas()->tool()->id == ToolId::Recolor); // voltou à ferramenta anterior
}

static void testSelections() {
    fresh();
    W->selectTool(ToolId::RectSelect);
    drag({50, 50}, {150, 120});
    CHECK(D()->s.sel.bounds == QRect(50, 50, 100, 70));
    drag({140, 100}, {200, 200}, Qt::LeftButton, Qt::ControlModifier);
    CHECK(D()->s.sel.bounds == QRect(50, 50, 150, 150));
    drag({50, 50}, {100, 120}, Qt::LeftButton, Qt::AltModifier);
    CHECK(D()->s.sel.at(60, 60) == 0 && D()->s.sel.at(120, 60) == 255);
    drag({50, 50}, {90, 130}, Qt::LeftButton, Qt::ShiftModifier);
    CHECK(D()->s.sel.bounds.width() == D()->s.sel.bounds.height());
    click({300, 20});
    CHECK(D()->s.sel.isEmpty());

    // Pintura respeita a seleção; apagar, preencher, inverter e recortar.
    drag({50, 50}, {150, 150});
    App::get()->setColor(true, qRgb(10, 20, 30));
    act("Fill Selection");
    CHECK(px(50, 50) == qRgb(10, 20, 30) && px(49, 50) == 0xFFFFFFFF && px(149, 149) == qRgb(10, 20, 30) && px(150, 150) == 0xFFFFFFFF);
    W->selectTool(ToolId::Paintbrush);
    App::get()->opt.brushSize = 40;
    App::get()->setColor(true, qRgb(255, 0, 0));
    drag({150, 100}, {160, 100});
    CHECK(px(155, 100) == 0xFFFFFFFF && px(140, 100) != qRgb(10, 20, 30));
    act("Invert Selection");
    CHECK(D()->s.sel.at(100, 100) == 0 && D()->s.sel.at(10, 10) == 255);
    act("Invert Selection");
    act("Crop to Selection");
    CHECK(D()->s.size == QSize(100, 100) && D()->layer().img.size() == QSize(100, 100) && D()->s.sel.isEmpty());
    act("Undo");
    CHECK(D()->s.size == QSize(400, 300) && D()->s.sel.bounds == QRect(50, 50, 100, 100));
    act("Erase Selection");
    CHECK(qAlpha(px(100, 100)) == 0 && px(20, 20) == 0xFFFFFFFF);

    fresh();
    W->selectTool(ToolId::EllipseSelect);
    drag({100, 100}, {200, 200});
    CHECK(D()->s.sel.at(150, 150) == 255 && D()->s.sel.at(102, 102) == 0);
    W->selectTool(ToolId::Lasso);
    mouse(QEvent::MouseButtonPress, {10, 10}, Qt::LeftButton, {}, true);
    for (QPointF p : {QPointF(100, 10), QPointF(100, 100), QPointF(10, 100)}) mouse(QEvent::MouseMove, p, Qt::LeftButton, {}, true);
    mouse(QEvent::MouseButtonRelease, {10, 100}, Qt::LeftButton, {}, false);
    CHECK(D()->s.sel.at(50, 50) == 255 && D()->s.sel.at(150, 150) == 0);

    // Varinha: contíguo x global e tolerância ao vivo
    fresh();
    W->selectTool(ToolId::RectSelect);
    drag({50, 50}, {100, 100});
    App::get()->setColor(true, qRgb(200, 0, 0));
    act("Fill Selection");
    drag({200, 50}, {250, 100});
    act("Fill Selection");
    act("Deselect");
    W->selectTool(ToolId::MagicWand);
    click({75, 75});
    CHECK(D()->s.sel.bounds == QRect(50, 50, 50, 50) && W->canvas()->tool()->pending());
    key(Qt::Key_Return);
    CHECK(!W->canvas()->tool()->pending() && D()->history().back().name == "Magic Wand");
    click({75, 75}, Qt::LeftButton, Qt::ShiftModifier);
    CHECK(D()->s.sel.bounds == QRect(50, 50, 200, 50));
    act("Undo");
    CHECK(D()->s.sel.bounds == QRect(50, 50, 50, 50));
    click({75, 75});
    App::get()->opt.tolerance = 100;
    App::get()->notifyOptions();
    CHECK(D()->s.sel.bounds == D()->rect());
}

static void testMove() {
    fresh();
    W->selectTool(ToolId::RectSelect);
    drag({50, 50}, {100, 100});
    App::get()->setColor(true, qRgb(200, 0, 0));
    act("Fill Selection");
    const QImage before = snap();
    W->selectTool(ToolId::MovePixels);
    drag({75, 75}, {175, 85});
    CHECK(px(175, 85) == qRgb(200, 0, 0) && qAlpha(px(75, 75)) == 0);
    CHECK(D()->s.sel.bounds == QRect(150, 60, 50, 50));
    drag({175, 85}, {275, 185});
    CHECK(px(275, 185) == qRgb(200, 0, 0) && px(175, 85) == 0xFFFFFFFF); // o que estava embaixo volta
    act("Undo");
    CHECK(px(175, 85) == qRgb(200, 0, 0) && px(275, 185) == 0xFFFFFFFF);
    act("Redo");
    CHECK(px(275, 185) == qRgb(200, 0, 0));
    act("Undo");
    act("Undo");
    CHECK(snap() == before && D()->s.sel.bounds == QRect(50, 50, 50, 50) && !W->canvas()->tool()->pending());
    // Escala pelo canto inferior direito
    drag({100, 100}, {150, 150});
    CHECK(D()->s.sel.bounds == QRect(50, 50, 100, 100));
    CHECK(px(140, 140) == qRgb(200, 0, 0));
    key(Qt::Key_Return);
    CHECK(D()->history().back().name == "Move Selected Pixels");
    act("Undo");
    CHECK(snap() == before);
    // Rotação com o botão direito e cópia com Ctrl
    drag({99, 75}, {75, 99}, Qt::RightButton);
    CHECK(W->canvas()->tool()->pending());
    key(Qt::Key_Return);
    CHECK(px(75, 75) == qRgb(200, 0, 0));
    act("Undo");
    drag({75, 75}, {175, 75}, Qt::LeftButton, Qt::ControlModifier);
    CHECK(px(75, 75) == qRgb(200, 0, 0) && px(175, 75) == qRgb(200, 0, 0));
    key(Qt::Key_Return);
    // Setas do teclado e mover só o contorno
    const QRect b = D()->s.sel.bounds;
    key(Qt::Key_Right);
    CHECK(D()->s.sel.bounds == b.translated(1, 0));
    W->selectTool(ToolId::MoveSelection);
    const QImage im = snap();
    drag({175, 75}, {195, 95});
    CHECK(D()->s.sel.bounds == b.translated(21, 20) && snap() == im);
    act("Undo");
    CHECK(D()->s.sel.bounds == b.translated(1, 0));
}

static void testClipboard() {
    fresh();
    W->selectTool(ToolId::EllipseSelect);
    drag({50, 50}, {110, 110});
    App::get()->setColor(true, qRgb(0, 120, 60));
    act("Fill Selection");
    act("Copy");
    act("Deselect");
    act("Add New Layer");
    const QImage before = snap();
    act("Paste");
    CHECK(W->canvas()->tool()->id == ToolId::MovePixels && D()->s.sel.bounds == QRect(50, 50, 60, 60));
    CHECK(D()->layer().img.pixel(80, 80) == qRgb(0, 120, 60) && qAlpha(D()->layer().img.pixel(51, 51)) == 0);
    drag({80, 80}, {280, 180});
    CHECK(D()->layer().img.pixel(280, 180) == qRgb(0, 120, 60) && qAlpha(D()->layer().img.pixel(80, 80)) == 0);
    act("Undo");
    CHECK(D()->layer().img.pixel(80, 80) == qRgb(0, 120, 60));
    act("Undo");
    CHECK(snap() == before && D()->s.sel.isEmpty());
    act("Paste into New Layer");
    CHECK(D()->s.layers.size() == 3 && D()->s.active == 2);
    act("Undo");
    CHECK(D()->s.layers.size() == 2);
    act("Paste into New Image");
    CHECK(D()->s.size == QSize(60, 60) && D()->isDirty());
    act("Copy Merged");
    act("Select All");
    act("Cut");
    CHECK(qAlpha(px(30, 30)) == 0);
}

static void testLive() {
    // Formas
    fresh();
    W->selectTool(ToolId::Shapes);
    App::get()->opt.drawType = 2;
    App::get()->opt.brushSize = 4;
    App::get()->setColor(true, qRgb(0, 0, 0));
    App::get()->setColor(false, qRgb(255, 200, 0));
    const QImage blank = snap();
    drag({100, 100}, {200, 180});
    CHECK(px(150, 140) == qRgb(255, 200, 0) && px(100, 140) == qRgb(0, 0, 0) && W->canvas()->tool()->pending());
    drag({200, 180}, {250, 220}); // alça do canto
    CHECK(px(240, 210) == qRgb(255, 200, 0));
    act("Undo");
    CHECK(px(240, 210) == 0xFFFFFFFF && px(150, 140) == qRgb(255, 200, 0));
    App::get()->setColor(false, qRgb(1, 2, 3)); // mudar a cor refaz a forma
    CHECK(px(150, 140) == qRgb(1, 2, 3));
    key(Qt::Key_Return);
    CHECK(D()->history().back().name == "Rectangle");
    act("Undo");
    CHECK(snap() == blank);
    for (int i = 0; i < shapeNames().size(); ++i) {
        App::get()->opt.shape = i;
        drag({50, 50}, {250, 200});
        CHECK(snap() != blank);
        const QRectF b = shapePath(i, QRectF(50, 50, 200, 150), 10).boundingRect();
        CHECK(QRectF(49, 49, 202, 152).contains(b));
        W->canvas()->tool()->cancel();
        CHECK(snap() == blank);
    }
    // Linha com todas as pontas
    W->selectTool(ToolId::LineCurve);
    App::get()->opt.brushSize = 3;
    for (int cap = 0; cap < 4; ++cap) {
        App::get()->opt.startCap = App::get()->opt.endCap = cap;
        App::get()->opt.dash = cap;
        drag({50, 50}, {250, 60});
        CHECK(W->canvas()->tool()->pending() && snap() != blank);
        W->canvas()->tool()->cancel();
    }
    App::get()->opt = ToolOptions();
    App::get()->opt.brushSize = 5;
    drag({50, 100}, {350, 100});
    CHECK(px(200, 100) == 0xFF000000);
    drag({150, 100}, {150, 200}); // dobra a curva
    CHECK(px(150, 199) == 0xFF000000);
    W->selectTool(ToolId::Pan); // trocar de ferramenta conclui
    CHECK(D()->history().back().name == "Line / Curve");

    // Gradiente
    fresh();
    W->selectTool(ToolId::Gradient);
    for (int t = 0; t < 7; ++t) {
        App::get()->opt.gradType = t;
        for (int r = 0; r < 3; ++r) { App::get()->opt.gradRepeat = r; drag({100, 150}, {300, 150}); CHECK(W->canvas()->tool()->pending()); W->canvas()->tool()->cancel(); }
    }
    App::get()->opt.gradType = App::get()->opt.gradRepeat = 0;
    drag({0, 150}, {400, 150});
    CHECK(qRed(px(2, 100)) < 8 && qAbs(qRed(px(200, 100)) - 128) < 4 && qRed(px(398, 100)) > 248);
    App::get()->opt.gradAlpha = true;
    App::get()->notifyOptions();
    CHECK(qAlpha(px(5, 10)) > qAlpha(px(395, 10)));
    W->canvas()->tool()->cancel();

    // Balde: preenche, ajusta e respeita a seleção
    fresh();
    W->selectTool(ToolId::RectSelect);
    drag({100, 100}, {200, 200});
    W->selectTool(ToolId::PaintBucket);
    App::get()->setColor(true, qRgb(9, 99, 199));
    click({150, 150});
    CHECK(px(150, 150) == qRgb(9, 99, 199) && px(50, 50) == 0xFFFFFFFF);
    act("Undo");
    CHECK(px(150, 150) == 0xFFFFFFFF);
    click({150, 150}, Qt::RightButton);
    key(Qt::Key_Escape);

    // Texto, com letras que são atalhos e acento vindo do método de entrada
    fresh();
    W->selectTool(ToolId::Text);
    App::get()->opt.fontSize = 36;
    const QImage b2 = snap();
    click({50, 100});
    for (QChar ch : QString("Sx")) key(ch.toUpper().unicode(), Qt::NoModifier, QString(ch));
    CHECK(W->canvas()->tool()->id == ToolId::Text && snap() != b2);
    const QImage two = snap();
    QInputMethodEvent ime;
    ime.setCommitString("ã");
    QApplication::sendEvent(W->canvas(), &ime);
    CHECK(snap() != two);
    key(Qt::Key_Backspace);
    CHECK(snap() == two);
    QKeyEvent so(QEvent::ShortcutOverride, Qt::Key_Delete, Qt::NoModifier);
    so.ignore();
    QApplication::sendEvent(W->canvas(), &so);
    CHECK(so.isAccepted()); // Delete edita o texto em vez de apagar a seleção
    key(Qt::Key_Return);
    key(Qt::Key_A, Qt::NoModifier, "a");
    key(Qt::Key_Home);
    key(Qt::Key_Up);
    key(Qt::Key_A, Qt::ControlModifier);
    key(Qt::Key_Delete);
    CHECK(snap() == b2);
    act("Undo");
    CHECK(snap() != b2);
    key(Qt::Key_Escape);
    CHECK(D()->history().size() == 1 && D()->history().back().name == "Text");
    for (int aa = 0; aa < 3; ++aa) { App::get()->opt.textAA = aa; App::get()->opt.align = aa; click({200, 200}); key(Qt::Key_W, Qt::NoModifier, "w"); key(Qt::Key_Escape); }
    CHECK(D()->history().size() == 4);
    click({10, 10}); // sem digitar nada, não deixa rastro
    W->selectTool(ToolId::Pan);
    CHECK(D()->history().size() == 4);
}

static void testLayers() {
    fresh();
    App::get()->setColor(true, qRgb(0, 0, 200));
    act("Add New Layer");
    CHECK(D()->s.layers.size() == 2 && D()->s.active == 1);
    W->selectTool(ToolId::RectSelect);
    drag({10, 10}, {50, 50});
    act("Fill Selection");
    act("Deselect");
    CHECK(px(20, 20) == qRgb(0, 0, 200) && D()->s.layers[0].img.pixel(20, 20) == 0xFFFFFFFF);
    act("Duplicate Layer");
    act("Move Layer Down");
    CHECK(D()->s.active == 1 && D()->s.layers[1].name.endsWith("copy"));
    act("Undo");
    CHECK(D()->s.layers[2].name.endsWith("copy"));
    act("Merge Layer Down");
    CHECK(D()->s.layers.size() == 2);
    const QImage im = snap();
    act("Flip Layer Horizontal");
    CHECK(px(379, 20) == qRgb(0, 0, 200) && px(20, 20) == 0xFFFFFFFF);
    act("Flip Layer Horizontal");
    CHECK(snap() == im);
    for (const char *n : {"Rotate 90° Clockwise", "Rotate 90° Counter-clockwise"}) act(n);
    CHECK(snap() == im && D()->s.size == QSize(400, 300));
    act("Rotate 90° Clockwise");
    CHECK(D()->s.size == QSize(300, 400) && px(279, 20) == qRgb(0, 0, 200));
    act("Flatten");
    CHECK(D()->s.layers.size() == 1);
    while (D()->canUndo()) act("Undo");
    CHECK(D()->s.size == QSize(400, 300) && D()->s.layers.size() == 1 && px(20, 20) == 0xFFFFFFFF);
    while (D()->canRedo()) act("Redo");
    CHECK(D()->s.size == QSize(300, 400) && px(279, 20) == qRgb(0, 0, 200));
    act("Add New Layer");
    act("Delete Layer");
    CHECK(D()->s.layers.size() == 1 && !act("Delete Layer"));
}

static void testEffects() {
    const QImage src = photo({160, 120});
    int changed = 0, n = 0;
    QStringList same;
    for (const Effect &e : allEffects()) {
        EffectCtx c;
        c.src = src;
        c.sel = src.rect();
        c.p = e.defaults();
        c.primary = 0xFF203040;
        c.secondary = 0xFFE0D0C0;
        const QImage o = runEffect(e, c, {});
        ++n;
        CHECK(o.size() == src.size());
        if (o != src) ++changed; else same << e.name;
        // Extremos dos controles não podem travar nem gerar imagem inválida.
        for (bool hi : {false, true}) {
            EffectCtx x = c;
            x.src = photo({40, 30});
            x.sel = QRect(5, 5, 30, 20);
            for (const Param &p : e.params)
                if (p.kind == Param::Int) x.p[p.id] = int(hi ? p.max : p.min);
                else if (p.kind == Param::Double || p.kind == Param::Angle) x.p[p.id] = hi ? p.max : p.min;
            QPainterPath path;
            path.addEllipse(5, 5, 30, 20);
            const QImage r = runEffect(e, x, Selection::fromPath(path, true));
            CHECK(r.size() == x.src.size() && r.pixel(0, 0) == x.src.pixel(0, 0)); // fora da seleção não muda
        }
    }
    printf("efeitos: %d, com mudança nos valores padrão: %d; neutros por padrão: %s\n", n, changed, qPrintable(same.join(", ")));

    EffectCtx c;
    c.src = newImage({64, 64}, qRgb(120, 60, 30));
    c.sel = c.src.rect();
    c.p = {{"radius", 10.0}};
    CHECK(runEffect(*findEffect("Gaussian Blur"), c, {}) == c.src); // cor chapada continua igual
    c.p = {};
    CHECK(runEffect(*findEffect("Invert Colors"), c, {}).pixel(5, 5) == qRgb(135, 195, 225));
    c.p = {{"r", 2}, {"g", 2}, {"b", 2}};
    CHECK(runEffect(*findEffect("Posterize"), c, {}).pixel(5, 5) == qRgb(0, 0, 0));

    // O executor em segundo plano dá o mesmo resultado e pode ser cancelado.
    const Effect &tw = *findEffect("Twist");
    c.src = src;
    c.sel = src.rect();
    c.p = tw.defaults();
    EffectRunner r;
    r.start(tw, c, {});
    r.start(tw, c, {});
    r.waitForFinished();
    CHECK(!r.running() && r.result() == runEffect(tw, c, {}));

    // Diálogos: cancelar não altera nada; OK grava um passo no histórico.
    fresh({160, 120});
    W->applyEffect(*findEffect("Clouds"), findEffect("Clouds")->defaults());
    const QImage base = snap();
    for (const Effect &e : allEffects()) {
        if (e.params.isEmpty() && e.dialog.isEmpty()) continue;
        EffectDialog d(e, D(), W);
        d.show();
        pump(30);
        d.reject();
        CHECK(snap() == base);
    }
    {
        EffectDialog d(rotateZoomEffect(), D(), W);
        d.params["angle"] = 45.0;
        d.accept();
        CHECK(d.result().size() == base.size());
        CHECK(snap() == base);
    }
    W->applyEffect(*findEffect("Emboss"), findEffect("Emboss")->defaults());
    CHECK(D()->history().back().name == "Emboss" && snap() != base);
    act("Undo");
    CHECK(snap() == base);
    CHECK(act("Repeat Last Effect") && snap() != base);
}

static void testFiles() {
    QTemporaryDir dir;
    const QImage src = photo({97, 61});
    QImage solid = src;
    for (int y = 0; y < solid.height(); ++y) for (int x = 0; x < solid.width(); ++x) solid.setPixel(x, y, solid.pixel(x, y) | 0xFF000000);
    for (const FileType &t : saveTypes()) {
        const bool alpha = t.fmt == "png" || t.fmt == "ora";
        DocState st;
        st.size = src.size();
        st.dpi = 150;
        Layer l;
        l.name = "Background";
        l.img = alpha ? src : solid;
        st.layers = {l};
        Document d(st);
        const QString path = dir.filePath("a." + t.exts[0]);
        QString err;
        QVariantMap opts = defaultSaveOptions(t.fmt);
        if (t.fmt == "webp") opts["lossless"] = true;
        const bool saved = saveDocument(&d, path, t.fmt, opts, &err);
        if (!saved) printf("salvar %s: %s\n", t.fmt.constData(), qPrintable(err));
        CHECK(saved);
        DocState in;
        QByteArray fmt;
        const bool loaded = loadImage(path, &in, &fmt, &err);
        if (!loaded) { printf("abrir %s: %s\n", t.fmt.constData(), qPrintable(err)); }
        CHECK(loaded);
        if (!loaded) continue;
        CHECK(in.size == src.size());
        const QSet<QByteArray> exact{"ora", "png", "bmp", "tiff", "webp", "tga", "ico", "qoi", "ppm"};
        if (exact.contains(t.fmt)) { const bool eq = in.layers[0].img == (alpha ? src : solid); if (!eq) printf("pixels diferentes em %s\n", t.fmt.constData()); CHECK(eq); }
        if (t.fmt == "png" || t.fmt == "ora") CHECK(qAbs(in.dpi - 150) < 1);
    }
    // OpenRaster com camadas e propriedades
    Document d({50, 40});
    Layer l;
    l.id = d.nextLayerId();
    l.name = "Céu & <nuvens>";
    l.visible = false;
    l.opacity = 77;
    l.mode = BlendMode::Reflect;
    l.img = photo({50, 40});
    d.s.layers << l;
    d.s.active = 1;
    const QByteArray ora = encodeOra(d.s, d.flattened(d.rect()));
    DocState in;
    QString err;
    CHECK(loadOra(ora, &in, &err));
    CHECK(in.layers.size() == 2 && in.active == 1 && in.layers[1].name == l.name && !in.layers[1].visible &&
          in.layers[1].opacity == 77 && in.layers[1].mode == BlendMode::Reflect && in.layers[1].img == l.img);
    QFile keep(dir.filePath("camadas.ora"));
    CHECK(keep.open(QIODevice::WriteOnly) && keep.write(ora) == ora.size());
    keep.close();
    // Arquivos cortados ou corrompidos são recusados sem travar.
    for (int cut : {0, 10, 100, int(ora.size()) / 2, int(ora.size()) - 5}) { DocState x; CHECK(!loadOra(ora.left(cut), &x, &err)); }
    for (int i = 0; i < 300; ++i) { QByteArray bad = ora; bad[QRandomGenerator::global()->bounded(int(bad.size()))] = char(i); DocState x; loadOra(bad, &x, &err); }
    // DEFLATE conferido contra o zlib do Qt (dados repetitivos, aleatórios e vazios)
    for (int k = 0; k < 40; ++k) {
        QByteArray raw(k * 997, Qt::Uninitialized);
        for (int i = 0; i < raw.size(); ++i) raw[i] = char(k % 3 == 0 ? i / 50 : k % 3 == 1 ? int(QRandomGenerator::global()->bounded(256)) : (i * i) >> 7);
        const QByteArray z = qCompress(raw, k % 10);
        QByteArray out;
        if (z.size() < 10) { printf("k=%d: qCompress devolveu %d bytes para %d de entrada\n", k, int(z.size()), int(raw.size())); continue; }
        CHECK(inflateRaw(reinterpret_cast<const uchar *>(z.constData()) + 6, z.size() - 10, raw.size(), &out) && out == raw);
    }
    // GIF: ida e volta com vários tamanhos de paleta e transparência
    for (int colors : {2, 3, 4, 16, 17, 255, 256}) {
        QImage big(333, 257, QImage::Format_ARGB32);
        for (int y = 0; y < big.height(); ++y) for (int x = 0; x < big.width(); ++x)
            big.setPixel(x, y, (x * 7 + y * 13) % 97 < 5 ? 0x00FFFFFF : qRgb(int(QRandomGenerator::global()->bounded(256)), x & 255, y & 255));
        const QImage q = quantizeImage(big, colors, 1);
        CHECK(q.colorCount() <= colors);
        const QImage back = QImage::fromData(encodeGif(q), "GIF").convertToFormat(QImage::Format_ARGB32);
        const QImage want = q.convertToFormat(QImage::Format_ARGB32);
        bool eq = back.size() == want.size();
        for (int y = 0; eq && y < want.height(); ++y) for (int x = 0; x < want.width(); ++x)
            if (qAlpha(want.pixel(x, y)) != qAlpha(back.pixel(x, y)) || (qAlpha(want.pixel(x, y)) && want.pixel(x, y) != back.pixel(x, y))) eq = false;
        CHECK(eq);
    }
    // Pelo aplicativo
    const QString p = dir.filePath("abrir.png");
    src.save(p);
    W->openFiles({p});
    CHECK(D()->path == p && D()->s.size == src.size() && !D()->isDirty() && App::get()->recent.value(0) == p);
    const int cnt = int(W->findChildren<Document *>().size());
    W->openFiles({p});
    CHECK(int(W->findChildren<Document *>().size()) == cnt); // não abre duas vezes
}

static void testUi(const QString &shots) {
    // Todo ícone precisa ser XML válido e desenhar alguma coisa.
    for (const QString &n : iconNames()) {
        QXmlStreamReader x("<svg>" + iconBody(n) + "</svg>");
        while (!x.atEnd()) x.readNext();
        if (x.hasError()) printf("ícone %s: %s\n", qPrintable(n), qPrintable(x.errorString()));
        CHECK(!x.hasError());
        const QImage im = iconPixmap(n, 32).toImage().convertToFormat(QImage::Format_ARGB32);
        int filled = 0;
        for (int y = 0; y < 32; ++y) for (int k = 0; k < 32; ++k) filled += qAlpha(im.pixel(k, y)) > 60;
        if (filled < 20) printf("ícone %s quase vazio (%d)\n", qPrintable(n), filled);
        CHECK(filled >= 20);
    }
    for (const ToolInfo &t : toolInfos()) CHECK(iconNames().contains(t.icon));
    for (const Effect &e : allEffects()) CHECK(e.icon.isEmpty() || iconNames().contains(e.icon));
    fresh({800, 600});
    W->resize(1280, 800);
    pump(50);
    W->canvas()->fitWindow();
    // Âncora do zoom: o ponto sob o mouse não sai do lugar.
    const QPointF anchor(400, 300), before = W->canvas()->toDoc(anchor);
    W->canvas()->zoomIn(anchor);
    const QPointF after = W->canvas()->toDoc(anchor);
    CHECK(qAbs(before.x() - after.x()) < 1.5 && qAbs(before.y() - after.y()) < 1.5);
    W->canvas()->fitWindow();
    // Teclas de ferramenta alternam dentro do grupo
    W->selectTool(ToolId::Paintbrush);
    key(Qt::Key_S);
    CHECK(W->canvas()->tool()->id == ToolId::RectSelect);
    key(Qt::Key_S);
    CHECK(W->canvas()->tool()->id == ToolId::Lasso);
    key(Qt::Key_B);
    App::get()->resetColors();
    key(Qt::Key_X);
    CHECK(App::get()->primary == 0xFFFFFFFF);
    key(Qt::Key_D);
    const int bs = App::get()->opt.brushSize;
    key(Qt::Key_BracketRight);
    CHECK(App::get()->opt.brushSize == bs + 1);
    // Nenhum atalho repetido
    QHash<QString, QString> seen;
    for (QAction *a : W->findChildren<QAction *>())
        for (const QKeySequence &k : a->shortcuts()) {
            const QString ks = k.toString();
            if (seen.contains(ks)) { printf("atalho repetido %s: %s / %s\n", qPrintable(ks), qPrintable(seen[ks]), qPrintable(a->text())); CHECK(false); }
            seen[ks] = a->text();
        }
    if (shots.isEmpty()) return;

    // Cena para as capturas de tela
    W->applyEffect(*findEffect("Clouds"), findEffect("Clouds")->defaults());
    act("Add New Layer");
    App::get()->opt.drawType = 2;
    App::get()->opt.brushSize = 6;
    App::get()->opt.shape = 13;
    App::get()->setColor(true, qRgb(30, 60, 140));
    App::get()->setColor(false, qRgb(255, 190, 40));
    W->selectTool(ToolId::Shapes);
    drag({430, 120}, {640, 320});
    key(Qt::Key_Return);
    W->selectTool(ToolId::Text);
    App::get()->opt.fontSize = 48;
    App::get()->opt.bold = true;
    App::get()->notifyOptions();
    click({230, 400});
    for (QChar ch : QString("Olá, Debian!")) key(ch.toUpper().unicode(), Qt::NoModifier, QString(ch));
    key(Qt::Key_Escape);
    W->selectTool(ToolId::EllipseSelect);
    drag({250, 130}, {400, 280});
    pump(700);
    W->grab().save(shots + "/01-selecao.png");
    W->selectTool(ToolId::Shapes);
    act("Deselect");
    App::get()->opt.shape = 15;
    App::get()->notifyOptions();
    drag({260, 450}, {480, 560});
    pump(700);
    W->grab().save(shots + "/02-formas.png");
    key(Qt::Key_Return);
    App::get()->theme = 2;
    App::get()->rulers = true;
    App::get()->pixelGrid = true;
    App::get()->applyTheme();
    App::get()->notifyView();
    W->selectTool(ToolId::Paintbrush);
    W->canvas()->setZoom(8);
    pump(700);
    W->grab().save(shots + "/03-escuro-grade.png");
    App::get()->theme = 1;
    App::get()->rulers = App::get()->pixelGrid = false;
    App::get()->applyTheme();
    App::get()->notifyView();
    W->canvas()->fitWindow();
    for (const char *n : {"Gaussian Blur", "Curves", "Levels", "Twist", "Emboss", "Drop Shadow"}) {
        EffectDialog d(*findEffect(n), D(), W);
        d.show();
        pump(500);
        d.grab().save(shots + "/fx-" + QString(n).remove(' ') + ".png");
        if (QString(n) == "Twist") W->grab().save(shots + "/04-previa-twist.png");
        d.reject();
    }
    auto shot = [&](QDialog &d, const char *n) { d.show(); pump(900); d.grab().save(shots + "/" + n); d.close(); };
    { ResizeDialog d({800, 600}, 96, true, 4, W); shot(d, "dlg-canvas.png"); }
    { ResizeDialog d({800, 600}, 96, false, 4, W); shot(d, "dlg-resize.png"); }
    { NewImageDialog d({800, 600}, 96, W); shot(d, "dlg-new.png"); }
    { SettingsDialog d(W); shot(d, "dlg-settings.png"); }
    { D()->begin(); LayerDialog d(D(), 1, W); shot(d, "dlg-layer.png"); D()->cancelEdit(); }
    { SaveConfigDialog d(snap(), *typeForFormat("jpeg"), defaultSaveOptions("jpeg"), W); shot(d, "dlg-save.png"); }
}

// Responde ao próximo diálogo modal assim que ele abrir.
static int answered = 0;
static void answer(bool accept, std::function<void(QDialog *)> before = nullptr) {
    QTimer::singleShot(150, W, [=] {
        auto *d = currentDialog();
        if (!d) { printf("nenhum diálogo aberto\n"); CHECK(false); return; }
        ++answered;
        if (before) before(d);
        if (accept) d->accept(); else d->reject();
    });
}
static int docCount() { return int(W->findChildren<Document *>().size()); }
static void drain() { pump(20); QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete); }

// Com um diálogo aberto, a janela principal não responde, mas sem ser "modal"
// para o gerenciador de janelas (senão o KWin escurece a imagem).
static void testModal() {
    fresh();
    W->selectTool(ToolId::Paintbrush);
    App::get()->opt.brushSize = 20;
    const QImage before = snap();
    const int steps = int(D()->history().size()), docs = int(W->findChildren<Document *>().size());
    bool checked = false;
    QTimer::singleShot(150, W, [&] {
        QDialog *d = currentDialog();
        CHECK(d && d->isVisible() && !d->isModal() && d->windowModality() == Qt::NonModal);
        CHECK(!QApplication::activeModalWidget());
        drag({100, 100}, {200, 100});
        key(Qt::Key_S);
        key(Qt::Key_X);
        QShortcutEvent sc(QKeySequence("Ctrl+A"), 0);
        QAction *all = nullptr;
        for (QAction *a : W->findChildren<QAction *>()) if (a->text() == "Select All") all = a;
        CHECK(all != nullptr);
        if (all) QApplication::sendEvent(all, &sc);
        QWheelEvent wh({200, 200}, W->canvas()->mapToGlobal(QPointF(200, 200)), {}, {0, 120}, Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
        const double z = W->canvas()->zoom();
        QApplication::sendEvent(W->canvas(), &wh);
        CHECK(W->canvas()->zoom() == z);
        CHECK(!W->close() && W->isVisible());
        CHECK(snap() == before && D()->s.sel.isEmpty() && int(D()->history().size()) == steps);
        CHECK(W->canvas()->tool()->id == ToolId::Paintbrush && App::get()->primary == 0xFF000000);
        // O próprio diálogo funciona, e um segundo por cima bloqueia o primeiro.
        QSpinBox *sp = nullptr; // o primeiro (porcentagem) começa desativado
        for (auto *x : d->findChildren<QSpinBox *>()) if (!sp && x->isEnabled()) sp = x;
        CHECK(sp != nullptr);
        sp->setFocus();
        sp->selectAll();
        QKeyEvent k7(QEvent::KeyPress, Qt::Key_7, Qt::NoModifier, "7");
        QApplication::sendEvent(sp, &k7);
        CHECK(sp->value() == 7);
        QTimer::singleShot(100, W, [&] {
            CHECK(currentDialog() != d && qobject_cast<QMessageBox *>(currentDialog()));
            QKeyEvent k8(QEvent::KeyPress, Qt::Key_8, Qt::NoModifier, "8");
            QApplication::sendEvent(sp, &k8);
            CHECK(sp->value() == 7);
            qobject_cast<QMessageBox *>(currentDialog())->button(QMessageBox::Yes)->click();
        });
        CHECK(showMessage(d, QMessageBox::Question, "Teste", "Teste", QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes);
        CHECK(currentDialog() == d);
        checked = true;
        d->reject();
    });
    act("Resize...");
    CHECK(checked && !currentDialog() && int(W->findChildren<Document *>().size()) == docs);
    drag({100, 100}, {200, 100}); // depois de fechar, tudo volta a responder
    CHECK(snap() != before);
}

// Roda primeiro: estado de um aplicativo recém-aberto, com uma só imagem vazia.

// Fecha as imagens destes arquivos sem perguntar nada.
static void closeFiles(const QStringList &paths) {
    auto *strip = W->findChild<ImageStrip *>();
    for (int i = int(W->documents().size()) - 1; i >= 0; --i) {
        Document *d = W->documents()[i];
        if (!paths.contains(d->path)) continue;
        d->markSaved();
        emit strip->chosen(i);
        W->triggerAction("Close");
        drain();
    }
}

// Ordenação das miniaturas: arrastar e menu do botão direito.
static void testStrip() {
    QTemporaryDir dir;
    const QStringList names{"b10.png", "a2.png", "b9.png"};
    const QStringList sizes{"30x30", "50x50", "10x10"};
    QStringList paths;
    for (int i = 0; i < 3; ++i) {
        const QString p = dir.filePath(names[i]);
        const QStringList wh = sizes[i].split('x');
        photo({wh[0].toInt(), wh[1].toInt()}).save(p);
        QFile f(p);
        f.open(QIODevice::ReadWrite);
        f.setFileTime(QDateTime::currentDateTime().addSecs(-1000 + i * 100), QFileDevice::FileModificationTime);
        paths << p;
    }
    W->openFiles(paths);
    auto order = [&] { // só as imagens deste teste; as sem arquivo ficam no fim
        QStringList l;
        for (Document *d : W->documents()) if (d->path.startsWith(dir.path())) l << QFileInfo(d->path).fileName();
        return l.join(' ');
    };
    CHECK(order() == "b10.png a2.png b9.png");
    auto *strip = W->findChild<ImageStrip *>();
    Document *cur = D();
    emit strip->sortRequested(1);
    CHECK(order() == "a2.png b9.png b10.png" && D() == cur); // ordem natural, mantém a imagem atual
    emit strip->sortRequested(3);
    CHECK(order() == "b9.png a2.png b10.png");
    emit strip->sortRequested(4);
    CHECK(order() == "b10.png a2.png b9.png");
    emit strip->sortRequested(5);
    CHECK(order() == "a2.png b10.png b9.png");
    // Uma imagem nova entra já na ordem escolhida
    emit strip->sortRequested(1);
    const QString c = dir.filePath("a10.png");
    photo({20, 20}).save(c);
    W->openFiles({c});
    CHECK(order() == "a2.png a10.png b9.png b10.png" && D()->path == c);
    // Arrastar a primeira para depois da terceira (com o mouse) volta ao modo manual
    auto index = [&](const QString &n) { for (int i = 0; i < W->documents().size(); ++i) if (W->documents()[i]->path == dir.filePath(n)) return i; return -1; };
    const int first = index("a2.png"), after = index("b9.png") + 1; // a2 vai para logo depois de b9
    auto send = [&](QEvent::Type t, double x, Qt::MouseButtons bs) {
        QMouseEvent e(t, QPointF(x, 30), strip->mapToGlobal(QPointF(x, 30)), Qt::LeftButton, bs, Qt::NoModifier);
        QApplication::sendEvent(strip, &e);
    };
    QWheelEvent wh(QPointF(10, 30), strip->mapToGlobal(QPointF(10, 30)), {}, QPoint(0, 100000), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(strip, &wh); // rola até o começo
    send(QEvent::MouseButtonPress, first * 62 + 30, Qt::LeftButton);
    for (int k = 1; k <= 6; ++k) send(QEvent::MouseMove, first * 62 + 30 + k * (after - first) * 62 / 6.0 - 28, Qt::LeftButton);
    send(QEvent::MouseButtonRelease, after * 62 + 2, Qt::NoButton);
    CHECK(order() == "a10.png b9.png a2.png b10.png" && App::get()->stripSort == 0);
    closeFiles(paths + QStringList{c});
    App::get()->stripSort = 0;
}

// Linguagem de comandos (CLI e macros).
static void testCommands() {
    DocState st;
    st.size = {200, 100};
    Layer l;
    l.name = "Background";
    l.img = photo(st.size);
    st.layers = {l};
    Document d(st);
    CommandCtx ctx;
    QString err;
    CHECK(splitCommand(R"(effect "Gaussian Blur" radius=4 x="a \"b\"")") == QStringList({"effect", "Gaussian Blur", "radius=4", "x=a \"b\""}));
    CHECK(runCommands(&d, {"resize 50%", "# comentário", "", "rotate 90"}, ctx, &err) && d.s.size == QSize(50, 100));
    CHECK(runCommand(&d, "resize 100 auto resample=nearest", ctx, &err) && d.s.size == QSize(100, 200));
    CHECK(runCommand(&d, "canvas-size 120 220 anchor=top-left background=#00FF00", ctx, &err) && d.s.size == QSize(120, 220));
    CHECK(d.compositeAt({115, 215}) == qRgb(0, 255, 0) && d.compositeAt({5, 5}) != qRgb(0, 255, 0));
    CHECK(runCommand(&d, "select 10 10 20 20", ctx, &err) && d.s.sel.bounds == QRect(10, 10, 20, 20));
    CHECK(runCommand(&d, "fill red", ctx, &err) && d.compositeAt({15, 15}) == qRgb(255, 0, 0) && d.compositeAt({5, 5}) != qRgb(255, 0, 0));
    CHECK(runCommand(&d, "crop", ctx, &err) && d.s.size == QSize(20, 20) && d.s.sel.isEmpty());
    CHECK(runCommands(&d, {"layer-add", "colors #0000FF", "fill", "layer-merge-down"}, ctx, &err) && d.s.layers.size() == 1 && d.compositeAt({3, 3}) == qRgb(0, 0, 255));
    CHECK(runCommand(&d, "effect \"invert colors\"", ctx, &err) && d.compositeAt({3, 3}) == qRgb(255, 255, 0));
    CHECK(runCommand(&d, "crop 5 5 10 8", ctx, &err) && d.s.size == QSize(10, 8));
    // Camadas, área de transferência, cores e transparência
    {
        Document e(st);
        CommandCtx c;
        CHECK(runCommands(&e, {"select 0 0 50 40", "copy", "deselect", "paste-layer 100 50 name=Copia"}, c, &err));
        CHECK(e.s.layers.size() == 2 && e.layer().name == "Copia" && e.s.active == 1 && e.s.sel.bounds == QRect(100, 50, 50, 40));
        CHECK(e.layer().img.pixel(110, 60) == l.img.pixel(10, 10) && qAlpha(e.layer().img.pixel(10, 10)) == 0);
        CHECK(runCommand(&e, "layer-props opacity=50% blend=\"color burn\" name=\"Meio termo\"", c, &err));
        CHECK(e.layer().opacity == 128 && e.layer().mode == BlendMode::ColorBurn && e.layer().name == "Meio termo");
        CHECK(runCommand(&e, "layer-props layer=bottom visible=false", c, &err) && !e.s.layers[0].visible && e.s.active == 1);
        CHECK(runCommands(&e, {"layer-select \"meio termo\"", "layer-move bottom"}, c, &err) && e.s.layers[0].name == "Meio termo" && e.s.active == 0);
        CHECK(runCommand(&e, "opacity 25", c, &err) && e.layer().opacity == 64);
        CHECK(runCommands(&e, {"layer-select 2", "deselect", "cut", "paste 5 5"}, c, &err) && e.s.active == 1);
        CHECK(e.layer().img.pixel(20, 20) == l.img.pixel(15, 15) && qAlpha(e.layer().img.pixel(2, 2)) == 0);
        CHECK(runCommand(&e, "alpha 50", c, &err) && qAlpha(e.layer().img.pixel(5 + 20, 5 + 20)) == div255(qAlpha(l.img.pixel(20, 20)) * 128));
        Document f(st), g(st);
        CHECK(runCommands(&f, {"saturation 0", "hue 30", "brightness 10", "contrast -20", "lightness 5"}, c, &err));
        CHECK(runCommands(&g, {"effect \"Hue / Saturation\" saturation=0", "effect \"hue/saturation\" hue=30", "brightness-contrast brightness=10",
                               "effect \"Brightness / Contrast\" contrast=-20", "hue-saturation lightness=5"}, c, &err));
        CHECK(f.flattened(f.rect()) == g.flattened(g.rect()) && f.flattened(f.rect()) != l.img);
        CHECK(runCommand(&f, "gaussian-blur radius=3", c, &err) && runCommand(&f, "sepia", c, &err));
        QTemporaryDir td;
        const QString logo = td.filePath("logo.png");
        photo({30, 20}).save(logo);
        CHECK(runCommand(&f, "layer-import " + quoteArg(logo) + " 10 20", c, &err) && f.layer().name == "logo.png" && f.layer().img.pixel(10, 20) == photo({30, 20}).pixel(0, 0));
        CHECK(!runCommand(&f, "layer-select Nada", c, &err) && err.contains("No layer"));
        CHECK(!runCommand(&f, "layer-props blend=foo", c, &err) && err.contains("multiply"));
        CHECK(!runCommand(&f, "opacity 150", c, &err));
        CHECK(!runCommand(&f, "saturation 500", c, &err) && err.contains("between"));
        CHECK(!runCommand(&f, "layer-import /nao/existe.png", c, &err));
    }
    // Erros dizem o que está errado e não mudam nada
    const QSize keep = d.s.size;
    CHECK(!runCommand(&d, "resize 50", ctx, &err) && err.contains("WIDTH HEIGHT"));
    CHECK(!runCommand(&d, "blur", ctx, &err) && err.contains("Unknown command"));
    CHECK(!runCommand(&d, "effect Nope", ctx, &err) && err.contains("Unknown effect"));
    CHECK(!runCommand(&d, "effect \"Gaussian Blur\" radius=9999", ctx, &err) && err.contains("between"));
    CHECK(!runCommand(&d, "layer-delete", ctx, &err));
    CHECK(!runCommands(&d, {"flip h", "rotate 45"}, ctx, &err) && err.startsWith("Line 2"));
    CHECK(d.s.size == keep);
    // Ida e volta: a linha gravada reproduz o mesmo efeito
    for (const Effect &fx : allEffects()) {
        QVariantMap p = fx.defaults();
        for (const Param &q : fx.params) {
            if (q.kind == Param::Int || q.kind == Param::Double) p[q.id] = q.kind == Param::Int ? QVariant(int((q.min + q.max) / 2)) : QVariant((q.min * 3 + q.max) / 4);
            if (q.kind == Param::Choice) p[q.id] = int(q.choices.size()) - 1;
            if (q.kind == Param::Point) p[q.id] = QPointF(0.25, -0.5);
            if (q.kind == Param::Bool) p[q.id] = !q.def;
        }
        if (fx.dialog == "curves") p = {{"rgb", true}, {"l", QVariantList{QPointF(0, 0), QPointF(255, 255)}}, {"r", QVariantList{QPointF(0, 30), QPointF(128, 90), QPointF(255, 255)}},
                                        {"g", QVariantList{QPointF(0, 0), QPointF(255, 200)}}, {"b", QVariantList{QPointF(0, 0), QPointF(255, 255)}}};
        if (fx.dialog == "levels") p = {{"inLow", QVariantList{10, 0, 0}}, {"inHigh", QVariantList{255, 240, 255}}, {"gamma", QVariantList{1.2, 1, 0.8}}, {"outLow", QVariantList{0, 0, 20}}, {"outHigh", QVariantList{255, 255, 255}}};
        Document a(st), b(st);
        CommandCtx c1, c2;
        opEffect(&a, fx, p, c1);
        const QString line = effectCommand(fx, p);
        const bool ok = runCommand(&b, line, c2, &err);
        if (!ok || a.flattened(a.rect()) != b.flattened(b.rect())) printf("  efeito não reproduz: %s  %s\n", qPrintable(line), qPrintable(err));
        CHECK(ok && a.flattened(a.rect()) == b.flattened(b.rect()));
    }
}

// Linha de comando de verdade: o binário edita e grava sem abrir janela.
static void testCli() {
    const QString bin = QCoreApplication::applicationDirPath() + "/paint-debian";
    if (!QFileInfo::exists(bin)) { printf("  (sem %s)\n", qPrintable(bin)); return; }
    QTemporaryDir dir;
    const QString in = dir.filePath("foto.png"), out = dir.filePath("saida/");
    photo({120, 80}).save(in);
    auto run = [&](const QStringList &args, QString *outText = nullptr) {
        QProcess p;
        p.start(bin, args);
        p.waitForFinished(60000);
        if (outText) *outText = QString::fromUtf8(p.readAllStandardOutput() + p.readAllStandardError());
        return p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1;
    };
    QString text;
    CHECK(run({"-c", "resize 50%; flip horizontal", "-c", "effect Sepia", "-o", out, in}) == 0);
    CHECK(QImage(dir.filePath("saida/foto.png")).size() == QSize(60, 40));
    CHECK(run({"-c", "rotate 90", "-o", dir.filePath("r.jpg"), "--save-option", "quality=50", in}) == 0 && QImage(dir.filePath("r.jpg")).size() == QSize(80, 120));
    CHECK(run({"-c", "rotate 45", "-o", dir.filePath("x.png"), in}, &text) == 1 && text.contains("rotate takes") && !QFileInfo::exists(dir.filePath("x.png")));
    CHECK(run({"-c", "flip h", in}, &text) == 2 && text.contains("--in-place"));
    QFile mf(dir.filePath("m.macro"));
    mf.open(QIODevice::WriteOnly);
    mf.write("# teste\ncrop 0 0 40 40\nresize 200%\n");
    mf.close();
    CHECK(run({"-m", mf.fileName(), "-c", "rotate 180", "--in-place", "-q", in}, &text) == 0 && text.isEmpty() && QImage(in).size() == QSize(80, 80));
    CHECK(run({"--list-effects"}, &text) == 0 && text.contains("Gaussian Blur") && text.contains("radius="));
}

// Gravar e repetir uma macro no app.
static void testMacros() {
    QTemporaryDir dir;
    const QString a = dir.filePath("m1.png"), b = dir.filePath("m2.png");
    photo({160, 120}).save(a);
    photo({160, 120}).save(b);
    W->openFiles({a});
    App::get()->resetColors();
    W->startRecording();
    CHECK(W->isRecording());
    act("Flip Horizontal");
    W->selectTool(ToolId::RectSelect);
    drag({20, 10}, {120, 90});
    act("Rotate 180°");             // apaga a seleção: o crop usa coordenadas da seleção nova
    drag({10, 10}, {110, 70});
    act("Crop to Selection");
    act("Invert Colors");
    W->selectTool(ToolId::Paintbrush);
    drag({10, 10}, {50, 50});       // pincel não entra na macro
    act("Undo");
    act("Rotate 90° Clockwise");
    act("Undo");                    // desfazer tira o passo da macro
    answer(true, [](QDialog *d) { d->findChild<QLineEdit *>()->setText("Fundo"); });
    act("Layer Properties...");
    const QStringList lines = W->recordedLines();
    CHECK(lines == QStringList({"flip horizontal", "select 20 10 100 80", "rotate 180", "select 10 10 100 60", "crop 10 10 100 60", "colors #000000 #FFFFFF", "effect \"Invert Colors\"", "layer-props name=Fundo"}));
    if (lines.size() != 8) printf("  gravado: %s\n", qPrintable(lines.join(" | ")));
    const QImage expected = snap();
    CHECK(W->stopRecording("Teste") && !W->isRecording() && listMacros().contains("Teste"));
    W->openFiles({b});
    CHECK(D()->path == b);
    const int steps = int(D()->history().size());
    QAction *m = nullptr;
    for (QAction *x : W->findChildren<QAction *>()) if (x->text() == "Teste") m = x;
    CHECK(m && m->shortcut() == QKeySequence("Ctrl+Alt+1")); // a macro vira uma ação do menu, com atalho
    if (m) m->trigger();
    CHECK(snap() == expected && int(D()->history().size()) == steps + 1 && D()->history().back().name == "Macro: Teste");
    act("Undo");
    CHECK(D()->s.size == QSize(160, 120));
    // Macro com erro não muda a imagem
    QString e;
    CHECK(saveMacro("Ruim", {"flip h", "resize 0 0"}, &e));
    const QImage keep = snap();
    CHECK(!W->runMacro("Ruim", nullptr, true) && snap() == keep);
    closeFiles({a, b});
}

// Copiar, colar e mover também entram na macro, com a posição final.
static void testMacroClipboard() {
    QTemporaryDir dir;
    const QString a = dir.filePath("c1.png"), b = dir.filePath("c2.png");
    photo({200, 150}).save(a);
    photo({200, 150}).save(b);
    W->openFiles({a});
    W->canvas()->setZoom(1);
    W->canvas()->fitWindow();
    W->canvas()->setZoom(1);
    W->startRecording();
    W->selectTool(ToolId::RectSelect);
    drag({20, 20}, {80, 60});
    act("Copy");
    act("Paste");
    drag({50, 40}, {80, 60});           // arrasta o que foi colado
    W->selectTool(ToolId::RectSelect);  // conclui
    act("Paste into New Layer");
    drag({50, 40}, {60, 45});
    W->selectTool(ToolId::RectSelect);
    drag({100, 90}, {140, 120});
    W->selectTool(ToolId::MovePixels);
    drag({110, 100}, {105, 110});       // move os pixels selecionados
    W->selectTool(ToolId::MoveSelection);
    drag({110, 110}, {130, 100});       // move só o contorno
    W->selectTool(ToolId::RectSelect);
    act("Cut");
    const QStringList lines = W->recordedLines();
    const QStringList want{"select 20 20 60 40", "copy", "paste 50 40", "paste-layer 30 25", "select 100 90 40 30",
                           "move-pixels -5 10", "move-selection 20 -10", "cut"};
    CHECK(lines == want);
    if (lines != want) printf("  gravado: %s\n", qPrintable(lines.join(" | ")));
    const QImage expected = snap();
    const int layers = int(D()->s.layers.size());
    CHECK(W->stopRecording("Clip"));
    W->openFiles({b});
    CHECK(W->runMacro("Clip"));
    CHECK(int(D()->s.layers.size()) == layers && snap() == expected);
    closeFiles({a, b});
}

static void testStartup() {
    QTemporaryDir dir;
    const QString a = dir.filePath("um é.png"), b = dir.filePath("dois.jpg");
    photo({300, 200}).save(a);
    photo({200, 300}).convertToFormat(QImage::Format_RGB32).save(b);
    CHECK(docCount() == 1);
    W->openFiles({a});
    drain();
    CHECK(docCount() == 1 && D() && D()->path == a); // substituiu a imagem vazia
    W->grab();
    W->selectTool(ToolId::Paintbrush);
    drag({50, 50}, {100, 100});
    W->openFiles({b, b});
    drain();
    CHECK(docCount() == 2 && D()->path == b);
    // Miniaturas da esquerda para a direita, na ordem em que foram abertas
    auto *strip = W->findChild<ImageStrip *>();
    auto clickStrip = [&](double x) {
        QMouseEvent e(QEvent::MouseButtonPress, QPointF(x, 40), strip->mapToGlobal(QPointF(x, 40)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(strip, &e);
    };
    CHECK(strip->width() > 4 * 62); // sobra espaço, então não há rolagem
    clickStrip(20);
    CHECK(D()->path == a);
    clickStrip(62 + 20);
    CHECK(D()->path == b);
    clickStrip(20);
    clickStrip(strip->width() - 20); // à direita fica vazio
    CHECK(D()->path == a);
    W->grab().save(qEnvironmentVariable("STRIP_SHOT", "/dev/null"), "PNG");
    clickStrip(62 + 20);
    act("Previous Image");
    CHECK(D()->path == a && D()->isDirty());

    // Ctrl+S grava por cima direto, sem diálogo
    const QRgb painted = px(75, 75);
    const int before = answered;
    act("Save");
    CHECK(!D()->isDirty() && QImage(a).pixel(75, 75) == painted && answered == before && !currentDialog());
    // Selecionar e tirar a seleção não contam como edição
    act("Select All");
    CHECK(!D()->isDirty());
    act("Deselect");
    act("Undo");
    act("Undo");
    act("Redo");
    CHECK(!D()->isDirty());
    // Descartar o refazer de uma seleção mantém o ponto salvo
    act("Invert Selection");
    W->selectTool(ToolId::RectSelect);
    drag({10, 10}, {40, 40});
    CHECK(!D()->isDirty());
    act("Deselect");
    // Cancelar o Save As mantém o arquivo e o aviso de não salvo
    W->selectTool(ToolId::Paintbrush);
    drag({150, 50}, {200, 100});
    const QDateTime mtime = QFileInfo(a).lastModified();
    answer(false);
    act("Save As...");
    CHECK(D()->isDirty() && QFileInfo(a).lastModified() == mtime);
    act("Undo");
    CHECK(!D()->isDirty());
    act("Select All");
    act("Save");
    act("Undo");
    act("Invert Selection"); // descarta o refazer de uma seleção: continua salvo
    CHECK(!D()->isDirty());
    act("Deselect");

    // Fechar todas e usar a janela sem nenhuma imagem
    act("Close");
    CHECK(D() && D()->path == b);
    act("Close");
    drain();
    CHECK(!D() && docCount() == 0);
    W->grab();
    for (int i = 0; i < int(ToolId::Count); ++i) {
        W->selectTool(ToolId(i));
        drag({10, 10}, {60, 60});
        for (int k : {Qt::Key_Left, Qt::Key_Return, Qt::Key_Escape, Qt::Key_A, Qt::Key_Space}) key(k);
    }
    App::get()->swapColors();
    App::get()->notifyOptions();
    App::get()->notifyView();
    W->canvas()->zoomIn();
    W->canvas()->fitWindow();
    for (const char *n : {"Save", "Undo", "Copy", "Flatten", "Add New Layer", "Emboss...", "Close"}) CHECK(!act(n));
    W->grab();

    // Diálogos abertos pelos próprios menus
    answer(true);
    act("New...");
    CHECK(D() && D()->s.size == QSize(800, 600));
    answer(true, [](QDialog *d) { d->findChildren<QSpinBox *>().last()->setValue(300); });
    act("Resize...");
    CHECK(D()->s.size == QSize(400, 300));
    answer(true, [](QDialog *d) { for (auto *s : d->findChildren<QSpinBox *>()) if (s->suffix() == " px") s->setValue(500); });
    act("Canvas Size...");
    CHECK(D()->s.size == QSize(500, 500));
    answer(false);
    act("Layer Properties...");
    const int steps = int(D()->history().size());
    answer(true, [](QDialog *d) { d->findChild<QLineEdit *>()->setText("Fundo"); });
    act("Layer Properties...");
    CHECK(D()->layer().name == "Fundo" && int(D()->history().size()) == steps + 1);
    for (const char *n : {"Settings...", "Keyboard Shortcuts"}) { answer(false); act(n); }
    answer(true);
    act("Clouds...");
    CHECK(D()->history().back().name == "Clouds");
    answer(true);
    act("Curves...");
    answer(true);
    act("Levels...");
    const QImage im = snap();
    answer(false);
    act("Twist...");
    CHECK(snap() == im);
    answer(true);
    act("Rotate / Zoom...");
    // Salvar com camadas num formato sem camadas: achata e avisa
    while (D()->canUndo()) act("Undo");
    D()->path = dir.filePath("camadas.bmp");
    D()->format = "bmp";
    act("Add New Layer");
    int asked = 0;
    const int layers = int(D()->s.layers.size());
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, W, [&] {
        if (auto *mb = qobject_cast<QMessageBox *>(currentDialog())) {
            for (auto *bt : mb->buttons()) if (bt->text() == "Flatten") { ++asked; bt->click(); return; }
        } else if (auto *sd = qobject_cast<SaveConfigDialog *>(currentDialog())) sd->accept();
    });
    poll.start(100);
    act("Save");
    poll.stop();
    // Ctrl+S não pergunta: grava a imagem achatada e mantém as camadas no editor
    CHECK(asked == 0 && D()->s.layers.size() == layers && !D()->isDirty() && QImage(D()->path).size() == D()->s.size);
    W->saveWindowState();
    printf("diálogos respondidos: %d\n", answered);
}

static void bench() {
    fresh({4000, 3000});
    QElapsedTimer t;
    auto lap = [&](const char *n) { printf("  %-34s %lld ms\n", n, static_cast<long long>(t.restart())); };
    printf("desempenho em 4000x3000:\n");
    t.start();
    W->applyEffect(*findEffect("Clouds"), findEffect("Clouds")->defaults()); lap("Clouds + histórico");
    W->grab(); lap("primeira exibição");
    W->selectTool(ToolId::Paintbrush);
    App::get()->opt.brushSize = 100;
    W->canvas()->fitWindow();
    t.restart();
    mouse(QEvent::MouseButtonPress, {500, 500}, Qt::LeftButton, {}, true); lap("início do traço");
    for (int i = 0; i < 100; ++i) mouse(QEvent::MouseMove, {500.0 + i * 25, 500.0 + i * 15}, Qt::LeftButton, {}, true);
    lap("100 movimentos (pincel 100 macio)");
    mouse(QEvent::MouseButtonRelease, {3000, 2000}, Qt::LeftButton, {}, false); lap("fim do traço (histórico)");
    act("Undo"); lap("desfazer");
    for (const char *n : {"Gaussian Blur", "Median", "Oil Painting", "Unfocus", "Twist", "Surface Blur"}) {
        EffectCtx c;
        c.src = D()->layer().img;
        c.sel = D()->rect();
        c.p = findEffect(n)->defaults();
        runEffect(*findEffect(n), c, {});
        lap(n);
    }
    QRect b;
    floodMask(D()->layer().img, {2000, 1500}, 60, false, nullptr, &b); lap("varinha");
}

int main(int argc, char **argv) {
    QTemporaryDir cfg; // não toca na configuração do usuário
    qputenv("XDG_CONFIG_HOME", cfg.path().toUtf8());
    qputenv("XDG_DATA_HOME", cfg.path().toUtf8());
    qputenv("QT_QPA_PLATFORM", "offscreen"); // sempre headless: nunca abre janelas na tela
    QApplication app(argc, argv);
    QApplication::setOrganizationName("paint-debian-tests");
    QApplication::setApplicationName("paint-debian-tests");
    QApplication::setStyle(QStyleFactory::create("Fusion"));
    QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
    App::get()->load();
    App::get()->theme = 1;
    App::get()->applyTheme();
    MainWindow w;
    W = &w;
    w.resize(1280, 800);
    w.newDocument({800, 600});
    w.show();
    pump(100);
    // Durante os testes, as janelas flutuantes não podem cobrir o canvas.
    const QStringList args = app.arguments();
    const QString shots = args.size() > 1 && args[1] != "bench" ? args[1] : QString();
    struct { const char *n; void (*f)(); } ts[] = {{"início e diálogos", testStartup}, {"bloqueio por diálogo", testModal}, {"núcleo", testCore}, {"pintura", testPainting}, {"seleções", testSelections}, {"mover", testMove},
        {"área de transferência", testClipboard}, {"sessões vivas", testLive}, {"camadas", testLayers}, {"efeitos", testEffects}, {"arquivos", testFiles},
        {"comandos", testCommands}, {"linha de comando", testCli}, {"miniaturas", testStrip}, {"macros", testMacros}, {"macros: copiar e colar", testMacroClipboard}};
    for (auto &t : ts) { const int f = fails, n = total; t.f(); printf("%-24s %d verificações, %d falhas\n", t.n, total - n, fails - f); fflush(stdout); }
    testUi(shots);
    if (args.contains("bench")) bench();
    printf("\nTotal: %d verificações, %d falhas\n", total, fails);
    fflush(stdout);
    _exit(fails ? 1 : 0);
}
