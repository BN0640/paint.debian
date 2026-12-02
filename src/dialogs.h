// Caixas de diálogo.
#pragma once
#include "core.h"
#include "effects.h"
#include "fileio.h"

// Linha com rótulo, controle deslizante, número e botão de restaurar.
class SliderRow : public QWidget {
    Q_OBJECT
public:
    SliderRow(const QString &label, double min, double max, double def, int decimals, QWidget *parent = nullptr);
    double value() const { return spin_->value(); }
    void setValue(double v) { spin_->setValue(v); }
signals:
    void changed(double v);
private:
    QSlider *slider_;
    QDoubleSpinBox *spin_;
};

class AngleDial : public QWidget {
    Q_OBJECT
public:
    explicit AngleDial(QWidget *parent = nullptr);
    void setAngle(double a) { a_ = a; update(); }
signals:
    void changed(double a);
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override { mouseMoveEvent(e); }
    void mouseMoveEvent(QMouseEvent *e) override;
private:
    double a_ = 0;
};

class PointPad : public QWidget {
    Q_OBJECT
public:
    PointPad(const QImage &img, QWidget *parent = nullptr);
    void setPoint(QPointF p) { p_ = p; update(); }
signals:
    void changed(QPointF p);
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override { mouseMoveEvent(e); }
    void mouseMoveEvent(QMouseEvent *e) override;
private:
    QPixmap bg_;
    QPointF p_;
};

class CurveEditor : public QWidget {
    Q_OBJECT
public:
    explicit CurveEditor(QWidget *parent = nullptr);
    void setRgb(bool rgb);
    bool rgb() const { return rgb_; }
    void setChannelMask(int m) { mask_ = m; update(); }
    void resetAll();
    QVariantMap params() const;
signals:
    void changed();
    void coordinates(const QString &t);
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
private:
    QPointF toValue(QPointF v) const;
    QPointF toView(QPointF v) const;
    QMap<int, int> pts_[4]; // L, R, G, B
    bool rgb_ = false;
    int mask_ = 7, drag_ = -1;
};

class HistogramView : public QWidget {
    Q_OBJECT
public:
    HistogramView(bool left, QWidget *parent = nullptr) : QWidget(parent), left_(left) { setMinimumSize(90, 256); }
    void setImage(const QImage &img, const QRect &r);
    int hist[3][256] = {};
protected:
    void paintEvent(QPaintEvent *) override;
private:
    bool left_;
};

class EffectDialog : public QDialog {
    Q_OBJECT
public:
    EffectDialog(const Effect &fx, Document *doc, QWidget *parent);
    ~EffectDialog() override;
    QVariantMap params;
    QImage result() const { return result_; }
protected:
    void done(int r) override;
private:
    void buildParams(QVBoxLayout *l);
    void buildCurves(QVBoxLayout *l);
    void buildLevels(QVBoxLayout *l);
    void schedule();
    void start();
    const Effect &fx_;
    Document *doc_;
    EffectCtx ctx_;
    EffectRunner runner_;
    QTimer delay_;
    QProgressBar *bar_;
    QImage result_;
    QHash<QString, SliderRow *> rows_;
    bool linking_ = false;
};
// Efeito Layers > Rotate / Zoom (usa o mesmo diálogo, com prévia).
const Effect &rotateZoomEffect();

class NewImageDialog : public QDialog {
    Q_OBJECT
public:
    NewImageDialog(QSize initial, double dpi, QWidget *parent);
    QSize size() const { return {w_->value(), h_->value()}; }
    double dpi() const { return dpi_->value(); }
private:
    QSpinBox *w_, *h_;
    QDoubleSpinBox *dpi_;
    double ratio_ = 1;
    bool busy_ = false;
};

class ResizeDialog : public QDialog {
    Q_OBJECT
public:
    ResizeDialog(QSize current, double dpi, bool canvas, int anchor, QWidget *parent);
    QSize size() const { return {w_->value(), h_->value()}; }
    double dpi() const { return dpi_->value(); }
    Resample resample() const;
    int anchor() const { return anchorBox_ ? anchorBox_->currentIndex() : 4; }
private:
    QSize cur_;
    QComboBox *method_ = nullptr, *anchorBox_ = nullptr;
    QSpinBox *w_, *h_, *pct_;
    QDoubleSpinBox *dpi_, *pw_, *ph_;
    QCheckBox *keep_;
    QRadioButton *byPct_, *byAbs_;
    bool busy_ = false;
};

class LayerDialog : public QDialog {
    Q_OBJECT
public:
    LayerDialog(Document *doc, int index, QWidget *parent);
};

class SaveConfigDialog : public QDialog {
    Q_OBJECT
public:
    SaveConfigDialog(const QImage &img, const FileType &type, const QVariantMap &opts, QWidget *parent);
    ~SaveConfigDialog() override;
    QVariantMap opts;
private:
    void refresh();
    QImage img_;
    FileType type_;
    QLabel *size_, *preview_;
    QTimer delay_;
    QFutureWatcher<QPair<qint64, QImage>> watch_;
    bool again_ = false;
};

class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit SettingsDialog(QWidget *parent);
};

QString humanSize(qint64 bytes);
