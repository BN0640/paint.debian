// Área de desenho: zoom, rolagem, réguas, grade e contorno da seleção.
#pragma once
#include "app.h"

class Tool;

class Canvas : public QWidget {
    Q_OBJECT
public:
    explicit Canvas(QWidget *parent = nullptr);
    void setDocument(Document *d);
    Document *doc() const { return doc_; }
    void setTool(Tool *t);
    Tool *tool() const { return tool_; }

    double zoom() const { return zoom_; }
    QPointF pos() const { return pos_; }            // ponto do documento no canto da tela
    QPointF toDoc(QPointF v) const { return v / zoom_ + pos_; }
    QPointF toView(QPointF d) const { return (d - pos_) * zoom_; }
    QRectF toView(const QRectF &r) const { return QRectF(toView(r.topLeft()), r.size() * zoom_); }
    void setPos(QPointF p);
    void setZoom(double z, QPointF viewAnchor);
    void setZoom(double z) { setZoom(z, QRectF(rect()).center()); }
    void zoomIn(QPointF anchor);
    void zoomOut(QPointF anchor);
    void zoomIn() { zoomIn(QRectF(rect()).center()); }
    void zoomOut() { zoomOut(QRectF(rect()).center()); }
    void fitWindow(bool allowEnlarge = false);
    void zoomToRect(const QRectF &docRect);
    bool isFit() const { return fit_; }
    QRectF scrollRange() const;                      // limites de pos()
    void updateCursor();
    void refreshAll() { cacheDirty_ = rect(); update(); }
    QPointF lastMouse() const { return lastView_; }
    bool mouseInside() const { return inside_; }
    void panBy(QPointF viewDelta) { setPos(pos_ - viewDelta / zoom_); }

signals:
    void viewChanged();
    void mouseMoved(const QPointF &docPos, bool inside);

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void keyReleaseEvent(QKeyEvent *) override;
    void leaveEvent(QEvent *) override;
    void enterEvent(QEnterEvent *) override;
    void focusOutEvent(QFocusEvent *) override;
    void tabletEvent(QTabletEvent *) override;
    void inputMethodEvent(QInputMethodEvent *) override;
    QVariant inputMethodQuery(Qt::InputMethodQuery q) const override;
    bool event(QEvent *) override;

private:
    void renderCache(const QRect &r);
    void drawAnts(QPainter &p);
    QPointer<Document> doc_;
    Tool *tool_ = nullptr;
    double zoom_ = 1;
    QPointF pos_;
    bool fit_ = true;
    QImage cache_;
    QRect cacheDirty_;
    QTimer ants_;
    int antOffset_ = 0;
    bool space_ = false, panning_ = false, inside_ = false, toolDown_ = false;
    Qt::MouseButton toolButton_ = Qt::NoButton;
    QPointF panStart_, lastView_;
    double pressure_ = 1;
    QPixmap checker_;
};

class Ruler : public QWidget {
    Q_OBJECT
public:
    Ruler(Canvas *c, Qt::Orientation o, QWidget *parent = nullptr);
    void setMark(double docPos);
protected:
    void paintEvent(QPaintEvent *) override;
private:
    Canvas *c_;
    Qt::Orientation o_;
    double mark_ = -1e9;
};

// Canvas + réguas + barras de rolagem
class CanvasView : public QWidget {
    Q_OBJECT
public:
    explicit CanvasView(QWidget *parent = nullptr);
    Canvas *canvas;
private:
    void syncBars();
    QScrollBar *h_, *v_;
    Ruler *rh_, *rv_;
    QWidget *corner_;
    bool syncing_ = false;
};
