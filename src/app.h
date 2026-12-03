// Estado global: cores, opções das ferramentas e tema.
#pragma once
#include "core.h"

enum class ToolId {
    RectSelect, MovePixels, Lasso, MoveSelection, EllipseSelect, Zoom, MagicWand, Pan,
    PaintBucket, Gradient, Paintbrush, Eraser, Pencil, ColorPicker, CloneStamp, Recolor,
    Text, LineCurve, Shapes, Count
};

// Opções visíveis na barra de ferramentas para cada ferramenta.
enum Opt : uint {
    OptBrush = 1, OptHardness = 2, OptFill = 4, OptAA = 8, OptBlend = 16, OptSelMode = 32,
    OptSelAA = 64, OptRect = 128, OptFlood = 256, OptTolerance = 512, OptSampling = 1024,
    OptGradient = 2048, OptShape = 4096, OptLine = 8192, OptDash = 16384, OptFont = 32768,
    OptPicker = 65536, OptRecolor = 131072, OptResample = 262144, OptFinish = 524288
};

struct ToolInfo {
    ToolId id;
    QString name, icon;
    char key;
    QString help;
    uint opts;
};
const QVector<ToolInfo> &toolInfos();       // na ordem do painel
inline const ToolInfo &toolInfo(ToolId id) { return toolInfos()[int(id)]; }

constexpr int kOverwrite = int(BlendMode::Count); // valor extra do modo de mesclagem

struct ToolOptions {
    int brushSize = 2, hardness = 75, spacing = 15;
    int fill = 0;                 // 0 = cor sólida; demais = hachuras
    bool aa = true;
    int blend = 0;
    SelMode selMode = SelMode::Replace;
    bool selAA = true;
    int rectMode = 0;             // normal, proporção fixa, tamanho fixo
    double rectW = 4, rectH = 3;
    int flood = 0;                // contíguo, global
    int tolerance = 50;
    int sampling = 1;             // imagem, camada
    int gradType = 0, gradRepeat = 0;
    bool gradAlpha = false;
    int shape = 0, drawType = 0, corner = 10;
    int dash = 0, startCap = 0, endCap = 0, curve = 0;
    QString font = "Sans Serif";
    double fontSize = 12;
    bool bold = false, italic = false, underline = false, strike = false;
    int align = 0, textAA = 0;
    int pickAfter = 1, pickSize = 0;
    int recolor = 0;
    int resample = 1;             // vizinho mais próximo, bilinear
};

const QStringList &hatchNames();            // [0] = "Solid Color"
bool hatchOn(int style, int x, int y);
QPixmap hatchPixmap(int style, QColor fg, QColor bg);

class App : public QObject {
    Q_OBJECT
public:
    static App *get();
    ToolOptions opt;
    QRgb primary = 0xFF000000, secondary = 0xFFFFFFFF;
    bool editPrimary = true;
    QList<QRgb> palette;
    bool pixelGrid = false, rulers = false, translucent = true;
    int units = 0;                // pixels, polegadas, centímetros
    int theme = 0;                // sistema, claro, escuro
    int stripSort = 0;            // miniaturas: manual, nome, pasta, data (recentes), data (antigas), tamanho
    bool dark = false;
    QStringList recent;

    QRgb activeColor() const { return editPrimary ? primary : secondary; }
    void setColor(bool prim, QRgb c);
    void setActiveColor(QRgb c) { setColor(editPrimary, c); }
    void setEditPrimary(bool p);
    void swapColors();
    void resetColors();
    void notifyOptions() { emit optionsChanged(); }
    void notifyView() { emit viewChanged(); }
    void addRecent(const QString &path);
    static QList<QRgb> defaultPalette();
    void load();
    void save();
    void applyTheme();

signals:
    void colorsChanged();
    void optionsChanged();
    void viewChanged();
    void themeChanged();
    void recentChanged();
};

// Formatação de medidas nas unidades escolhidas
QString unitSuffix(int units);
double toUnits(double px, int units, double dpi);
QString formatUnits(double px, int units, double dpi);
