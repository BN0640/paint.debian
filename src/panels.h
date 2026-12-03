// Janelas flutuantes: Tools, History, Layers e Colors.
#pragma once
#include "canvas.h"
#include "tools.h"

// Moldura arrastável que fica sobre a área de desenho e gruda nas bordas.
class FloatWindow : public QWidget {
    Q_OBJECT
public:
    FloatWindow(const QString &key, const QString &title, QWidget *content, QWidget *parent, bool resizable = false);
    enum Corner { TopLeft = 0, TopRight = 1, BottomLeft = 2, BottomRight = 3 };
    void setHome(Corner c, QSize size = QSize());
    void resetPlace();
    void place();            // reposiciona conforme o canto de ancoragem
    void savePlace();
    void restorePlace();
    void fitContent();
signals:
    void visibilityChanged(bool visible);
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void enterEvent(QEnterEvent *) override;
    void leaveEvent(QEvent *) override;
    void showEvent(QShowEvent *) override;
    void hideEvent(QHideEvent *) override;
    bool eventFilter(QObject *, QEvent *) override;
private:
    void anchor();
    void updateOpacity(bool hovered);
    QString key_, title_;
    QWidget *content_;
    QToolButton *close_;
    bool translucent_ = false;
    Corner home_ = TopLeft, corner_ = TopLeft;
    QSize homeSize_;
    QPoint offset_{8, 8}, dragStart_, dragPos_;
    QSize dragSize_;
    int mode_ = 0; // 1 = mover, 2 = redimensionar
    bool resizable_;
};

class ToolsPanel : public QWidget {
    Q_OBJECT
public:
    explicit ToolsPanel(QWidget *parent = nullptr);
    void setCurrent(ToolId id);
signals:
    void chosen(ToolId id);
private:
    QVector<QToolButton *> buttons_;
};

class HistoryPanel : public QWidget {
    Q_OBJECT
public:
    explicit HistoryPanel(QWidget *parent = nullptr);
    void setDocument(Document *d);
    void setTool(Tool *t);
    void refresh();
signals:
    void jump(int pos);
    void undo();
    void redo();
private:
    QListWidget *list_;
    QToolButton *rew_, *undo_, *redo_, *ff_;
    QPointer<Document> doc_;
    QPointer<Tool> tool_;
    bool busy_ = false;
};

class LayerList;
class LayersPanel : public QWidget {
    Q_OBJECT
public:
    explicit LayersPanel(QWidget *parent = nullptr);
    void setDocument(Document *d);
    QToolButton *add, *del, *dup, *merge, *up, *down, *props;
signals:
    void activate(int index);
    void toggleVisible(int index);
    void moveLayer(int from, int to);
    void properties(int index);
private:
    void refresh();
    LayerList *list_;
    QPointer<Document> doc_;
    QTimer thumbs_;
};

class ColorWheel : public QWidget {
    Q_OBJECT
public:
    explicit ColorWheel(QWidget *parent = nullptr);
    void setHsv(double h, double s, double v);
    QSize sizeHint() const override { return {148, 148}; }
signals:
    void changed(double h, double s);
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void resizeEvent(QResizeEvent *) override { wheel_ = QImage(); }
private:
    void pick(QPointF p, bool ctrl);
    double h_ = 0, s_ = 0, v_ = 0;
    QImage wheel_;
};

class ColorSlider : public QWidget {
    Q_OBJECT
public:
    ColorSlider(int max, QWidget *parent = nullptr);
    void setValue(int v);
    int value() const { return value_; }
    void setColors(const QVector<QColor> &stops, bool checker = false);
signals:
    void changed(int v);
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
private:
    void pick(double x);
    int max_, value_ = 0;
    QVector<QColor> stops_;
    bool checker_ = false;
};

class ColorsPanel : public QWidget {
    Q_OBJECT
public:
    explicit ColorsPanel(QWidget *parent = nullptr);
    bool expanded() const { return expanded_; }
    void setExpanded(bool e);
signals:
    void sizeMayChange();
private:
    void sync();
    void apply(QColor c);
    class Swatches *swatches_;
    class PaletteGrid *palette_;
    QComboBox *which_;
    QPushButton *more_;
    ColorWheel *wheel_;
    QWidget *right_;
    ColorSlider *sl_[7];
    QSpinBox *sp_[7];
    QLineEdit *hex_;
    double h_ = 0, s_ = 0, v_ = 0;
    bool expanded_ = true, busy_ = false;
};

// Miniaturas das imagens abertas, no topo da janela.
class ImageStrip : public QWidget {
    Q_OBJECT
public:
    explicit ImageStrip(QWidget *parent = nullptr);
    void setDocuments(const QVector<Document *> &docs, int current);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return {80, 50}; }
    void invalidate(Document *d);
signals:
    void chosen(int index);
    void closeRequested(int index);
    void moveRequested(int from, int to);    // arrastar uma miniatura
    void sortRequested(int mode);            // menu do botão direito (veja App::stripSort)
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void contextMenuEvent(QContextMenuEvent *) override;
    void leaveEvent(QEvent *) override { hover_ = -1; update(); }
    void wheelEvent(QWheelEvent *) override;
    bool event(QEvent *) override;
private:
    QRect cell(int i) const;
    QRect closeRect(int i) const;
    QVector<QPointer<Document>> docs_;
    QHash<Document *, QPixmap> cache_;
    int cur_ = 0, hover_ = -1, scroll_ = 0;
    int press_ = -1, dropAt_ = -1;   // arrasto: miniatura pega e posição de destino
    QPoint pressPos_;
    int dropIndex(QPoint p) const;
};

QImage thumbnail(const QImage &img, QSize box); // com xadrez sob a transparência
void drawChecker(QPainter &p, const QRectF &r, int cell = 4);
