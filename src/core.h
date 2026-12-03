// Núcleo: mesclagem, seleção, documento com camadas e histórico.
#pragma once
#include "qt.h"

// ---------------------------------------------------------------- utilidades
inline int clamp255(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
inline int div255(int v) { v += 128; return (v + (v >> 8)) >> 8; }
// Divide as linhas [y0, y1) entre as CPUs. fn(início, fim).
void parallelRows(int y0, int y1, const std::function<void(int, int)> &fn);
QImage newImage(QSize size, QRgb fill);          // ARGB32 não pré-multiplicado
QImage toArgb(const QImage &img);                // converte e zera DPI/offset
constexpr QRgb kTransparent = 0x00FFFFFF;        // branco transparente

// ---------------------------------------------------------------- mesclagem
enum class BlendMode {
    Normal, Multiply, Additive, ColorBurn, ColorDodge, Reflect, Glow, Overlay,
    Difference, Negation, Lighten, Darken, Screen, Xor, Count
};
QString blendModeName(BlendMode m);
QRgb blendPixel(BlendMode m, QRgb bottom, QRgb top, int opacity = 255);
void blendRow(BlendMode m, QRgb *dst, const QRgb *src, int n, int opacity);
// Interpola levando o alfa em conta (t de 0 a 255).
QRgb lerpPixel(QRgb a, QRgb b, int t);

// ---------------------------------------------------------------- seleção
enum class SelMode { Replace, Add, Subtract, Intersect, Invert };

class Selection {
public:
    QRect bounds;        // vazio = sem seleção
    QImage mask;         // Grayscale8 do tamanho de bounds
    QPainterPath vec;    // contorno exato, quando conhecido

    bool isEmpty() const { return bounds.isEmpty(); }
    int at(int x, int y) const {
        if (!bounds.contains(x, y)) return 0;
        return mask.constScanLine(y - bounds.y())[x - bounds.x()];
    }
    static Selection fromPath(const QPainterPath &path, bool aa, const QRect &clip = QRect());
    static Selection fromMask(const QImage &gray, QPoint origin); // recorta as bordas vazias
    Selection combined(const Selection &other, SelMode mode, const QRect &clip) const;
    Selection translated(QPoint d) const;
    Selection transformed(const QTransform &t, bool aa) const;
    Selection clipped(const QRect &clip) const;
    const QPainterPath &outline() const;
    bool operator==(const Selection &o) const {
        return bounds == o.bounds && mask.cacheKey() == o.mask.cacheKey();
    }
private:
    mutable QPainterPath traced_;
    mutable qint64 tracedKey_ = 0;
};
QPainterPath traceMask(const QImage &mask, QPoint origin);

// ---------------------------------------------------------------- documento
struct Layer {
    int id = 0;
    QString name;
    bool visible = true;
    int opacity = 255;
    BlendMode mode = BlendMode::Normal;
    QImage img;
};

struct DocState {
    QSize size;
    QVector<Layer> layers;
    int active = 0;
    Selection sel;
    double dpi = 96;
};

class Document : public QObject {
    Q_OBJECT
public:
    explicit Document(QSize size, QRgb fill = 0xFFFFFFFF, QObject *parent = nullptr);
    explicit Document(const DocState &st, QObject *parent = nullptr);

    DocState s;
    QString path;
    QByteArray format;      // formato do último salvamento (ex.: "png")
    QVariantMap saveOptions;
    int untitledNumber = 0;

    // Estado da tela, mantido quando se troca de imagem.
    double viewZoom = 0;
    QPointF viewPos;

    QRect rect() const { return QRect(QPoint(), s.size); }
    Layer &layer() { return s.layers[s.active]; }
    const Layer &layer() const { return s.layers[s.active]; }
    QString title() const;
    int nextLayerId() { return ++lastId_; }
    int indexOfLayer(int id) const;

    // Edição: begin() guarda o estado; commit() calcula a diferença e registra.
    void begin();
    bool editing() const { return bool(before_); }
    const DocState &before() const { return *before_; }
    bool commit(const QString &name, const QString &icon);
    void cancelEdit();

    // Avisos de mudança.
    void touch(const QRect &r);      // pixels da camada mudaram
    void touchAll() { touch(rect()); }
    void structure();                // camadas/propriedades/tamanho mudaram
    void setSelection(const Selection &sel);
    void setActive(int i);

    // Prévia que substitui uma camada só na exibição (efeitos).
    void setPreview(int layerId, const QImage &img, const QRect &dirty);
    void clearPreview();

    // Composição. 'composite' é pré-multiplicada, pronta para exibir.
    const QImage &composite();
    const QImage &mip(int level);    // 0 = tamanho original, 1 = metade...
    QImage flattened(const QRect &r) const; // ARGB32
    QRgb compositeAt(QPoint p) const;

    // Histórico
    struct Patch { int layerId; QPoint pos; QSize size; QByteArray before, after; };
    struct Item {
        QString name, icon;
        DocState before, after;   // camadas com img nula usam os patches
        std::vector<Patch> patches;
        qint64 bytes = 0;
        bool content = true;      // false = só mudou a seleção (não conta como edição)
    };
    const std::vector<Item> &history() const { return items_; }
    int historyPos() const { return pos_; }   // quantos itens estão aplicados
    QString baseName, baseIcon;
    bool canUndo() const { return pos_ > 0; }
    bool canRedo() const { return pos_ < int(items_.size()); }
    void undo() { jumpTo(pos_ - 1); }
    void redo() { jumpTo(pos_ + 1); }
    void jumpTo(int pos);
    // Não salvo: algum passo entre o salvamento e a posição atual mudou o conteúdo.
    bool isDirty() const;
    void markSaved();
    void markUnsaved() { savedPos_ = -1; emit historyChanged(); }

signals:
    void pixelsChanged(const QRect &r);
    void structureChanged();
    void sizeChanged();
    void selectionChanged();
    void historyChanged();

private:
    void apply(const Item &it, bool forward);
    bool onlySelection(int a, int b) const;
    void compositeInto(QImage &dst, const QRect &r, QPoint dstOrigin) const;
    int lastId_ = 0;
    std::unique_ptr<DocState> before_;
    std::vector<Item> items_;
    int pos_ = 0, savedPos_ = 0;
    QImage comp_;
    QRect compDirty_;
    QVector<QImage> mips_;
    QVector<QRect> mipDirty_;
    int previewId_ = 0;
    QImage preview_;
};

// Transformações de imagem usadas por menus e ferramentas
enum class Resample { NearestNeighbor, Bilinear, Bicubic, Lanczos, Fant };
QImage resampleImage(const QImage &src, QSize size, Resample r);
// Desenha 'src' transformada sobre uma nova imagem; 'origin' recebe o canto dela.
QImage transformImage(const QImage &src, const QTransform &t, bool smooth, QPoint *origin);
// Mistura 'src' (com deslocamento) sobre dst.
void blendImage(QImage &dst, const QImage &src, QPoint at, BlendMode m = BlendMode::Normal, int opacity = 255);
