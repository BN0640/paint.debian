#include "dialogs.h"
#include "app.h"
#include "icons.h"
#include "modal.h"
#include "panels.h"

QString humanSize(qint64 b) { return QLocale(QLocale::English).formattedDataSize(b, 1, QLocale::DataSizeTraditionalFormat); }

static QDialogButtonBox *okCancel(QDialog *d) {
    auto *b = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, d);
    QObject::connect(b, &QDialogButtonBox::accepted, d, &QDialog::accept);
    QObject::connect(b, &QDialogButtonBox::rejected, d, &QDialog::reject);
    return b;
}
// Cabeçalho com uma linha, como nos diálogos do paint.net
static QWidget *header(const QString &text, QWidget *parent) {
    auto *w = new QWidget(parent);
    auto *h = new QHBoxLayout(w);
    h->setContentsMargins(0, 2, 0, 0);
    auto *l = new QLabel(text, w);
    QPalette p = l->palette();
    p.setColor(QPalette::WindowText, p.color(QPalette::Highlight));
    l->setPalette(p);
    auto *f = new QFrame(w);
    f->setFrameShape(QFrame::HLine);
    f->setFrameShadow(QFrame::Sunken);
    h->addWidget(l);
    h->addWidget(f, 1);
    return w;
}
static QToolButton *resetBtn(QWidget *p) {
    auto *b = new QToolButton(p);
    b->setIcon(icon("reset"));
    b->setAutoRaise(true);
    b->setToolTip("Reset to default");
    return b;
}

// ================================================================ controles
SliderRow::SliderRow(const QString &label, double mn, double mx, double def, int dec, QWidget *parent) : QWidget(parent) {
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    if (!label.isEmpty()) v->addWidget(header(label, this));
    auto *h = new QHBoxLayout;
    const double f = std::pow(10, dec);
    slider_ = new QSlider(Qt::Horizontal, this);
    slider_->setRange(qRound(mn * f), qRound(mx * f));
    slider_->setMinimumWidth(200);
    slider_->setPageStep(qMax(1, int((mx - mn) * f / 10)));
    spin_ = new QDoubleSpinBox(this);
    spin_->setRange(mn, mx);
    spin_->setDecimals(dec);
    spin_->setSingleStep(dec == 0 ? 1 : dec == 1 ? .5 : .05);
    spin_->setFixedWidth(84);
    spin_->setKeyboardTracking(false);
    auto *r = resetBtn(this);
    h->addWidget(slider_, 1);
    h->addWidget(spin_);
    h->addWidget(r);
    v->addLayout(h);
    connect(slider_, &QSlider::valueChanged, this, [=, this](int i) {
        if (qRound(spin_->value() * f) != i) spin_->setValue(i / f);
    });
    connect(spin_, &QDoubleSpinBox::valueChanged, this, [=, this](double d) {
        slider_->setValue(qRound(d * f));
        emit changed(d);
    });
    connect(r, &QToolButton::clicked, this, [=, this] { spin_->setValue(def); });
    spin_->setValue(def);
    slider_->setValue(qRound(def * f));
}

AngleDial::AngleDial(QWidget *p) : QWidget(p) { setFixedSize(60, 60); }
void AngleDial::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(palette().color(QPalette::Mid), 1.5));
    p.setBrush(palette().base());
    p.drawEllipse(QRectF(rect()).adjusted(2, 2, -2, -2));
    const QPointF c = QRectF(rect()).center();
    const double a = a_ * M_PI / 180;
    const QPointF e = c + QPointF(std::cos(a), -std::sin(a)) * 25;
    p.setPen(QPen(palette().color(QPalette::Highlight), 2));
    p.drawLine(c, e);
    p.setBrush(palette().highlight());
    p.drawEllipse(c, 2, 2);
}
void AngleDial::mouseMoveEvent(QMouseEvent *e) {
    const QPointF d = e->position() - QRectF(rect()).center();
    double a = std::atan2(-d.y(), d.x()) * 180 / M_PI;
    if (e->modifiers() & Qt::ShiftModifier) a = std::round(a / 15) * 15;
    a_ = std::round(a * 100) / 100;
    update();
    emit changed(a_);
}

PointPad::PointPad(const QImage &img, QWidget *p) : QWidget(p) {
    bg_ = QPixmap::fromImage(thumbnail(img, {120, 120}));
    setFixedSize(bg_.size().expandedTo({24, 24}));
    setCursor(Qt::CrossCursor);
}
void PointPad::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.drawPixmap(rect(), bg_);
    const double x = (p_.x() + 1) / 2 * width(), y = (p_.y() + 1) / 2 * height();
    for (int k = 0; k < 2; ++k) {
        p.setPen(QPen(k ? Qt::black : Qt::white, k ? 1 : 3));
        p.drawLine(QPointF(x, 0), QPointF(x, height()));
        p.drawLine(QPointF(0, y), QPointF(width(), y));
    }
}
void PointPad::mouseMoveEvent(QMouseEvent *e) {
    auto f = [](double v, int n) { return std::round(qBound(-1.0, v / n * 2 - 1, 1.0) * 100) / 100; };
    p_ = QPointF(f(e->position().x(), width()), f(e->position().y(), height()));
    update();
    emit changed(p_);
}

// ---------------------------------------------------------------- curvas
CurveEditor::CurveEditor(QWidget *p) : QWidget(p) {
    setFixedSize(276, 276);
    setMouseTracking(true);
    setCursor(Qt::CrossCursor);
    resetAll();
}
void CurveEditor::resetAll() {
    for (auto &m : pts_) m = {{0, 0}, {255, 255}};
    update();
    emit changed();
}
void CurveEditor::setRgb(bool r) { rgb_ = r; update(); emit changed(); }
QVariantMap CurveEditor::params() const {
    QVariantMap m{{"rgb", rgb_}};
    const char *k[4] = {"l", "r", "g", "b"};
    for (int i = 0; i < 4; ++i) {
        QVariantList l;
        for (auto it = pts_[i].begin(); it != pts_[i].end(); ++it) l << QPointF(it.key(), it.value());
        m[k[i]] = l;
    }
    return m;
}
QPointF CurveEditor::toValue(QPointF v) const { return QPointF(qBound(0., v.x() - 10, 255.), qBound(0., 265 - v.y(), 255.)); }
QPointF CurveEditor::toView(QPointF v) const { return QPointF(v.x() + 10, 265 - v.y()); }
void CurveEditor::paintEvent(QPaintEvent *) {
    QPainter p(this);
    const QRect r(10, 10, 256, 256);
    p.fillRect(r, palette().base());
    QColor g = palette().color(QPalette::Text);
    g.setAlpha(50);
    p.setPen(g);
    for (int i = 0; i <= 4; ++i) {
        p.drawLine(10 + i * 64 - (i == 4), 10, 10 + i * 64 - (i == 4), 265);
        p.drawLine(10, 10 + i * 64 - (i == 4), 265, 10 + i * 64 - (i == 4));
    }
    p.drawLine(10, 265, 265, 10);
    p.setRenderHint(QPainter::Antialiasing);
    static const QColor cols[4] = {QColor(128, 128, 128), QColor(225, 60, 50), QColor(40, 160, 70), QColor(50, 110, 225)};
    for (int ch = rgb_ ? 1 : 0; ch <= (rgb_ ? 3 : 0); ++ch) {
        // Passa uma rampa de cinza pelo próprio efeito para desenhar a curva real.
        EffectCtx c;
        c.src = QImage(256, 1, QImage::Format_ARGB32);
        for (int i = 0; i < 256; ++i) c.src.setPixel(i, 0, qRgb(i, i, i));
        c.sel = c.src.rect();
        c.p = params();
        const QImage o = runEffect(*findEffect("Curves"), c, {});
        QPainterPath path;
        for (int i = 0; i < 256; ++i) {
            const QRgb q = o.pixel(i, 0);
            const QPointF v = toView(QPointF(i, ch <= 1 ? qRed(q) : ch == 2 ? qGreen(q) : qBlue(q)));
            if (i) path.lineTo(v); else path.moveTo(v);
        }
        const bool on = !rgb_ || (mask_ & (1 << (ch - 1)));
        QColor col = cols[ch];
        if (!on) col.setAlpha(90);
        p.setPen(QPen(col, 1.6));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        if (on) for (auto it = pts_[ch].begin(); it != pts_[ch].end(); ++it) {
            p.setBrush(col);
            p.drawEllipse(toView(QPointF(it.key(), it.value())), 4, 4);
        }
    }
}
void CurveEditor::mousePressEvent(QMouseEvent *e) {
    const QPointF v = toValue(e->position());
    const int first = rgb_ ? 1 : 0, last = rgb_ ? 3 : 0;
    int hit = -1;
    for (int ch = first; ch <= last; ++ch) {
        if (rgb_ && !(mask_ & (1 << (ch - 1)))) continue;
        for (auto it = pts_[ch].begin(); it != pts_[ch].end(); ++it)
            if (std::hypot(it.key() - v.x(), it.value() - v.y()) < 9) hit = it.key();
    }
    if (e->button() == Qt::RightButton) { // remove o ponto
        if (hit > 0 && hit < 255) for (auto &m : pts_) m.remove(hit);
        update();
        emit changed();
        return;
    }
    drag_ = hit >= 0 ? hit : qRound(v.x());
    mouseMoveEvent(e);
}
void CurveEditor::mouseMoveEvent(QMouseEvent *e) {
    const QPointF v = toValue(e->position());
    emit coordinates(QString("(%1, %2)").arg(qRound(v.x())).arg(qRound(v.y())));
    if (drag_ < 0 || !(e->buttons() & Qt::LeftButton)) return;
    int nx = qRound(v.x());
    const int first = rgb_ ? 1 : 0, last = rgb_ ? 3 : 0;
    if (drag_ == 0 || drag_ == 255) nx = drag_; // as pontas só sobem e descem
    else nx = qBound(1, nx, 254);
    for (int ch = first; ch <= last; ++ch) {
        if (rgb_ && !(mask_ & (1 << (ch - 1)))) continue;
        if (nx != drag_) pts_[ch].remove(drag_);
        pts_[ch][nx] = qRound(v.y());
    }
    drag_ = nx;
    update();
    emit changed();
}
void CurveEditor::mouseReleaseEvent(QMouseEvent *) { drag_ = -1; }

void HistogramView::setImage(const QImage &img, const QRect &r) {
    memset(hist, 0, sizeof hist);
    const QRect a = r & img.rect();
    const int step = qMax(1, int(std::sqrt(double(a.width()) * a.height() / 1e6)));
    for (int y = a.top(); y <= a.bottom(); y += step) {
        const QRgb *l = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = a.left(); x <= a.right(); x += step) {
            if (!qAlpha(l[x])) continue;
            ++hist[0][qRed(l[x])]; ++hist[1][qGreen(l[x])]; ++hist[2][qBlue(l[x])];
        }
    }
    update();
}
void HistogramView::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.fillRect(rect(), palette().base());
    p.setPen(palette().color(QPalette::Mid));
    p.drawRect(rect().adjusted(0, 0, -1, -1));
    QVector<int> all;
    for (auto &h : hist) for (int v : h) all << v;
    std::sort(all.begin(), all.end());
    const double mx = qMax(1, all[int(all.size() * 0.99)]);
    p.setRenderHint(QPainter::Antialiasing);
    static const QColor cols[3] = {QColor(225, 60, 50), QColor(40, 160, 70), QColor(50, 110, 225)};
    for (int ch = 0; ch < 3; ++ch) {
        QPainterPath path(QPointF(left_ ? width() - 1 : 1, height()));
        for (int i = 0; i < 256; ++i) {
            const double w = qMin(1.0, hist[ch][i] / mx) * (width() - 4), y = height() - 1 - i * (height() - 2) / 255.0;
            path.lineTo(left_ ? width() - 1 - w : 1 + w, y);
        }
        path.lineTo(left_ ? width() - 1 : 1, 0);
        QColor f = cols[ch];
        f.setAlpha(70);
        p.fillPath(path, f);
        p.setPen(QPen(cols[ch], 1));
        p.drawPath(path);
    }
}

// ================================================================ efeitos
const Effect &rotateZoomEffect() {
    static const Effect e = [] {
        Effect x;
        x.name = "Rotate / Zoom";
        x.icon = "rotozoom";
        x.params = {{Param::Angle, "angle", "Angle", 0, -180, 180, 2, {}, {}},
                    {Param::Double, "zoom", "Zoom", 1, 0.05, 16, 2, {}, {}},
                    {Param::Point, "pan", "Pan", 0, -1, 1, 2, {}, {}},
                    {Param::Bool, "tile", "Tiling", 0, 0, 1, 0, {}, {}}};
        x.prepare = [](const EffectCtx &c) -> std::shared_ptr<void> {
            const QPointF o = QRectF(c.sel).center();
            const QPointF pan(c.pt("pan").x() * c.sel.width() / 2, c.pt("pan").y() * c.sel.height() / 2);
            QTransform t = QTransform::fromTranslate(-o.x(), -o.y()) * QTransform().rotate(-c.d("angle")) *
                           QTransform::fromScale(c.d("zoom"), c.d("zoom")) * QTransform::fromTranslate(o.x() + pan.x(), o.y() + pan.y());
            QPoint at;
            QImage out = newImage(c.src.size(), kTransparent);
            QImage src = c.src;
            if (c.b("tile")) { // repete em volta para cobrir a área
                QImage big = newImage(src.size() * 3, kTransparent);
                for (int j = 0; j < 3; ++j)
                    for (int i = 0; i < 3; ++i) blendImage(big, src, QPoint(i * src.width(), j * src.height()));
                src = big;
                t = QTransform::fromTranslate(-c.src.width(), -c.src.height()) * t;
            }
            // Calcula só a área da camada.
            bool ok = false;
            const QTransform inv = t.inverted(&ok);
            uchar *bits = out.bits();
            const qsizetype bpl = out.bytesPerLine();
            const int q = qBound(1, int(std::ceil(1 / c.d("zoom"))), 5);
            parallelRows(0, out.height(), [&](int a, int b) {
                for (int y = a; y < b && !c.cancelled() && ok; ++y) {
                    QRgb *d = reinterpret_cast<QRgb *>(bits + y * bpl);
                    for (int x = 0; x < out.width(); ++x) {
                        double s[4] = {0, 0, 0, 0};
                        for (int k = 0; k < q * q; ++k) {
                            const QPointF p = inv.map(QPointF(x + (k % q + .5) / q, y + (k / q + .5) / q)) - QPointF(.5, .5);
                            const int ix = int(std::floor(p.x())), iy = int(std::floor(p.y()));
                            const double tx = p.x() - ix, ty = p.y() - iy;
                            for (int n = 0; n < 4; ++n) {
                                const int sx = ix + (n & 1), sy = iy + (n >> 1);
                                if (sx < 0 || sy < 0 || sx >= src.width() || sy >= src.height()) continue;
                                const QRgb v = reinterpret_cast<const QRgb *>(src.constScanLine(sy))[sx];
                                const double w = ((n & 1) ? tx : 1 - tx) * ((n >> 1) ? ty : 1 - ty) * qAlpha(v);
                                s[0] += qRed(v) * w; s[1] += qGreen(v) * w; s[2] += qBlue(v) * w; s[3] += w;
                            }
                        }
                        const int al = clamp255(qRound(s[3] / (q * q)));
                        d[x] = al ? qRgba(clamp255(qRound(s[0] / s[3])), clamp255(qRound(s[1] / s[3])), clamp255(qRound(s[2] / s[3])), al) : kTransparent;
                    }
                }
            });
            return std::make_shared<QImage>(out);
        };
        x.render = [](const EffectCtx &c, const Dst &d, const QRect &r) {
            const QImage &img = *static_cast<QImage *>(c.data.get());
            for (int y = r.top(); y <= r.bottom(); ++y)
                memcpy(d.row(y) + r.x(), img.constScanLine(y) + r.x() * 4, size_t(r.width()) * 4);
        };
        return x;
    }();
    return e;
}

EffectDialog::EffectDialog(const Effect &fx, Document *doc, QWidget *parent) : QDialog(parent), fx_(fx), doc_(doc) {
    setWindowTitle(fx.name);
    setWindowIcon(icon(fx.icon.isEmpty() ? "effect" : fx.icon));
    ctx_.src = doc->layer().img;
    ctx_.sel = doc->s.sel.isEmpty() ? doc->rect() : doc->s.sel.bounds & doc->rect();
    ctx_.primary = App::get()->primary;
    ctx_.secondary = App::get()->secondary;
    auto *root = new QVBoxLayout(this);
    root->setSizeConstraint(QLayout::SetMinimumSize);
    if (fx.dialog == "curves") buildCurves(root);
    else if (fx.dialog == "levels") buildLevels(root);
    else buildParams(root);
    root->addStretch();
    bar_ = new QProgressBar(this);
    bar_->setTextVisible(false);
    bar_->setFixedHeight(5);
    root->addWidget(bar_);
    root->addWidget(okCancel(this));
    delay_.setSingleShot(true);
    delay_.setInterval(60);
    connect(&delay_, &QTimer::timeout, this, &EffectDialog::start);
    connect(&runner_, &EffectRunner::progressed, this, [this](const QRect &r, int pct) {
        bar_->setValue(pct);
        doc_->setPreview(doc_->layer().id, runner_.result(), r);
    });
    connect(&runner_, &EffectRunner::finished, this, [this] { bar_->setValue(100); });
    start();
}
EffectDialog::~EffectDialog() { runner_.cancel(); }
void EffectDialog::schedule() { delay_.start(); }
void EffectDialog::start() {
    bar_->setValue(0);
    ctx_.p = params;
    runner_.start(fx_, ctx_, doc_->s.sel);
}
void EffectDialog::done(int r) {
    if (r == QDialog::Accepted) {
        if (delay_.isActive()) { delay_.stop(); start(); }
        QApplication::setOverrideCursor(Qt::WaitCursor);
        runner_.waitForFinished();
        QApplication::restoreOverrideCursor();
        result_ = runner_.result();
    }
    runner_.cancel();
    delay_.stop();
    doc_->clearPreview();
    QDialog::done(r);
}

void EffectDialog::buildParams(QVBoxLayout *l) {
    params = fx_.defaults();
    // Lembra os últimos valores usados em cada efeito durante a sessão.
    static QHash<QString, QVariantMap> lastUsed;
    if (lastUsed.contains(fx_.name))
        for (auto it = lastUsed[fx_.name].begin(); it != lastUsed[fx_.name].end(); ++it)
            if (params.contains(it.key())) params[it.key()] = it.value();
    connect(this, &QDialog::accepted, this, [this] { lastUsed[fx_.name] = params; });
    const QImage thumb = thumbnail(ctx_.src.copy(ctx_.sel), {120, 120});

    for (const Param &p : fx_.params) {
        const QString id = p.id;
        const QVariant cur = params[id];
        switch (p.kind) {
        case Param::Int: case Param::Double: {
            auto *r = new SliderRow(p.label, p.min, p.max, p.def, p.kind == Param::Int ? 0 : qMax(1, p.decimals), this);
            r->setValue(cur.toDouble());
            rows_[id] = r;
            connect(r, &SliderRow::changed, this, [this, id, p](double v) {
                params[id] = p.kind == Param::Int ? QVariant(qRound(v)) : QVariant(v);
                // Posterize: canais vinculados andam juntos.
                if (params.value("linked").toBool() && !linking_) {
                    linking_ = true;
                    for (SliderRow *o : std::as_const(rows_)) o->setValue(v);
                    linking_ = false;
                }
                schedule();
            });
            l->addWidget(r);
            break;
        }
        case Param::Bool: {
            auto *c = new QCheckBox(p.label, this);
            c->setChecked(cur.toBool());
            connect(c, &QCheckBox::toggled, this, [this, id](bool v) { params[id] = v; schedule(); });
            l->addWidget(c);
            break;
        }
        case Param::Choice: {
            l->addWidget(header(p.label, this));
            auto *c = new QComboBox(this);
            c->addItems(p.choices);
            c->setCurrentIndex(cur.toInt());
            connect(c, &QComboBox::currentIndexChanged, this, [this, id](int v) { params[id] = v; schedule(); });
            l->addWidget(c);
            break;
        }
        case Param::Angle: {
            l->addWidget(header(p.label, this));
            auto *h = new QHBoxLayout;
            auto *dial = new AngleDial(this);
            auto *sp = new QDoubleSpinBox(this);
            auto *rs = resetBtn(this);
            sp->setRange(-180, 180);
            sp->setDecimals(2);
            sp->setSuffix("°");
            sp->setKeyboardTracking(false);
            sp->setValue(cur.toDouble());
            dial->setAngle(cur.toDouble());
            h->addWidget(dial);
            h->addStretch();
            h->addWidget(sp);
            h->addWidget(rs);
            l->addLayout(h);
            connect(dial, &AngleDial::changed, sp, &QDoubleSpinBox::setValue);
            connect(sp, &QDoubleSpinBox::valueChanged, this, [this, id, dial](double v) { dial->setAngle(v); params[id] = v; schedule(); });
            connect(rs, &QToolButton::clicked, sp, [sp, p] { sp->setValue(p.def); });
            break;
        }
        case Param::Point: {
            l->addWidget(header(p.label, this));
            auto *h = new QHBoxLayout;
            auto *pad = new PointPad(thumb, this);
            auto *v = new QVBoxLayout;
            auto *sx = new SliderRow(QString(), -1, 1, p.defPt.x(), 2, this);
            auto *sy = new SliderRow(QString(), -1, 1, p.defPt.y(), 2, this);
            const QPointF c0 = cur.toPointF();
            sx->setValue(c0.x());
            sy->setValue(c0.y());
            pad->setPoint(c0);
            v->addWidget(sx);
            v->addWidget(sy);
            v->addStretch();
            h->addWidget(pad);
            h->addLayout(v, 1);
            l->addLayout(h);
            connect(pad, &PointPad::changed, this, [sx, sy](QPointF q) { sx->setValue(q.x()); sy->setValue(q.y()); });
            auto upd = [=, this] {
                const QPointF q(sx->value(), sy->value());
                pad->setPoint(q);
                params[id] = q;
                schedule();
            };
            connect(sx, &SliderRow::changed, this, upd);
            connect(sy, &SliderRow::changed, this, upd);
            break;
        }
        case Param::Color: {
            l->addWidget(header(p.label, this));
            auto *b = new QPushButton(this);
            auto paint = [b](QRgb c) { QPixmap pm(48, 16); pm.fill(QColor::fromRgb(c)); b->setIcon(pm); b->setIconSize({48, 16}); b->setText(QColor::fromRgb(c).name().toUpper()); };
            paint(cur.toUInt());
            connect(b, &QPushButton::clicked, this, [=, this] {
                QColorDialog cd(QColor::fromRgb(params[id].toUInt()), this);
                cd.setWindowTitle(p.label);
                cd.setOption(QColorDialog::DontUseNativeDialog);
                if (execDialog(cd) != QDialog::Accepted) return;
                const QColor c = cd.selectedColor();
                params[id] = c.rgb();
                paint(c.rgb());
                schedule();
            });
            l->addWidget(b);
            break;
        }
        case Param::Seed: {
            l->addWidget(header(p.label, this));
            auto *b = new QPushButton("Reseed", this);
            connect(b, &QPushButton::clicked, this, [this, id] { params[id] = int(QRandomGenerator::global()->bounded(1, 100000)); schedule(); });
            l->addWidget(b, 0, Qt::AlignLeft);
            break;
        }
        }
    }
}

void EffectDialog::buildCurves(QVBoxLayout *l) {
    auto *top = new QHBoxLayout;
    auto *mode = new QComboBox(this);
    mode->addItems({"Luminosity", "RGB"});
    auto *coord = new QLabel(this);
    top->addWidget(new QLabel("Transfer Map", this));
    top->addWidget(mode);
    top->addStretch();
    top->addWidget(coord);
    l->addLayout(top);
    auto *ed = new CurveEditor(this);
    l->addWidget(ed, 0, Qt::AlignHCenter);
    auto *chs = new QHBoxLayout;
    QVector<QCheckBox *> boxes;
    for (const char *n : {"Red", "Green", "Blue"}) {
        auto *c = new QCheckBox(n, this);
        c->setChecked(true);
        c->setVisible(false);
        chs->addWidget(c);
        boxes << c;
    }
    chs->addStretch();
    auto *reset = new QPushButton("Reset", this);
    chs->addWidget(reset);
    l->addLayout(chs);
    l->addWidget(new QLabel("Tip: Right-click to remove control points.", this));
    params = ed->params();
    for (QCheckBox *c : boxes)
        connect(c, &QCheckBox::toggled, this, [=] { ed->setChannelMask((boxes[0]->isChecked() ? 1 : 0) | (boxes[1]->isChecked() ? 2 : 0) | (boxes[2]->isChecked() ? 4 : 0)); });
    connect(mode, &QComboBox::currentIndexChanged, this, [=](int i) {
        ed->setRgb(i == 1);
        for (QCheckBox *c : boxes) c->setVisible(i == 1);
    });
    connect(reset, &QPushButton::clicked, ed, &CurveEditor::resetAll);
    connect(ed, &CurveEditor::coordinates, coord, &QLabel::setText);
    connect(ed, &CurveEditor::changed, this, [=, this] { params = ed->params(); schedule(); });
}

void EffectDialog::buildLevels(QVBoxLayout *l) {
    auto *g = new QGridLayout;
    auto *hIn = new HistogramView(true, this), *hOut = new HistogramView(false, this);
    hIn->setImage(ctx_.src, ctx_.sel);
    hOut->setImage(ctx_.src, ctx_.sel);
    auto slider = [&](int v) {
        auto *s = new QSlider(Qt::Vertical, this);
        s->setRange(0, 255);
        s->setValue(v);
        return s;
    };
    auto spin = [&](int v) {
        auto *s = new QSpinBox(this);
        s->setRange(0, 255);
        s->setValue(v);
        return s;
    };
    auto *inHi = spin(255), *inLo = spin(0), *outHi = spin(255), *outLo = spin(0);
    auto *sInHi = slider(255), *sInLo = slider(0), *sOutHi = slider(255), *sOutLo = slider(0);
    auto *gamma = new QDoubleSpinBox(this);
    gamma->setRange(0.1, 10);
    gamma->setDecimals(2);
    gamma->setSingleStep(.05);
    gamma->setValue(1);
    auto *sGamma = new QSlider(Qt::Vertical, this);
    sGamma->setRange(-100, 100); // escala logarítmica
    const QStringList titles{"Input Histogram", "Input", "Output", "Output Histogram"};
    const int cols[4] = {0, 1, 3, 5};
    for (int i = 0; i < 4; ++i) g->addWidget(new QLabel("<b>" + titles[i] + "</b>", this), 0, cols[i], 1, i == 1 || i == 2 ? 2 : 1);
    g->addWidget(hIn, 1, 0, 3, 1);
    auto *vi = new QVBoxLayout;
    vi->addWidget(inHi);
    vi->addStretch();
    vi->addWidget(inLo);
    g->addLayout(vi, 1, 1, 3, 1);
    auto *si = new QHBoxLayout;
    si->addWidget(sInLo);
    si->addWidget(sInHi);
    g->addLayout(si, 1, 2, 3, 1);
    auto *so = new QHBoxLayout;
    so->addWidget(sOutLo);
    so->addWidget(sGamma);
    so->addWidget(sOutHi);
    g->addLayout(so, 1, 3, 3, 1);
    auto *vo = new QVBoxLayout;
    vo->addWidget(outHi);
    vo->addStretch();
    vo->addWidget(gamma);
    vo->addStretch();
    vo->addWidget(outLo);
    g->addLayout(vo, 1, 4, 3, 1);
    g->addWidget(hOut, 1, 5, 3, 1);
    l->addLayout(g);

    auto *bot = new QHBoxLayout;
    QVector<QCheckBox *> ch;
    for (const char *n : {"R", "G", "B"}) {
        auto *c = new QCheckBox(n, this);
        c->setChecked(true);
        ch << c;
    }
    auto *autoB = new QPushButton("Auto", this), *reset = new QPushButton("Reset", this);
    bot->addWidget(autoB);
    bot->addWidget(reset);
    bot->addStretch();
    for (auto *c : ch) bot->addWidget(c);
    l->addLayout(bot);

    auto vals = std::make_shared<std::array<std::array<double, 3>, 5>>(); // inLo, inHi, gamma, outLo, outHi
    auto publish = [=, this] {
        const char *k[5] = {"inLow", "inHigh", "gamma", "outLow", "outHigh"};
        for (int i = 0; i < 5; ++i) params[k[i]] = QVariantList{(*vals)[size_t(i)][0], (*vals)[size_t(i)][1], (*vals)[size_t(i)][2]};
        schedule();
    };
    auto setAll = [=](int row, double v) {
        for (int c = 0; c < 3; ++c) if (ch[c]->isChecked()) (*vals)[size_t(row)][size_t(c)] = v;
    };
    auto init = [=] { for (int c = 0; c < 3; ++c) { (*vals)[0][size_t(c)] = 0; (*vals)[1][size_t(c)] = 255; (*vals)[2][size_t(c)] = 1; (*vals)[3][size_t(c)] = 0; (*vals)[4][size_t(c)] = 255; } };
    init();
    auto bind = [=, this](QSpinBox *s, QSlider *sl, int row) {
        connect(sl, &QSlider::valueChanged, s, &QSpinBox::setValue);
        connect(s, &QSpinBox::valueChanged, this, [=](int v) { sl->setValue(v); setAll(row, v); publish(); });
    };
    bind(inLo, sInLo, 0);
    bind(inHi, sInHi, 1);
    bind(outLo, sOutLo, 3);
    bind(outHi, sOutHi, 4);
    // Entrada e saída mínimas ficam sempre abaixo das máximas.
    connect(inLo, &QSpinBox::valueChanged, inHi, [=](int v) { if (inHi->value() <= v) inHi->setValue(qMin(255, v + 1)); if (v == 255) inLo->setValue(254); });
    connect(inHi, &QSpinBox::valueChanged, inLo, [=](int v) { if (inLo->value() >= v) inLo->setValue(qMax(0, v - 1)); if (v == 0) inHi->setValue(1); });
    connect(sGamma, &QSlider::valueChanged, gamma, [=](int v) { if (sGamma->hasFocus() || sGamma->isSliderDown()) gamma->setValue(std::pow(10, v / 100.0)); });
    connect(gamma, &QDoubleSpinBox::valueChanged, this, [=](double v) {
        if (!sGamma->isSliderDown()) sGamma->setValue(qRound(std::log10(v) * 100));
        setAll(2, v);
        publish();
    });
    connect(autoB, &QPushButton::clicked, this, [=] {
        init();
        for (int c = 0; c < 3; ++c) {
            qint64 n = 0, acc = 0;
            for (int v : hIn->hist[c]) n += v;
            int lo = 0, hi = 255;
            while (lo < 254 && (acc += hIn->hist[c][lo]) <= n / 200) ++lo;
            acc = 0;
            while (hi > lo + 1 && (acc += hIn->hist[c][hi]) <= n / 200) --hi;
            if (ch[c]->isChecked()) { (*vals)[0][size_t(c)] = lo; (*vals)[1][size_t(c)] = hi; }
        }
        publish();
    });
    connect(reset, &QPushButton::clicked, this, [=] {
        inLo->setValue(0); inHi->setValue(255); gamma->setValue(1); outLo->setValue(0); outHi->setValue(255);
        init();
        publish();
    });
    connect(&runner_, &EffectRunner::finished, hOut, [=, this] { hOut->setImage(runner_.result(), ctx_.sel); });
    publish();
    delay_.stop();
}

// ================================================================ tamanhos
static QSpinBox *pxSpin(int v, QWidget *p) {
    auto *s = new QSpinBox(p);
    s->setRange(1, kMaxSide);
    s->setValue(v);
    s->setSuffix(" px");
    return s;
}

NewImageDialog::NewImageDialog(QSize init, double dpi, QWidget *parent) : QDialog(parent) {
    setWindowTitle("New");
    setWindowIcon(icon("new"));
    auto *root = new QVBoxLayout(this);
    auto *info = new QLabel(this);
    root->addWidget(info);
    auto *keep = new QCheckBox("Maintain aspect ratio", this);
    root->addWidget(keep);
    root->addWidget(header("Pixel size", this));
    auto *f = new QFormLayout;
    w_ = pxSpin(init.width(), this);
    h_ = pxSpin(init.height(), this);
    dpi_ = new QDoubleSpinBox(this);
    dpi_->setRange(1, 10000);
    dpi_->setValue(dpi);
    dpi_->setSuffix(" pixels/inch");
    f->addRow("Width:", w_);
    f->addRow("Height:", h_);
    f->addRow("Resolution:", dpi_);
    root->addLayout(f);
    auto *print = new QLabel(this);
    root->addWidget(header("Print size", this));
    root->addWidget(print);
    auto *bb = okCancel(this);
    root->addWidget(bb);
    auto upd = [=, this] {
        info->setText("New size: " + humanSize(4LL * w_->value() * h_->value()));
        print->setText(QString("%1 × %2 cm").arg(w_->value() / dpi_->value() * 2.54, 0, 'f', 2).arg(h_->value() / dpi_->value() * 2.54, 0, 'f', 2));
        bb->button(QDialogButtonBox::Ok)->setEnabled(validSize(size()));
    };
    connect(keep, &QCheckBox::toggled, this, [this] { ratio_ = double(w_->value()) / h_->value(); });
    connect(w_, &QSpinBox::valueChanged, this, [=, this](int v) {
        if (keep->isChecked() && !busy_) { busy_ = true; h_->setValue(qMax(1, qRound(v / ratio_))); busy_ = false; }
        upd();
    });
    connect(h_, &QSpinBox::valueChanged, this, [=, this](int v) {
        if (keep->isChecked() && !busy_) { busy_ = true; w_->setValue(qMax(1, qRound(v * ratio_))); busy_ = false; }
        upd();
    });
    connect(dpi_, &QDoubleSpinBox::valueChanged, this, upd);
    upd();
    w_->setFocus();
    w_->selectAll();
}

ResizeDialog::ResizeDialog(QSize cur, double dpi, bool canvas, int anchor, QWidget *parent) : QDialog(parent), cur_(cur) {
    setWindowTitle(canvas ? "Canvas Size" : "Resize");
    setWindowIcon(icon(canvas ? "canvassize" : "resize"));
    auto *root = new QVBoxLayout(this);
    auto *info = new QLabel(this);
    root->addWidget(info);
    if (!canvas) {
        auto *f = new QFormLayout;
        method_ = new QComboBox(this);
        method_->addItems({"Bicubic", "Lanczos", "Bilinear", "Fant", "Nearest Neighbor"});
        f->addRow("Resampling:", method_);
        root->addLayout(f);
    }
    auto *g = new QGridLayout;
    byPct_ = new QRadioButton("By percentage:", this);
    byAbs_ = new QRadioButton("By absolute size:", this);
    pct_ = new QSpinBox(this);
    pct_->setRange(1, 2000);
    pct_->setValue(100);
    pct_->setSuffix(" %");
    g->addWidget(byPct_, 0, 0);
    g->addWidget(pct_, 0, 1);
    g->addWidget(byAbs_, 1, 0);
    root->addLayout(g);
    byAbs_->setChecked(true);
    keep_ = new QCheckBox("Maintain aspect ratio", this);
    keep_->setChecked(!canvas);
    root->addWidget(keep_);
    root->addWidget(header("Pixel size", this));
    auto *f = new QFormLayout;
    w_ = pxSpin(cur.width(), this);
    h_ = pxSpin(cur.height(), this);
    dpi_ = new QDoubleSpinBox(this);
    dpi_->setRange(1, 10000);
    dpi_->setValue(dpi);
    dpi_->setSuffix(" pixels/inch");
    f->addRow("Width:", w_);
    f->addRow("Height:", h_);
    f->addRow("Resolution:", dpi_);
    root->addLayout(f);
    root->addWidget(header("Print size", this));
    auto *f2 = new QFormLayout;
    pw_ = new QDoubleSpinBox(this);
    ph_ = new QDoubleSpinBox(this);
    for (auto *s : {pw_, ph_}) { s->setRange(0.01, 100000); s->setSuffix(" cm"); s->setKeyboardTracking(false); }
    f2->addRow("Width:", pw_);
    f2->addRow("Height:", ph_);
    root->addLayout(f2);
    if (canvas) {
        root->addWidget(header("Anchor", this));
        anchorBox_ = new QComboBox(this);
        anchorBox_->addItems({"Top Left", "Top", "Top Right", "Left", "Middle", "Right", "Bottom Left", "Bottom", "Bottom Right"});
        root->addWidget(anchorBox_);
        auto *grid = new QGridLayout;
        grid->setSpacing(2);
        auto *grp = new QButtonGroup(this);
        for (int i = 0; i < 9; ++i) {
            auto *b = new QToolButton(this);
            b->setCheckable(true);
            b->setFixedSize(34, 28);
            b->setText(QStringList{"↖", "↑", "↗", "←", "•", "→", "↙", "↓", "↘"}[i]);
            b->setStyleSheet("QToolButton{border:1px solid palette(mid)}QToolButton:checked{background:palette(highlight)}");
            grp->addButton(b, i);
            grid->addWidget(b, i / 3, i % 3);
        }
        auto *hb = new QHBoxLayout;
        hb->addStretch();
        hb->addLayout(grid);
        hb->addStretch();
        root->addLayout(hb);
        connect(grp, &QButtonGroup::idClicked, anchorBox_, &QComboBox::setCurrentIndex);
        connect(anchorBox_, &QComboBox::currentIndexChanged, this, [grp](int i) { grp->button(i)->setChecked(true); });
        anchorBox_->setCurrentIndex(anchor);
        grp->button(anchor)->setChecked(true);
    }
    auto *bb = okCancel(this);
    root->addWidget(bb);

    auto upd = [=, this] {
        const bool p = byPct_->isChecked();
        pct_->setEnabled(p);
        for (QWidget *x : {static_cast<QWidget *>(w_), static_cast<QWidget *>(h_), static_cast<QWidget *>(pw_), static_cast<QWidget *>(ph_), static_cast<QWidget *>(keep_)}) x->setEnabled(!p);
        busy_ = true;
        if (p) {
            w_->setValue(qMax(1, qRound(cur_.width() * pct_->value() / 100.0)));
            h_->setValue(qMax(1, qRound(cur_.height() * pct_->value() / 100.0)));
        }
        pw_->setValue(w_->value() / dpi_->value() * 2.54);
        ph_->setValue(h_->value() / dpi_->value() * 2.54);
        busy_ = false;
        info->setText("New size: " + humanSize(4LL * w_->value() * h_->value()));
        bb->button(QDialogButtonBox::Ok)->setEnabled(validSize(size()));
    };
    connect(byPct_, &QRadioButton::toggled, this, upd);
    connect(pct_, &QSpinBox::valueChanged, this, upd);
    connect(dpi_, &QDoubleSpinBox::valueChanged, this, upd);
    auto link = [=, this](bool width) {
        if (busy_) return;
        busy_ = true;
        if (keep_->isChecked()) {
            if (width) h_->setValue(qMax(1, qRound(double(w_->value()) * cur_.height() / cur_.width())));
            else w_->setValue(qMax(1, qRound(double(h_->value()) * cur_.width() / cur_.height())));
        }
        busy_ = false;
        upd();
    };
    connect(w_, &QSpinBox::valueChanged, this, [=] { link(true); });
    connect(h_, &QSpinBox::valueChanged, this, [=] { link(false); });
    connect(pw_, &QDoubleSpinBox::valueChanged, this, [=, this](double v) { if (!busy_) w_->setValue(qMax(1, qRound(v / 2.54 * dpi_->value()))); });
    connect(ph_, &QDoubleSpinBox::valueChanged, this, [=, this](double v) { if (!busy_) h_->setValue(qMax(1, qRound(v / 2.54 * dpi_->value()))); });
    connect(keep_, &QCheckBox::toggled, this, [=](bool on) { if (on) link(true); });
    upd();
    w_->setFocus();
    w_->selectAll();
}
Resample ResizeDialog::resample() const {
    static const Resample m[] = {Resample::Bicubic, Resample::Lanczos, Resample::Bilinear, Resample::Fant, Resample::NearestNeighbor};
    return method_ ? m[method_->currentIndex()] : Resample::Bicubic;
}

// ================================================================ camada
LayerDialog::LayerDialog(Document *d, int idx, QWidget *parent) : QDialog(parent) {
    setWindowTitle("Layer Properties");
    setWindowIcon(icon("layer-props"));
    const Layer l = d->s.layers[idx];
    auto *root = new QVBoxLayout(this);
    root->addWidget(header("General", this));
    auto *f = new QFormLayout;
    auto *name = new QLineEdit(l.name, this);
    f->addRow("Name:", name);
    auto *vis = new QCheckBox("Visible", this);
    vis->setChecked(l.visible);
    f->addRow(QString(), vis);
    root->addLayout(f);
    root->addWidget(header("Blending", this));
    auto *f2 = new QFormLayout;
    auto *mode = new QComboBox(this);
    for (int i = 0; i < int(BlendMode::Count); ++i) mode->addItem(blendModeName(BlendMode(i)));
    mode->setMaxVisibleItems(14);
    mode->setCurrentIndex(int(l.mode));
    f2->addRow("Mode:", mode);
    auto *op = new SliderRow(QString(), 0, 255, 255, 0, this);
    op->setValue(l.opacity);
    f2->addRow("Opacity:", op);
    root->addLayout(f2);
    root->addWidget(okCancel(this));
    auto upd = [=] {
        Layer &x = d->s.layers[idx];
        x.name = name->text();
        x.visible = vis->isChecked();
        x.mode = BlendMode(mode->currentIndex());
        x.opacity = int(op->value());
        d->structure();
    };
    connect(name, &QLineEdit::textChanged, this, upd);
    connect(vis, &QCheckBox::toggled, this, upd);
    connect(mode, &QComboBox::currentIndexChanged, this, upd);
    connect(op, &SliderRow::changed, this, upd);
    name->selectAll();
    name->setFocus();
}

// ================================================================ salvar
SaveConfigDialog::SaveConfigDialog(const QImage &img, const FileType &t, const QVariantMap &o, QWidget *parent)
    : QDialog(parent), opts(o), img_(img), type_(t) {
    setWindowTitle("Save Configuration");
    setWindowIcon(icon("save"));
    auto *h = new QHBoxLayout(this);
    auto *left = new QVBoxLayout;
    h->addLayout(left);
    left->addWidget(header(t.name + " Settings", this));
    auto slider = [&](const char *key, const QString &label, int mn, int mx) {
        auto *s = new SliderRow(label, mn, mx, defaultSaveOptions(t.fmt).value(key).toInt(), 0, this);
        s->setValue(opts.value(key).toInt());
        connect(s, &SliderRow::changed, this, [this, key](double v) { opts[key] = int(v); refresh(); });
        left->addWidget(s);
        return s;
    };
    auto check = [&](const char *key, const QString &label) {
        auto *c = new QCheckBox(label, this);
        c->setChecked(opts.value(key).toBool());
        connect(c, &QCheckBox::toggled, this, [this, key](bool v) { opts[key] = v; refresh(); });
        left->addWidget(c);
        return c;
    };
    if (opts.contains("quality")) {
        auto *q = slider("quality", "Quality", 0, 100);
        if (opts.contains("lossless")) {
            auto *c = check("lossless", "Lossless");
            q->setEnabled(!c->isChecked());
            connect(c, &QCheckBox::toggled, q, &QWidget::setDisabled);
        }
    }
    if (opts.contains("progressive")) check("progressive", "Progressive");
    if (opts.contains("colors")) slider("colors", "Palette size", 2, 256);
    if (opts.contains("depth")) {
        left->addWidget(header("Bit Depth", this));
        auto *c = new QComboBox(this);
        c->addItems({"Auto-detect", "32-bit", "24-bit", "8-bit"});
        c->setCurrentIndex(opts["depth"].toInt());
        left->addWidget(c);
        auto *dit = slider("dither", "Dithering level", 0, 100);
        dit->setEnabled(c->currentIndex() == 3);
        connect(c, &QComboBox::currentIndexChanged, this, [=, this](int i) { opts["depth"] = i; dit->setEnabled(i == 3); refresh(); });
    } else if (opts.contains("dither")) slider("dither", "Dithering level", 0, 100);
    if (opts.contains("compress")) check("compress", "LZW compression");
    left->addStretch();
    auto *def = new QPushButton("Defaults", this);
    left->addWidget(def, 0, Qt::AlignLeft);
    connect(def, &QPushButton::clicked, this, [this] { opts = defaultSaveOptions(type_.fmt); done(2); });
    left->addWidget(okCancel(this));

    auto *right = new QVBoxLayout;
    size_ = new QLabel("Preview, file size: (calculating)", this);
    right->addWidget(size_);
    auto *sc = new QScrollArea(this);
    sc->setMinimumSize(480, 400);
    sc->setAlignment(Qt::AlignCenter);
    preview_ = new QLabel(sc);
    sc->setWidget(preview_);
    sc->setWidgetResizable(false);
    right->addWidget(sc, 1);
    h->addLayout(right, 1);
    delay_.setSingleShot(true);
    delay_.setInterval(250);
    connect(&watch_, &QFutureWatcherBase::finished, this, [this] {
        if (again_) { again_ = false; refresh(); return; }
        const auto r = watch_.result();
        size_->setText(r.first ? "Preview, file size: " + humanSize(r.first) : QString("Preview is not available."));
        if (!r.second.isNull()) {
            QImage show(r.second.size(), QImage::Format_RGB32);
            QPainter p(&show);
            drawChecker(p, show.rect(), 8);
            p.drawImage(0, 0, r.second);
            p.end();
            preview_->setPixmap(QPixmap::fromImage(show));
            preview_->adjustSize();
        }
    });
    connect(&delay_, &QTimer::timeout, this, [this] {
        if (watch_.isRunning()) { again_ = true; return; }
        const QImage im = img_;
        const QByteArray fmt = type_.fmt;
        const QVariantMap op = opts;
        watch_.setFuture(QtConcurrent::run([im, fmt, op] {
            QString e;
            const QByteArray b = encodeImage(im, fmt, op, &e);
            return QPair<qint64, QImage>(b.size(), QImage::fromData(b));
        }));
    });
    refresh();
}
SaveConfigDialog::~SaveConfigDialog() { watch_.waitForFinished(); }
void SaveConfigDialog::refresh() {
    size_->setText("Preview, file size: (calculating)");
    delay_.start();
}

// ================================================================ configurações
SettingsDialog::SettingsDialog(QWidget *parent) : QDialog(parent) {
    setWindowTitle("Settings");
    setWindowIcon(icon("settings"));
    App *a = App::get();
    auto *root = new QVBoxLayout(this);
    root->addWidget(header("User Interface", this));
    auto *f = new QFormLayout;
    auto *theme = new QComboBox(this);
    theme->addItems({"Use system setting", "Light", "Dark"});
    theme->setCurrentIndex(a->theme);
    f->addRow("Color scheme:", theme);
    auto *units = new QComboBox(this);
    units->addItems({"Pixels", "Inches", "Centimeters"});
    units->setCurrentIndex(a->units);
    f->addRow("Units:", units);
    root->addLayout(f);
    auto *tr = new QCheckBox("Translucent windows", this);
    tr->setChecked(a->translucent);
    root->addWidget(tr);
    root->addWidget(header("Tools", this));
    auto *reset = new QPushButton("Reset tool settings to defaults", this);
    root->addWidget(reset, 0, Qt::AlignLeft);
    root->addStretch();
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(bb);
    setMinimumWidth(360);
    connect(theme, &QComboBox::currentIndexChanged, this, [a](int i) { a->theme = i; a->applyTheme(); });
    connect(units, &QComboBox::currentIndexChanged, this, [a](int i) { a->units = i; a->notifyView(); });
    connect(tr, &QCheckBox::toggled, this, [a](bool v) { a->translucent = v; a->notifyView(); });
    connect(reset, &QPushButton::clicked, this, [a] {
        a->opt = ToolOptions();
        a->opt.font = QApplication::font().family();
        a->notifyOptions();
    });
}
