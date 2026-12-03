#include "app.h"

const QVector<ToolInfo> &toolInfos() {
    static const QVector<ToolInfo> v = {
        {ToolId::RectSelect, "Rectangle Select", "tool-rectselect", 'S', "Click and drag to draw a rectangular selection. Hold Shift to constrain to a square.", OptSelMode | OptRect | OptSelAA},
        {ToolId::MovePixels, "Move Selected Pixels", "tool-movepixels", 'M', "Drag the selection to move. Drag the nubs to scale. Drag with right mouse button to rotate.", OptResample | OptSelAA | OptFinish},
        {ToolId::Lasso, "Lasso Select", "tool-lasso", 'S', "Click and drag to draw the outline for a selection area.", OptSelMode | OptSelAA},
        {ToolId::MoveSelection, "Move Selection", "tool-movesel", 'M', "Drag the selection outline to move. Drag the nubs to scale. Drag with right mouse button to rotate.", OptSelAA},
        {ToolId::EllipseSelect, "Ellipse Select", "tool-ellipse", 'S', "Click and drag to draw an elliptical selection. Hold Shift to constrain to a circle.", OptSelMode | OptRect | OptSelAA},
        {ToolId::Zoom, "Zoom", "tool-zoom", 'Z', "Click left to zoom in, click right to zoom out. Click and drag to zoom in on a selection.", 0},
        {ToolId::MagicWand, "Magic Wand", "tool-wand", 'S', "Click to select an area of similar color. Hold Shift to select globally. Drag the handle to change the origin.", OptSelMode | OptFlood | OptTolerance | OptSampling | OptFinish},
        {ToolId::Pan, "Pan", "tool-pan", 'H', "When zoomed in close, click and drag to navigate the image. Hold Space to pan with any tool.", 0},
        {ToolId::PaintBucket, "Paint Bucket", "tool-bucket", 'F', "Left click to fill a region with the primary color, right click to fill with the secondary color. Hold Shift to fill globally.", OptFill | OptFlood | OptTolerance | OptSampling | OptBlend | OptFinish},
        {ToolId::Gradient, "Gradient", "tool-gradient", 'G', "Click and drag to start drawing a gradient, then drag the nubs to adjust it. Right click a nub to swap colors.", OptGradient | OptAA | OptBlend | OptFinish},
        {ToolId::Paintbrush, "Paintbrush", "tool-brush", 'B', "Left click to draw with primary color, right click to draw with secondary color.", OptBrush | OptHardness | OptFill | OptAA | OptBlend},
        {ToolId::Eraser, "Eraser", "tool-eraser", 'E', "Click and drag to erase a portion of the image.", OptBrush | OptHardness | OptAA},
        {ToolId::Pencil, "Pencil", "tool-pencil", 'P', "Left click to draw freeform, one-pixel wide lines with the primary color. Right click to use the secondary color.", OptBlend},
        {ToolId::ColorPicker, "Color Picker", "tool-picker", 'K', "Left click to set primary color. Right click to set secondary color.", OptPicker | OptSampling},
        {ToolId::CloneStamp, "Clone Stamp", "tool-clone", 'L', "Ctrl + left click to select an origin, then left click and drag to paint.", OptBrush | OptHardness | OptAA | OptBlend},
        {ToolId::Recolor, "Recolor", "tool-recolor", 'R', "Left click to replace the secondary color with the primary color. Right click to do the opposite.", OptBrush | OptHardness | OptTolerance | OptRecolor | OptAA},
        {ToolId::Text, "Text", "tool-text", 'T', "Left click to place the text cursor, and then type. Drag the handle to move the text.", OptFont | OptFill | OptBlend | OptFinish},
        {ToolId::LineCurve, "Line / Curve", "tool-line", 'O', "Click and drag to draw a line, then drag the nubs to bend it. Hold Shift to constrain the angle.", OptLine | OptDash | OptBrush | OptFill | OptAA | OptBlend | OptFinish},
        {ToolId::Shapes, "Shapes", "tool-shapes", 'O', "Click and drag to draw a shape, then drag the nubs to resize it. Hold Shift to constrain the proportions.", OptShape | OptDash | OptBrush | OptFill | OptAA | OptBlend | OptFinish},
    };
    return v;
}

// ---------------------------------------------------------------- hachuras
namespace {
struct Hatch { const char *name; std::function<bool(int, int)> f; };
const QVector<Hatch> &hatches() {
    static const QVector<Hatch> v = [] {
        QVector<Hatch> h;
        h.append({"Solid Color", [](int, int) { return true; }});
        h.append({"Horizontal", [](int, int y) { return (y & 7) == 0; }});
        h.append({"Vertical", [](int x, int) { return (x & 7) == 0; }});
        h.append({"Forward Diagonal", [](int x, int y) { return ((x - y) & 7) == 0; }});
        h.append({"Backward Diagonal", [](int x, int y) { return ((x + y) & 7) == 0; }});
        h.append({"Large Grid", [](int x, int y) { return (x & 7) == 0 || (y & 7) == 0; }});
        h.append({"Diagonal Cross", [](int x, int y) { return ((x - y) & 7) == 0 || ((x + y) & 7) == 0; }});
        static const int bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
        static const struct { const char *n; int t; } pc[] = {{"5 Percent", 1}, {"10 Percent", 2}, {"20 Percent", 3}, {"25 Percent", 4},
            {"30 Percent", 5}, {"40 Percent", 6}, {"50 Percent", 8}, {"60 Percent", 10}, {"70 Percent", 11}, {"75 Percent", 12}, {"80 Percent", 13}, {"90 Percent", 14}};
        for (const auto &p : pc) { const int t = p.t; h.append({p.n, [t](int x, int y) { return bayer[y & 3][x & 3] < t; }}); }
        h.append({"Light Downward Diagonal", [](int x, int y) { return ((x - y) & 3) == 0; }});
        h.append({"Light Upward Diagonal", [](int x, int y) { return ((x + y) & 3) == 0; }});
        h.append({"Dark Downward Diagonal", [](int x, int y) { return ((x - y) & 3) < 2; }});
        h.append({"Dark Upward Diagonal", [](int x, int y) { return ((x + y) & 3) < 2; }});
        h.append({"Wide Downward Diagonal", [](int x, int y) { return ((x - y) & 7) < 3; }});
        h.append({"Wide Upward Diagonal", [](int x, int y) { return ((x + y) & 7) < 3; }});
        h.append({"Light Vertical", [](int x, int) { return (x & 3) == 0; }});
        h.append({"Light Horizontal", [](int, int y) { return (y & 3) == 0; }});
        h.append({"Narrow Vertical", [](int x, int) { return (x & 1) == 0; }});
        h.append({"Narrow Horizontal", [](int, int y) { return (y & 1) == 0; }});
        h.append({"Dark Vertical", [](int x, int) { return (x & 3) < 2; }});
        h.append({"Dark Horizontal", [](int, int y) { return (y & 3) < 2; }});
        h.append({"Dashed Horizontal", [](int x, int y) { return ((y & 7) == 0 && (x & 7) < 4) || ((y & 7) == 4 && (x & 7) >= 4); }});
        h.append({"Dashed Vertical", [](int x, int y) { return ((x & 7) == 0 && (y & 7) < 4) || ((x & 7) == 4 && (y & 7) >= 4); }});
        h.append({"Small Confetti", [](int x, int y) { static const uchar b[8] = {0x80, 0x08, 0x40, 0x02, 0x10, 0x01, 0x20, 0x04}; return b[y & 7] >> (x & 7) & 1; }});
        h.append({"Zig Zag", [](int x, int y) { const int k = x & 7; return (y & 3) == (k < 4 ? k & 3 : (7 - k) & 3); }});
        h.append({"Wave", [](int x, int y) { static const int w[8] = {1, 0, 0, 1, 2, 3, 3, 2}; return (y & 3) == w[x & 7]; }});
        h.append({"Horizontal Brick", [](int x, int y) { return (y & 3) == 0 || ((y & 7) < 4 ? (x & 7) == 0 : (x & 7) == 4); }});
        h.append({"Dotted Grid", [](int x, int y) { return ((x & 7) == 0 && !(y & 1)) || ((y & 7) == 0 && !(x & 1)); }});
        h.append({"Trellis", [](int x, int y) { return !(y & 1) || ((x + (y & 2)) & 3) < 2; }});
        h.append({"Small Grid", [](int x, int y) { return (x & 3) == 0 || (y & 3) == 0; }});
        h.append({"Small Checker Board", [](int x, int y) { return ((x >> 1) + (y >> 1)) & 1; }});
        h.append({"Large Checker Board", [](int x, int y) { return ((x >> 2) + (y >> 2)) & 1; }});
        h.append({"Outlined Diamond", [](int x, int y) { const int a = (x & 7), b = (y & 7); return std::abs(a - 4) + std::abs(b - 4) == 4; }});
        h.append({"Solid Diamond", [](int x, int y) { const int a = (x & 7), b = (y & 7); return std::abs(a - 4) + std::abs(b - 4) < 4; }});
        return h;
    }();
    return v;
}
} // namespace

const QStringList &hatchNames() {
    static const QStringList n = [] { QStringList l; for (const Hatch &h : hatches()) l << h.name; return l; }();
    return n;
}
bool hatchOn(int s, int x, int y) { return s <= 0 || s >= hatches().size() || hatches()[s].f(x, y); }
QPixmap hatchPixmap(int s, QColor fg, QColor bg) {
    QImage img(32, 16, QImage::Format_ARGB32);
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 32; ++x)
            img.setPixelColor(x, y, (!x || !y || x == 31 || y == 15) ? QColor(128, 128, 128) : hatchOn(s, x, y) ? fg : bg);
    return QPixmap::fromImage(img);
}

// ---------------------------------------------------------------- App
App *App::get() { static App *a = new App; return a; }

void App::setColor(bool prim, QRgb c) {
    QRgb &t = prim ? primary : secondary;
    if (t == c) return;
    t = c;
    emit colorsChanged();
}
void App::setEditPrimary(bool p) { if (editPrimary != p) { editPrimary = p; emit colorsChanged(); } }
void App::swapColors() { std::swap(primary, secondary); emit colorsChanged(); }
void App::resetColors() { primary = 0xFF000000; secondary = 0xFFFFFFFF; emit colorsChanged(); }

void App::addRecent(const QString &path) {
    const QString p = QFileInfo(path).absoluteFilePath();
    recent.removeAll(p);
    recent.prepend(p);
    while (recent.size() > 10) recent.removeLast();
    emit recentChanged();
}

// 96 cores: neutros + matizes vivos, claros e escuros.
QList<QRgb> App::defaultPalette() {
    QList<QRgb> p;
    for (int i = 0; i < 4; ++i) p << qRgb(i * 64, i * 64, i * 64);
    for (int i = 0; i < 28; ++i) p << QColor::fromHsvF(float(i) / 28, 1, 1).rgb();
    for (int v : {255, 160, 96, 32}) p << qRgb(v, v, v);
    for (int i = 0; i < 28; ++i) p << QColor::fromHsvF(float(i) / 28, 0.5f, 1).rgb();
    for (int v : {224, 144, 80, 16}) p << qRgb(v, v, v);
    for (int i = 0; i < 28; ++i) p << QColor::fromHsvF(float(i) / 28, 1, 0.5f).rgb();
    return p;
}

void App::load() {
    QSettings s;
    palette = defaultPalette();
    const QStringList pal = s.value("palette").toStringList();
    if (pal.size() == 96) for (int i = 0; i < 96; ++i) palette[i] = pal[i].toUInt(nullptr, 16);
    pixelGrid = s.value("pixelGrid", false).toBool();
    rulers = s.value("rulers", false).toBool();
    translucent = s.value("translucent", true).toBool();
    units = qBound(0, s.value("units", 0).toInt(), 2);
    theme = qBound(0, s.value("theme", 0).toInt(), 2);
    recent = s.value("recent").toStringList();
    stripSort = qBound(0, s.value("stripSort", 0).toInt(), 5);
    opt.font = s.value("font", QApplication::font().family()).toString();
    opt.fontSize = s.value("fontSize", 12).toDouble();
    opt.brushSize = qBound(1, s.value("brushSize", 2).toInt(), 2000);
    opt.hardness = qBound(0, s.value("hardness", 75).toInt(), 100);
    opt.tolerance = qBound(0, s.value("tolerance", 50).toInt(), 100);
    opt.aa = s.value("aa", true).toBool();
}

void App::save() {
    QSettings s;
    QStringList pal;
    for (QRgb c : palette) pal << QString::number(c, 16);
    s.setValue("palette", pal);
    s.setValue("pixelGrid", pixelGrid);
    s.setValue("rulers", rulers);
    s.setValue("translucent", translucent);
    s.setValue("units", units);
    s.setValue("theme", theme);
    s.setValue("recent", recent);
    s.setValue("stripSort", stripSort);
    s.setValue("font", opt.font);
    s.setValue("fontSize", opt.fontSize);
    s.setValue("brushSize", opt.brushSize);
    s.setValue("hardness", opt.hardness);
    s.setValue("tolerance", opt.tolerance);
    s.setValue("aa", opt.aa);
}

void App::applyTheme() {
    dark = theme == 2 || (theme == 0 && QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark);
    QPalette p;
    const QColor win = dark ? QColor(43, 43, 43) : QColor(243, 243, 243);
    const QColor base = dark ? QColor(32, 32, 32) : QColor(255, 255, 255);
    const QColor text = dark ? QColor(240, 240, 240) : QColor(20, 20, 20);
    const QColor accent = dark ? QColor(76, 160, 224) : QColor(0, 103, 192);
    p.setColor(QPalette::Window, win);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, base);
    p.setColor(QPalette::AlternateBase, win);
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::Button, dark ? QColor(55, 55, 55) : QColor(251, 251, 251));
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::BrightText, Qt::red);
    p.setColor(QPalette::ToolTipBase, dark ? QColor(44, 44, 44) : QColor(249, 249, 249));
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::PlaceholderText, QColor(128, 128, 128));
    p.setColor(QPalette::Highlight, accent);
    p.setColor(QPalette::HighlightedText, dark ? Qt::black : Qt::white);
    p.setColor(QPalette::Link, accent);
    p.setColor(QPalette::Light, dark ? QColor(80, 80, 80) : QColor(255, 255, 255));
    p.setColor(QPalette::Midlight, dark ? QColor(65, 65, 65) : QColor(235, 235, 235));
    p.setColor(QPalette::Mid, dark ? QColor(75, 75, 75) : QColor(200, 200, 200));
    p.setColor(QPalette::Dark, dark ? QColor(25, 25, 25) : QColor(160, 160, 160));
    p.setColor(QPalette::Shadow, dark ? QColor(10, 10, 10) : QColor(105, 105, 105));
    for (auto r : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, r, dark ? QColor(120, 120, 120) : QColor(160, 160, 160));
    QApplication::setPalette(p);
    const QString border = dark ? "#505050" : "#d0d0d0", hover = dark ? "#4a4a4a" : "#e2eef8",
                  menu = dark ? "#2c2c2c" : "#fbfbfb", acc = accent.name(),
                  chk = dark ? "#3d5a75" : "#cce4f7";
    qApp->setStyleSheet(QString(
        "QMenuBar{background:transparent;padding:1px}"
        "QMenuBar::item{padding:5px 8px;border-radius:4px;background:transparent}"
        "QMenuBar::item:selected{background:%2}"
        "QMenu{background:%3;border:1px solid %1;padding:3px}"
        "QMenu::item{padding:5px 26px 5px 8px;border-radius:4px}"
        "QMenu::item:selected{background:%2}"
        "QMenu::item:disabled{color:#909090}"
        "QMenu::separator{height:1px;background:%1;margin:3px 6px}"
        "QMenu::icon{padding-left:6px}"
        "QToolButton{border:1px solid transparent;border-radius:4px;padding:2px}"
        "QToolButton:hover{background:%2;border-color:%1}"
        "QToolButton:checked{background:%5;border-color:%4}"
        "QToolButton:pressed{background:%5}"
        "QToolButton::menu-indicator{image:none}"
        "QToolTip{border:1px solid %1;padding:3px}").arg(border, hover, menu, acc, chk));
    emit themeChanged();
}

QString unitSuffix(int u) { return u == 1 ? "in" : u == 2 ? "cm" : "px"; }
double toUnits(double px, int u, double dpi) { return u == 1 ? px / dpi : u == 2 ? px / dpi * 2.54 : px; }
QString formatUnits(double px, int u, double dpi) {
    return u == 0 ? QString::number(qRound(px)) : QString::number(toUnits(px, u, dpi), 'f', 2);
}
