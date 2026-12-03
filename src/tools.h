// Ferramentas do editor.
#pragma once
#include "app.h"
#include <any>

class Canvas;

struct MouseEv {
    QPointF pos;              // coordenadas do documento
    QPoint px;                // pixel
    QPointF view;             // coordenadas da tela
    Qt::MouseButton button = Qt::NoButton;
    Qt::MouseButtons buttons;
    Qt::KeyboardModifiers mods;
    double pressure = 1;
};

class Tool : public QObject {
    Q_OBJECT
public:
    Tool(Canvas *c, ToolId id);
    const ToolId id;
    const ToolInfo &info() const { return toolInfo(id); }

    virtual void activate() {}
    virtual void press(const MouseEv &) {}
    virtual void move(const MouseEv &) {}
    virtual void release(const MouseEv &) {}
    virtual void hover(const MouseEv &) {}
    virtual bool key(QKeyEvent *);
    virtual bool wantsKey(QKeyEvent *) { return false; }
    virtual bool wantsText() const { return false; }
    virtual void inputMethod(QInputMethodEvent *) {}
    virtual QRect caretRect() const { return {}; }
    virtual void paintOverlay(QPainter &) {}
    virtual QCursor cursor() { return Qt::CrossCursor; }
    virtual bool showSelection() { return true; }

    // Sessão "viva": o resultado pode ser ajustado até ser concluído.
    virtual bool pending() const { return false; }
    virtual void finish() {}
    virtual void cancel() {}
    virtual bool undoStep() { return false; }
    virtual bool redoStep() { return false; }
    virtual bool canRedoStep() const { return false; }
    virtual void optionsChanged() {}
    virtual void documentReset() {}   // histórico/documento mudou por fora
    // Enquanto registra o passo no histórico: o comando de macro equivalente
    // ("!" = não dá para gravar; vazio = nada a dizer).
    virtual QString macroLine() const { return {}; }

signals:
    void pendingChanged();
    void requestTool(int id);
    void pickedWithoutTool();

protected:
    Document *doc() const;
    ToolOptions &opt() const { return App::get()->opt; }
    Canvas *c;
};

// Uma instância de cada ferramenta, na ordem de ToolId.
QVector<Tool *> createTools(Canvas *c);

// Cola pixels como conteúdo flutuante na ferramenta Move Selected Pixels.
void beginPaste(Tool *moveTool, const QImage &img, const Selection &sel, QPoint at,
                const QString &name, const std::function<void()> &prepare);

// Preenchimento por semelhança. Retorna máscara Grayscale8 do tamanho da imagem.
QImage floodMask(const QImage &img, QPoint start, int tolerancePercent, bool global,
                 const Selection *limit, QRect *bounds);

QStringList shapeNames();
QPainterPath shapePath(int shape, const QRectF &r, double corner);
const QStringList &dashNames();
const QStringList &capNames();

// Fonte da cor aplicada por uma máscara (sólida ou hachura).
struct PaintSource {
    QRgb fg, bg;
    int hatch = 0;
    QRgb at(int x, int y) const { return hatch == 0 || hatchOn(hatch, x, y) ? fg : bg; }
};
// dst = base + pintura, limitado pela máscara, pela seleção e por r.
void paintMask(QImage &dst, const QImage &base, const QImage &mask, QPoint maskOrg, QRect r,
               const Selection &sel, const PaintSource &src, int blend);
