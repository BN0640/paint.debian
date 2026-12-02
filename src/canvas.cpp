#include "canvas.h"
#include "tools.h"

static const double kZooms[] = {0.01, 0.02, 0.03, 0.04, 0.05, 0.06, 0.08, 0.12, 0.16, 0.25, 0.33, 0.5, 0.66,
                                1, 1.5, 2, 3, 4, 5, 6, 7, 8, 12, 16, 24, 32, 48, 64};

Canvas::Canvas(QWidget *parent) : QWidget(parent) {
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setAttribute(Qt::WA_InputMethodEnabled);
    setAttribute(Qt::WA_KeyCompression, false);
    ants_.setInterval(100);
    connect(&ants_, &QTimer::timeout, this, [this] {
        if (!doc_ || doc_->s.sel.isEmpty()) return;
        antOffset_ = (antOffset_ + 1) % 8;
        // Contornos enormes não são animados, para não ocupar a CPU.
        if (doc_->s.sel.outline().elementCount() < 20000)
            update(toView(QRectF(doc_->s.sel.bounds)).toAlignedRect().adjusted(-3, -3, 3, 3));
    });
    ants_.start();
    connect(App::get(), &App::viewChanged, this, [this] { refreshAll(); });
    connect(App::get(), &App::themeChanged, this, [this] { refreshAll(); });
}

void Canvas::setDocument(Document *d) {
    if (doc_) {
        doc_->viewZoom = fit_ ? 0 : zoom_;
        doc_->viewPos = pos_;
        doc_->disconnect(this);
    }
    doc_ = d;
    if (!d) { refreshAll(); emit viewChanged(); return; }
    connect(d, &Document::pixelsChanged, this, [this](const QRect &r) {
        const QRect v = toView(QRectF(r)).toAlignedRect().adjusted(-2, -2, 2, 2) & rect();
        cacheDirty_ |= v;
        update(v);
    });
    connect(d, &Document::sizeChanged, this, [this] {
        if (fit_) fitWindow(); else setPos(pos_);
        refreshAll();
        emit viewChanged();
    });
    connect(d, &Document::selectionChanged, this, [this] { update(); });
    if (d->viewZoom > 0) { fit_ = false; zoom_ = d->viewZoom; pos_ = d->viewPos; }
    else fitWindow();
    refreshAll();
    updateCursor();
    emit viewChanged();
}

void Canvas::setTool(Tool *t) { tool_ = t; updateCursor(); update(); }

QRectF Canvas::scrollRange() const {
    if (!doc_) return {};
    // Permite rolar além das bordas, deixando sempre um pedaço da imagem visível.
    const double vw = width() / zoom_, vh = height() / zoom_;
    const double mx = vw * 0.9, my = vh * 0.9;
    return QRectF(QPointF(-mx, -my), QPointF(doc_->s.size.width() - vw + mx, doc_->s.size.height() - vh + my));
}

void Canvas::setPos(QPointF p) {
    const QRectF r = scrollRange();
    auto lim = [](double v, double a, double b) { return a > b ? (a + b) / 2 : qBound(a, v, b); };
    p = QPointF(lim(p.x(), r.left(), r.right()), lim(p.y(), r.top(), r.bottom()));
    // Alinha a pixels da tela para não borrar.
    p = QPointF(std::round(p.x() * zoom_) / zoom_, std::round(p.y() * zoom_) / zoom_);
    if (p != pos_) fit_ = false;
    pos_ = p;
    refreshAll();
    emit viewChanged();
}

void Canvas::setZoom(double z, QPointF a) {
    z = qBound(0.01, z, 64.0);
    const QPointF d = toDoc(a);
    zoom_ = z;
    fit_ = false;
    pos_ = QPointF(1e18, 0); // força a atualização
    setPos(d - a / z);
    updateCursor();
}
void Canvas::zoomIn(QPointF a) {
    for (double z : kZooms) if (z > zoom_ * 1.001) { setZoom(z, a); return; }
}
void Canvas::zoomOut(QPointF a) {
    for (int i = int(std::size(kZooms)) - 1; i >= 0; --i)
        if (kZooms[i] < zoom_ * 0.999) { setZoom(kZooms[i], a); return; }
}
void Canvas::fitWindow(bool enlarge) {
    if (!doc_) return;
    const double m = 20;
    const double z = qMin(qMax(1.0, width() - m) / doc_->s.size.width(), qMax(1.0, height() - m) / doc_->s.size.height());
    zoom_ = qBound(0.01, enlarge ? z : qMin(1.0, z), 64.0);
    const QSizeF sz(width() / zoom_, height() / zoom_);
    pos_ = QPointF(std::round((doc_->s.size.width() - sz.width()) / 2 * zoom_) / zoom_,
                   std::round((doc_->s.size.height() - sz.height()) / 2 * zoom_) / zoom_);
    fit_ = true;
    refreshAll();
    updateCursor();
    emit viewChanged();
}
void Canvas::zoomToRect(const QRectF &r) {
    if (r.isEmpty()) return;
    zoom_ = qBound(0.01, qMin(width() / r.width(), height() / r.height()) * 0.95, 64.0);
    fit_ = false;
    pos_ = QPointF(1e18, 0);
    setPos(r.center() - QPointF(width(), height()) / (2 * zoom_));
    updateCursor();
}

void Canvas::resizeEvent(QResizeEvent *) {
    if (fit_) fitWindow(); else setPos(pos_);
    refreshAll();
}

void Canvas::updateCursor() {
    if (!doc_) { setCursor(Qt::ArrowCursor); return; }
    if (panning_) setCursor(Qt::ClosedHandCursor);
    else if (space_) setCursor(Qt::OpenHandCursor);
    else if (tool_) setCursor(tool_->cursor());
}

// ---------------------------------------------------------------- pintura
void Canvas::renderCache(const QRect &r) {
    QPainter p(&cache_);
    p.setClipRect(r);
    const bool dark = App::get()->dark;
    p.fillRect(r, dark ? QColor(30, 30, 30) : QColor(200, 204, 209));
    if (!doc_) return;
    const QRectF page = toView(QRectF(doc_->rect()));
    for (int i = 1; i <= 4; ++i) { // sombra
        p.setPen(QColor(0, 0, 0, 50 - i * 10));
        p.drawRect(page.adjusted(-i, -i, i - 1, i - 1));
    }
    if (checker_.isNull()) {
        checker_ = QPixmap(16, 16);
        checker_.fill(Qt::white);
        QPainter c(&checker_);
        c.fillRect(0, 0, 8, 8, QColor(204, 204, 204));
        c.fillRect(8, 8, 8, 8, QColor(204, 204, 204));
    }
    p.save();
    p.setClipRect(QRectF(r) & page);
    p.drawTiledPixmap(page.toAlignedRect(), checker_);

    int level = 0;
    while (zoom_ * (1 << (level + 1)) <= 1.0001 && level < 8 && (doc_->s.size.width() >> (level + 1)) > 1 &&
           (doc_->s.size.height() >> (level + 1)) > 1) ++level;
    const QImage &img = doc_->mip(level);
    const double f = 1 << level;
    p.setRenderHint(QPainter::SmoothPixmapTransform, zoom_ < 1);
    p.translate(-pos_ * zoom_);
    p.scale(zoom_ * f, zoom_ * f);
    QRectF vis(toDoc(r.topLeft()) / f, QSizeF(r.size()) / (zoom_ * f));
    const QRect src = vis.toAlignedRect().adjusted(-2, -2, 2, 2) & img.rect();
    if (!src.isEmpty()) p.drawImage(src.topLeft(), img, src);
    p.restore();

    if (App::get()->pixelGrid && zoom_ >= 2) {
        p.setClipRect(QRectF(r) & page);
        QPen g(QColor(0, 0, 0, 110));
        g.setDashPattern({1, 1});
        for (int k = 0; k < 2; ++k) {
            if (k) { g.setColor(QColor(255, 255, 255, 110)); g.setDashOffset(1); }
            p.setPen(g);
            const int x0 = int(std::floor(toDoc(r.topLeft()).x())), x1 = int(std::ceil(toDoc(r.bottomRight()).x()));
            const int y0 = int(std::floor(toDoc(r.topLeft()).y())), y1 = int(std::ceil(toDoc(r.bottomRight()).y()));
            for (int x = qMax(1, x0); x <= qMin(doc_->s.size.width() - 1, x1); ++x) {
                const int v = int(toView(QPointF(x, 0)).x());
                p.drawLine(v, int(page.top()), v, int(page.bottom()));
            }
            for (int y = qMax(1, y0); y <= qMin(doc_->s.size.height() - 1, y1); ++y) {
                const int v = int(toView(QPointF(0, y)).y());
                p.drawLine(int(page.left()), v, int(page.right()), v);
            }
        }
    }
}

void Canvas::drawAnts(QPainter &p) {
    const Selection &s = doc_->s.sel;
    if (s.isEmpty()) return;
    const QTransform t = QTransform::fromTranslate(-pos_.x(), -pos_.y()) * QTransform::fromScale(zoom_, zoom_);
    const QPainterPath path = t.map(s.outline());
    p.setBrush(Qt::NoBrush);
    p.setRenderHint(QPainter::Antialiasing, !s.vec.isEmpty());
    const bool huge = path.elementCount() > 20000;
    p.setPen(QPen(huge ? QColor(90, 90, 90) : QColor(Qt::white), 1));
    p.drawPath(path);
    if (!huge) {
        QPen d(Qt::black, 1);
        d.setDashPattern({4, 4});
        d.setDashOffset(-antOffset_);
        p.setPen(d);
        p.drawPath(path);
    }
    p.setRenderHint(QPainter::Antialiasing, false);
}

void Canvas::paintEvent(QPaintEvent *e) {
    const double dpr = devicePixelRatioF();
    const QSize need = (QSizeF(size()) * dpr).toSize();
    if (cache_.size() != need) {
        cache_ = QImage(need, QImage::Format_RGB32);
        cache_.setDevicePixelRatio(dpr);
        cacheDirty_ = rect();
    }
    if (!cacheDirty_.isEmpty()) renderCache(cacheDirty_ & rect());
    cacheDirty_ = QRect();
    QPainter p(this);
    const QRect r = e->rect();
    p.drawImage(QRectF(r), cache_, QRectF(QPointF(r.topLeft()) * dpr, QSizeF(r.size()) * dpr));
    if (!doc_) return;
    if (!tool_ || tool_->showSelection()) drawAnts(p);
    if (tool_) tool_->paintOverlay(p);
}

// ---------------------------------------------------------------- eventos
static MouseEv makeEv(Canvas *c, QMouseEvent *e, double pressure) {
    MouseEv m;
    m.view = e->position();
    m.pos = c->toDoc(m.view);
    m.px = QPoint(int(std::floor(m.pos.x())), int(std::floor(m.pos.y())));
    m.button = e->button();
    m.buttons = e->buttons();
    m.mods = e->modifiers();
    m.pressure = pressure;
    return m;
}

void Canvas::mousePressEvent(QMouseEvent *e) {
    setFocus();
    if (!doc_) return;
    lastView_ = e->position();
    if (e->button() == Qt::MiddleButton || (space_ && e->button() == Qt::LeftButton)) {
        if (toolDown_) return;
        panning_ = true;
        panStart_ = e->position();
        updateCursor();
        return;
    }
    if (toolDown_ || panning_ || !tool_) return;
    if (e->button() != Qt::LeftButton && e->button() != Qt::RightButton) return;
    toolDown_ = true;
    toolButton_ = e->button();
    tool_->press(makeEv(this, e, pressure_));
    updateCursor();
}

void Canvas::mouseMoveEvent(QMouseEvent *e) {
    if (!doc_) return;
    lastView_ = e->position();
    inside_ = rect().contains(e->position().toPoint());
    emit mouseMoved(toDoc(e->position()), inside_);
    if (panning_) {
        panBy(e->position() - panStart_);
        panStart_ = e->position();
        return;
    }
    if (!tool_) return;
    MouseEv m = makeEv(this, e, pressure_);
    if (toolDown_) { m.button = toolButton_; tool_->move(m); }
    else tool_->hover(m);
    updateCursor();
}

void Canvas::mouseReleaseEvent(QMouseEvent *e) {
    if (panning_ && !(e->buttons() & (Qt::LeftButton | Qt::MiddleButton))) {
        panning_ = false;
        updateCursor();
        return;
    }
    if (!doc_ || !tool_ || !toolDown_ || e->button() != toolButton_) return;
    toolDown_ = false;
    tool_->release(makeEv(this, e, pressure_));
    updateCursor();
}
void Canvas::mouseDoubleClickEvent(QMouseEvent *e) { mousePressEvent(e); }

void Canvas::tabletEvent(QTabletEvent *e) {
    pressure_ = e->type() == QEvent::TabletRelease ? 1.0 : qMax(0.02, e->pressure());
    e->ignore(); // o Qt gera o evento de mouse correspondente
}

void Canvas::wheelEvent(QWheelEvent *e) {
    if (!doc_) return;
    const QPoint a = e->angleDelta();
    if (e->modifiers() & Qt::ControlModifier) {
        if (a.y() > 0) zoomIn(e->position()); else if (a.y() < 0) zoomOut(e->position());
        return;
    }
    QPointF d = e->hasPixelDelta() ? QPointF(e->pixelDelta()) : QPointF(a) * 0.6;
    if (e->modifiers() & Qt::ShiftModifier && d.x() == 0) d = QPointF(d.y(), 0);
    panBy(d);
}

void Canvas::keyPressEvent(QKeyEvent *e) {
    if (doc_ && tool_ && tool_->key(e)) { e->accept(); return; }
    if (e->key() == Qt::Key_Space && doc_) {
        if (!e->isAutoRepeat() && !toolDown_) { space_ = true; updateCursor(); }
        e->accept();
        return;
    }
    e->ignore(); // segue para a janela principal
}
void Canvas::keyReleaseEvent(QKeyEvent *e) {
    if (e->key() == Qt::Key_Space && !e->isAutoRepeat()) { space_ = false; updateCursor(); return; }
    e->ignore();
}
void Canvas::focusOutEvent(QFocusEvent *) { space_ = false; updateCursor(); update(); }
void Canvas::enterEvent(QEnterEvent *) { inside_ = true; }
void Canvas::leaveEvent(QEvent *) {
    inside_ = false;
    emit mouseMoved({}, false);
    update();
}

bool Canvas::event(QEvent *e) {
    // Enquanto o texto é editado, as teclas vão para ele e não para os atalhos.
    if (e->type() == QEvent::ShortcutOverride && tool_ && tool_->wantsKey(static_cast<QKeyEvent *>(e))) {
        e->accept();
        return true;
    }
    if (e->type() == QEvent::KeyPress) { // Tab não deve tirar o foco
        auto *k = static_cast<QKeyEvent *>(e);
        if (k->key() == Qt::Key_Tab || k->key() == Qt::Key_Backtab) { keyPressEvent(k); return k->isAccepted(); }
    }
    return QWidget::event(e);
}
void Canvas::inputMethodEvent(QInputMethodEvent *e) {
    if (tool_) tool_->inputMethod(e);
    e->accept();
}
QVariant Canvas::inputMethodQuery(Qt::InputMethodQuery q) const {
    if (q == Qt::ImEnabled) return tool_ && tool_->wantsText();
    if (q == Qt::ImCursorRectangle && tool_) return tool_->caretRect();
    return QWidget::inputMethodQuery(q);
}

// ---------------------------------------------------------------- réguas
Ruler::Ruler(Canvas *c, Qt::Orientation o, QWidget *parent) : QWidget(parent), c_(c), o_(o) {
    if (o == Qt::Horizontal) setFixedHeight(18); else setFixedWidth(18);
    connect(c, &Canvas::viewChanged, this, qOverload<>(&QWidget::update));
    connect(App::get(), &App::viewChanged, this, qOverload<>(&QWidget::update));
}
void Ruler::setMark(double m) { if (m != mark_) { mark_ = m; update(); } }

void Ruler::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.fillRect(rect(), palette().base());
    if (!c_->doc()) return;
    const bool hz = o_ == Qt::Horizontal;
    const int u = App::get()->units;
    const double dpi = c_->doc()->s.dpi;
    const double perUnit = u == 0 ? 1 : u == 1 ? dpi : dpi / 2.54; // px por unidade
    const double scale = c_->zoom() * perUnit;
    double step = 1;
    static const double nice[] = {1, 2, 5};
    for (double m = u ? 0.01 : 1; m < 1e7; m *= 10) {
        bool ok = false;
        for (double n : nice) if (n * m * scale >= 60) { step = n * m; ok = true; break; }
        if (ok) break;
    }
    const double origin = hz ? c_->pos().x() : c_->pos().y();
    const int len = hz ? width() : height();
    QFont f = font();
    f.setPixelSize(9);
    p.setFont(f);
    const int sub = (u == 0 && step < 5) ? qMax(1, int(step)) : 10;
    const QColor txt = palette().color(QPalette::WindowText);
    const qint64 k0 = qint64(std::floor(origin / perUnit / step)) - 1;
    const int end = hz ? c_->doc()->s.size.width() : c_->doc()->s.size.height();
    const double a = -origin * c_->zoom(), b = (end - origin) * c_->zoom();
    p.fillRect(hz ? QRectF(a, 0, b - a, height()) : QRectF(0, a, width(), b - a), palette().color(QPalette::Midlight));
    for (qint64 k = k0;; ++k) {
        const double v = (double(k) * step * perUnit - origin) * c_->zoom();
        if (v > len) break;
        for (int s = 0; s < sub; ++s) {
            const double x = std::round(v + step * scale * s / sub);
            const int h = s == 0 ? 18 : (sub == 10 && s == 5) ? 8 : 4;
            p.setPen(QColor(txt.red(), txt.green(), txt.blue(), s ? 110 : 150));
            if (hz) p.drawLine(QPointF(x, 18 - h), QPointF(x, 18)); else p.drawLine(QPointF(18 - h, x), QPointF(18, x));
        }
        p.setPen(txt);
        const QString t = QString::number(double(k) * step);
        if (hz) p.drawText(QPointF(v + 3, 9), t);
        else { p.save(); p.translate(9, v + 3); p.rotate(90); p.drawText(QPointF(0, 0), t); p.restore(); }
    }
    if (mark_ > -1e8) {
        const double x = std::floor((mark_ - origin) * c_->zoom());
        const double w = qMax(1.0, c_->zoom());
        QColor acc = palette().color(QPalette::Highlight);
        acc.setAlpha(150);
        p.fillRect(hz ? QRectF(x, 0, w, 18) : QRectF(0, x, 18, w), acc);
    }
    p.setPen(palette().color(QPalette::Mid));
    if (hz) p.drawLine(0, 17, width(), 17); else p.drawLine(17, 0, 17, height());
}

CanvasView::CanvasView(QWidget *parent) : QWidget(parent) {
    canvas = new Canvas(this);
    h_ = new QScrollBar(Qt::Horizontal, this);
    v_ = new QScrollBar(Qt::Vertical, this);
    rh_ = new Ruler(canvas, Qt::Horizontal, this);
    rv_ = new Ruler(canvas, Qt::Vertical, this);
    corner_ = new QWidget(this);
    corner_->setFixedSize(18, 18);
    auto *g = new QGridLayout(this);
    g->setContentsMargins(0, 0, 0, 0);
    g->setSpacing(0);
    g->addWidget(corner_, 0, 0);
    g->addWidget(rh_, 0, 1);
    g->addWidget(rv_, 1, 0);
    g->addWidget(canvas, 1, 1);
    g->addWidget(v_, 1, 2);
    g->addWidget(h_, 2, 1);
    g->setRowStretch(1, 1);
    g->setColumnStretch(1, 1);
    auto rul = [this] { for (QWidget *w : {static_cast<QWidget *>(rh_), static_cast<QWidget *>(rv_), corner_}) w->setVisible(App::get()->rulers); };
    rul();
    connect(App::get(), &App::viewChanged, this, rul);
    connect(canvas, &Canvas::viewChanged, this, &CanvasView::syncBars);
    connect(canvas, &Canvas::mouseMoved, this, [this](const QPointF &d, bool in) {
        rh_->setMark(in ? std::floor(d.x()) : -1e9);
        rv_->setMark(in ? std::floor(d.y()) : -1e9);
    });
    auto moved = [this] {
        if (!syncing_) canvas->setPos(QPointF(h_->value() / canvas->zoom(), v_->value() / canvas->zoom()));
    };
    connect(h_, &QScrollBar::valueChanged, this, moved);
    connect(v_, &QScrollBar::valueChanged, this, moved);
}

void CanvasView::syncBars() {
    syncing_ = true;
    const QRectF r = canvas->scrollRange();
    const double z = canvas->zoom();
    auto set = [&](QScrollBar *b, double lo, double hi, double v, int page) {
        b->setRange(int(lo * z), qMax(int(lo * z), int(hi * z)));
        b->setPageStep(page);
        b->setSingleStep(30);
        b->setValue(int(v * z));
        b->setEnabled(canvas->doc());
    };
    set(h_, r.left(), r.right(), canvas->pos().x(), canvas->width());
    set(v_, r.top(), r.bottom(), canvas->pos().y(), canvas->height());
    syncing_ = false;
}
