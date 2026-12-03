#include "panels.h"
#include "icons.h"
#include "modal.h"

void drawChecker(QPainter &p, const QRectF &r, int cell) {
    QPixmap t(cell * 2, cell * 2);
    t.fill(Qt::white);
    QPainter q(&t);
    q.fillRect(0, 0, cell, cell, QColor(200, 200, 200));
    q.fillRect(cell, cell, cell, cell, QColor(200, 200, 200));
    q.end();
    p.drawTiledPixmap(r, t);
}

QImage thumbnail(const QImage &img, QSize box) {
    const QSize s = img.size().scaled(box, Qt::KeepAspectRatio).expandedTo(QSize(1, 1));
    // Reduz em duas etapas para ser rápido em imagens grandes.
    QImage t = img;
    if (t.width() > s.width() * 4) t = t.scaled(s * 3, Qt::IgnoreAspectRatio, Qt::FastTransformation);
    t = t.scaled(s, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    QImage out(s, QImage::Format_RGB32);
    QPainter p(&out);
    drawChecker(p, out.rect());
    p.drawImage(0, 0, t);
    return out;
}

static QToolButton *toolBtn(const QString &ic, const QString &tip, QWidget *parent, int size = 16) {
    auto *b = new QToolButton(parent);
    b->setIcon(icon(ic));
    b->setIconSize({size, size});
    b->setToolTip(tip);
    b->setFocusPolicy(Qt::NoFocus);
    b->setAutoRaise(true);
    return b;
}

// ================================================================ moldura
static constexpr int kTitle = 24;

FloatWindow::FloatWindow(const QString &key, const QString &title, QWidget *content, QWidget *parent, bool resizable)
    : QWidget(parent), key_(key), title_(title), content_(content), resizable_(resizable) {
    setAutoFillBackground(false);
    setAttribute(Qt::WA_NoMousePropagation);
    setCursor(Qt::ArrowCursor);
    auto *l = new QVBoxLayout(this);
    l->setContentsMargins(5, kTitle, 5, resizable ? 9 : 5);
    l->addWidget(content);
    close_ = toolBtn("close", "Close", this, 12);
    close_->setFixedSize(20, 20);
    connect(close_, &QToolButton::clicked, this, &QWidget::hide);
    parent->installEventFilter(this);
    connect(App::get(), &App::viewChanged, this, [this] { updateOpacity(underMouse()); });
}
void FloatWindow::setHome(Corner c, QSize s) { home_ = corner_ = c; homeSize_ = s; }
void FloatWindow::fitContent() {
    layout()->activate();
    resize(homeSize_.isValid() && resizable_ ? size() : sizeHint());
    place();
}
void FloatWindow::resetPlace() {
    corner_ = home_;
    offset_ = QPoint(8, 8);
    resize(homeSize_.isValid() ? homeSize_ : sizeHint());
    place();
    show();
    raise();
}
void FloatWindow::place() {
    const QSize p = parentWidget()->size();
    QPoint q = offset_;
    if (corner_ & 1) q.setX(p.width() - width() - offset_.x());
    if (corner_ & 2) q.setY(p.height() - height() - offset_.y());
    q.setX(qBound(0, q.x(), qMax(0, p.width() - width())));
    q.setY(qBound(0, q.y(), qMax(0, p.height() - kTitle)));
    QWidget::move(q);
}
void FloatWindow::anchor() {
    const QSize p = parentWidget()->size();
    const int rx = p.width() - x() - width(), by = p.height() - y() - height();
    corner_ = Corner((rx < x() ? 1 : 0) | (by < y() ? 2 : 0));
    offset_ = QPoint(qMax(0, corner_ & 1 ? rx : x()), qMax(0, corner_ & 2 ? by : y()));
}
void FloatWindow::savePlace() {
    QSettings s;
    s.beginGroup("windows/" + key_);
    s.setValue("corner", int(corner_));
    s.setValue("offset", offset_);
    s.setValue("size", size());
    s.setValue("visible", !isHidden());
}
void FloatWindow::restorePlace() {
    QSettings s;
    s.beginGroup("windows/" + key_);
    resize(homeSize_.isValid() ? homeSize_ : sizeHint());
    if (s.contains("corner")) {
        corner_ = Corner(s.value("corner").toInt() & 3);
        offset_ = s.value("offset").toPoint();
        if (resizable_) resize(s.value("size").toSize().expandedTo(QSize(120, 120)));
    }
    place();
    setVisible(s.value("visible", true).toBool());
}
void FloatWindow::updateOpacity(bool hov) {
    // Só a moldura fica translúcida; listas e controles continuam opacos e legíveis.
    const bool tr = App::get()->translucent && !hov && !mode_;
    if (tr != translucent_) { translucent_ = tr; update(); }
}
void FloatWindow::enterEvent(QEnterEvent *) { updateOpacity(true); }
void FloatWindow::leaveEvent(QEvent *) { updateOpacity(false); }
void FloatWindow::showEvent(QShowEvent *) { updateOpacity(underMouse()); emit visibilityChanged(true); }
void FloatWindow::hideEvent(QHideEvent *) { if (isHidden()) emit visibilityChanged(false); }

bool FloatWindow::eventFilter(QObject *o, QEvent *e) {
    if (o == parentWidget() && e->type() == QEvent::Resize) place();
    return false;
}
void FloatWindow::paintEvent(QPaintEvent *) {
    close_->move(width() - 23, 2);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool dark = App::get()->dark;
    p.setPen(dark ? QColor(90, 90, 90) : QColor(170, 176, 184));
    QColor bg = palette().color(QPalette::Window);
    if (translucent_) bg.setAlpha(205);
    p.setBrush(bg);
    p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), 5, 5);
    QFont f = font();
    f.setPixelSize(12);
    p.setFont(f);
    p.setPen(palette().color(QPalette::WindowText));
    p.drawText(QRect(8, 1, width() - 34, kTitle - 2), Qt::AlignVCenter | Qt::AlignLeft, title_);
    if (resizable_) {
        p.setPen(QColor(140, 140, 140));
        for (int i = 3; i <= 9; i += 3) p.drawLine(width() - 3 - i, height() - 4, width() - 4, height() - 3 - i);
    }
}
void FloatWindow::mousePressEvent(QMouseEvent *e) {
    raise();
    if (e->button() != Qt::LeftButton) return;
    dragStart_ = e->globalPosition().toPoint();
    dragPos_ = pos();
    dragSize_ = size();
    const QPoint q = e->position().toPoint();
    mode_ = resizable_ && q.x() > width() - 14 && q.y() > height() - 14 ? 2 : 1;
}
void FloatWindow::mouseMoveEvent(QMouseEvent *e) {
    if (!mode_) return;
    const QPoint d = e->globalPosition().toPoint() - dragStart_;
    const QSize ps = parentWidget()->size();
    if (mode_ == 2) {
        resize((dragSize_ + QSize(d.x(), d.y())).expandedTo(minimumSizeHint().expandedTo(QSize(130, 130)))
                   .boundedTo(QSize(ps.width() - x(), ps.height() - y())));
        return;
    }
    QPoint q = dragPos_ + d;
    // Gruda nas bordas da área e nas outras janelas.
    QVector<int> xs{8, ps.width() - width() - 8}, ys{8, ps.height() - height() - 8};
    for (QObject *o : parentWidget()->children()) {
        auto *w = qobject_cast<FloatWindow *>(o);
        if (!w || w == this || !w->isVisible()) continue;
        xs << w->x() << w->x() + w->width() + 6 << w->x() - width() - 6 << w->x() + w->width() - width();
        ys << w->y() << w->y() + w->height() + 6 << w->y() - height() - 6 << w->y() + w->height() - height();
    }
    for (int v : xs) if (std::abs(q.x() - v) < 9) { q.setX(v); break; }
    for (int v : ys) if (std::abs(q.y() - v) < 9) { q.setY(v); break; }
    q.setX(qBound(0, q.x(), qMax(0, ps.width() - width())));
    q.setY(qBound(0, q.y(), qMax(0, ps.height() - kTitle)));
    QWidget::move(q);
}
void FloatWindow::mouseReleaseEvent(QMouseEvent *) { mode_ = 0; anchor(); updateOpacity(underMouse()); }

// ================================================================ Tools
ToolsPanel::ToolsPanel(QWidget *parent) : QWidget(parent) {
    auto *g = new QGridLayout(this);
    g->setContentsMargins(0, 0, 0, 0);
    g->setSpacing(1);
    auto *grp = new QButtonGroup(this);
    for (int i = 0; i < toolInfos().size(); ++i) {
        const ToolInfo &t = toolInfos()[i];
        auto *b = toolBtn(t.icon, QString("%1 (%2)").arg(t.name, QString(QChar(t.key))), this, 20);
        b->setCheckable(true);
        b->setFixedSize(30, 28);
        grp->addButton(b);
        g->addWidget(b, i / 2, i % 2);
        buttons_ << b;
        connect(b, &QToolButton::clicked, this, [this, t] { emit chosen(t.id); });
    }
}
void ToolsPanel::setCurrent(ToolId id) { buttons_[int(id)]->setChecked(true); }

// ================================================================ History
HistoryPanel::HistoryPanel(QWidget *parent) : QWidget(parent) {
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(2);
    list_ = new QListWidget(this);
    list_->setFocusPolicy(Qt::NoFocus);
    list_->setIconSize({16, 16});
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_->setUniformItemSizes(true);
    v->addWidget(list_);
    auto *h = new QHBoxLayout;
    h->setSpacing(1);
    rew_ = toolBtn("rewind", "Rewind", this);
    undo_ = toolBtn("undo", "Undo (Ctrl+Z)", this);
    redo_ = toolBtn("redo", "Redo (Ctrl+Y)", this);
    ff_ = toolBtn("forward", "Fast Forward", this);
    for (auto *b : {rew_, undo_, redo_, ff_}) h->addWidget(b);
    h->addStretch();
    v->addLayout(h);
    connect(rew_, &QToolButton::clicked, this, [this] { emit jump(0); });
    connect(undo_, &QToolButton::clicked, this, &HistoryPanel::undo);
    connect(redo_, &QToolButton::clicked, this, &HistoryPanel::redo);
    connect(ff_, &QToolButton::clicked, this, [this] { emit jump(INT_MAX); });
    connect(list_, &QListWidget::itemClicked, this, [this](QListWidgetItem *it) { if (!busy_) emit jump(list_->row(it)); });
    connect(App::get(), &App::themeChanged, this, &HistoryPanel::refresh);
}
void HistoryPanel::setDocument(Document *d) {
    if (doc_) doc_->disconnect(this);
    doc_ = d;
    if (d) connect(d, &Document::historyChanged, this, &HistoryPanel::refresh);
    refresh();
}
void HistoryPanel::setTool(Tool *t) {
    if (tool_) tool_->disconnect(this);
    tool_ = t;
    if (t) connect(t, &Tool::pendingChanged, this, &HistoryPanel::refresh);
    refresh();
}
void HistoryPanel::refresh() {
    busy_ = true;
    list_->clear();
    const bool pend = tool_ && tool_->pending();
    if (doc_) {
        auto add = [&](const QString &name, const QString &ic, bool undone) {
            auto *it = new QListWidgetItem(icon(ic), name, list_);
            if (undone) {
                QFont f = it->font();
                f.setItalic(true);
                it->setFont(f);
                it->setForeground(QColor(140, 140, 140));
            }
        };
        add(doc_->baseName, doc_->baseIcon, false);
        int i = 0;
        for (const auto &h : doc_->history()) {
            if (pend && i == doc_->historyPos()) break;
            add(h.name, h.icon, i >= doc_->historyPos());
            ++i;
        }
        if (pend) add(tool_->info().name + " (editing)", tool_->info().icon, false);
        const int row = doc_->historyPos() + (pend ? 1 : 0);
        list_->setCurrentRow(row);
        if (list_->item(row)) list_->scrollToItem(list_->item(row));
    }
    const bool u = doc_ && (doc_->canUndo() || pend);
    const bool r = doc_ && (pend ? tool_->canRedoStep() : doc_->canRedo());
    rew_->setEnabled(u);
    undo_->setEnabled(u);
    redo_->setEnabled(r);
    ff_->setEnabled(doc_ && !pend && doc_->canRedo());
    busy_ = false;
}

// ================================================================ Layers
class LayerList : public QWidget {
public:
    static constexpr int H = 44;
    explicit LayerList(LayersPanel *p) : QWidget(p), panel(p) { setMouseTracking(true); }
    LayersPanel *panel;
    QPointer<Document> doc;
    QHash<int, QPair<qint64, QPixmap>> thumbs;
    int dragFrom = -1, dropAt = -1;
    QPoint pressPos;

    int rowToIndex(int row) const { return int(doc->s.layers.size()) - 1 - row; }
    QRect rowRect(int row) const { return QRect(0, row * H, width(), H); }
    QRect checkRect(int row) const { return QRect(width() - 24, row * H + (H - 16) / 2, 16, 16); }
    QSize sizeHint() const override { return {150, doc ? int(doc->s.layers.size()) * H : H}; }

    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(), palette().base());
        if (!doc) return;
        for (int row = 0; row < doc->s.layers.size(); ++row) {
            const int i = rowToIndex(row);
            const Layer &l = doc->s.layers[i];
            const QRect r = rowRect(row);
            const bool act = i == doc->s.active;
            if (act) {
                QColor hc = palette().color(QPalette::Highlight);
                hc.setAlpha(60);
                p.fillRect(r, hc);
                p.setPen(palette().color(QPalette::Highlight));
                p.drawRect(r.adjusted(0, 0, -1, -1));
            }
            auto &th = thumbs[l.id];
            if (th.second.isNull()) th = {l.img.cacheKey(), QPixmap::fromImage(thumbnail(l.img, {46, 36}))};
            const QRect box(r.x() + 4, r.y() + 4, 46, 36);
            QRect tr(QPoint(), th.second.size());
            tr.moveCenter(box.center());
            p.setOpacity(l.visible ? 1 : .45);
            p.drawPixmap(tr, th.second);
            p.setPen(QColor(120, 120, 120));
            p.drawRect(tr.adjusted(-1, -1, 0, 0));
            p.setPen(palette().color(QPalette::Text));
            QFont f = font();
            f.setPixelSize(12);
            f.setItalic(!l.visible);
            p.setFont(f);
            const QRect txt(58, r.y(), width() - 58 - 28, H);
            p.drawText(txt, Qt::AlignVCenter | Qt::AlignLeft, p.fontMetrics().elidedText(l.name, Qt::ElideRight, txt.width()));
            p.setOpacity(1);
            QStyleOptionButton o;
            o.rect = checkRect(row);
            o.state = QStyle::State_Enabled | (l.visible ? QStyle::State_On : QStyle::State_Off);
            style()->drawPrimitive(QStyle::PE_IndicatorCheckBox, &o, &p, this);
        }
        if (dropAt >= 0) p.fillRect(0, dropAt * H - 1, width(), 3, palette().highlight());
    }
    void mousePressEvent(QMouseEvent *e) override {
        dragFrom = -1;
        if (!doc || e->button() != Qt::LeftButton) return;
        const int row = int(e->position().y()) / H;
        if (row < 0 || row >= doc->s.layers.size()) return;
        if (checkRect(row).adjusted(-5, -6, 5, 6).contains(e->position().toPoint())) { emit panel->toggleVisible(rowToIndex(row)); return; }
        emit panel->activate(rowToIndex(row));
        dragFrom = row;
        pressPos = e->position().toPoint();
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (dragFrom < 0 || !(e->buttons() & Qt::LeftButton)) return;
        if (dropAt < 0 && (e->position().toPoint() - pressPos).manhattanLength() < 8) return;
        dropAt = qBound(0, qRound(e->position().y() / H), int(doc->s.layers.size()));
        update();
    }
    void mouseReleaseEvent(QMouseEvent *) override {
        if (doc && dropAt >= 0 && dragFrom >= 0) {
            const int to = dropAt > dragFrom ? dropAt - 1 : dropAt;
            if (to != dragFrom) emit panel->moveLayer(rowToIndex(dragFrom), rowToIndex(to));
        }
        dragFrom = dropAt = -1;
        update();
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override {
        if (!doc || e->button() != Qt::LeftButton) return;
        const int row = int(e->position().y()) / H;
        if (row < 0 || row >= doc->s.layers.size()) return;
        if (checkRect(row).adjusted(-5, -6, 5, 6).contains(e->position().toPoint())) { emit panel->toggleVisible(rowToIndex(row)); return; }
        dragFrom = -1;
        emit panel->properties(rowToIndex(row));
    }
};

LayersPanel::LayersPanel(QWidget *parent) : QWidget(parent) {
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(2);
    auto *sc = new QScrollArea(this);
    sc->setWidgetResizable(true);
    sc->setFocusPolicy(Qt::NoFocus);
    sc->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_ = new LayerList(this);
    sc->setWidget(list_);
    v->addWidget(sc);
    auto *h = new QHBoxLayout;
    h->setSpacing(0);
    add = toolBtn("layer-add", "Add New Layer (Ctrl+Shift+N)", this);
    del = toolBtn("layer-del", "Delete Layer (Ctrl+Shift+Delete)", this);
    dup = toolBtn("layer-dup", "Duplicate Layer (Ctrl+Shift+D)", this);
    merge = toolBtn("layer-merge", "Merge Layer Down (Ctrl+M)", this);
    up = toolBtn("layer-up", "Move Layer Up", this);
    down = toolBtn("layer-down", "Move Layer Down", this);
    props = toolBtn("layer-props", "Layer Properties (F4)", this);
    for (auto *b : {add, del, dup, merge, up, down, props}) h->addWidget(b);
    h->addStretch();
    v->addLayout(h);
    thumbs_.setSingleShot(true);
    thumbs_.setInterval(250);
    connect(&thumbs_, &QTimer::timeout, this, [this] {
        if (!doc_) return;
        for (const Layer &l : doc_->s.layers) {
            auto &t = list_->thumbs[l.id];
            if (t.first != l.img.cacheKey()) t.second = QPixmap();
        }
        list_->update();
    });
}
void LayersPanel::setDocument(Document *d) {
    if (doc_) doc_->disconnect(this);
    doc_ = d;
    list_->doc = d;
    list_->thumbs.clear();
    if (d) {
        connect(d, &Document::structureChanged, this, &LayersPanel::refresh);
        connect(d, &Document::pixelsChanged, this, [this] { if (!thumbs_.isActive()) thumbs_.start(); });
    }
    refresh();
}
void LayersPanel::refresh() {
    list_->updateGeometry();
    list_->setMinimumHeight(list_->sizeHint().height());
    list_->update();
    const int n = doc_ ? int(doc_->s.layers.size()) : 0, a = doc_ ? doc_->s.active : 0;
    add->setEnabled(doc_);
    dup->setEnabled(doc_);
    props->setEnabled(doc_);
    del->setEnabled(n > 1);
    merge->setEnabled(a > 0);
    up->setEnabled(a < n - 1);
    down->setEnabled(a > 0);
    if (doc_ && !thumbs_.isActive()) thumbs_.start();
}

// ================================================================ Colors
ColorWheel::ColorWheel(QWidget *parent) : QWidget(parent) { setFixedSize(sizeHint()); }
void ColorWheel::setHsv(double h, double s, double v) { h_ = h; s_ = s; v_ = v; update(); }
void ColorWheel::paintEvent(QPaintEvent *) {
    const double dpr = devicePixelRatioF(), R = (qMin(width(), height()) - 10) / 2.0;
    const QPointF c(width() / 2.0, height() / 2.0);
    if (wheel_.isNull()) {
        wheel_ = QImage((QSizeF(size()) * dpr).toSize(), QImage::Format_ARGB32_Premultiplied);
        wheel_.setDevicePixelRatio(dpr);
        wheel_.fill(Qt::transparent);
        for (int y = 0; y < wheel_.height(); ++y)
            for (int x = 0; x < wheel_.width(); ++x) {
                const double dx = x / dpr - c.x(), dy = y / dpr - c.y(), d = std::hypot(dx, dy);
                const double cov = qBound(0.0, (R - d) * dpr + .5, 1.0);
                if (cov <= 0) continue;
                double a = std::atan2(-dy, dx) / (2 * M_PI);
                if (a < 0) a += 1;
                QColor q = QColor::fromHsvF(float(qMin(a, 0.9999)), float(qMin(1.0, d / R)), 1);
                q.setAlphaF(float(cov));
                wheel_.setPixel(x, y, qPremultiply(q.rgba()));
            }
    }
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.drawImage(0, 0, wheel_);
    const QPointF m = c + QPointF(std::cos(h_ * 2 * M_PI), -std::sin(h_ * 2 * M_PI)) * (s_ * R);
    p.setBrush(QColor::fromHsvF(float(qMin(h_, 0.9999)), float(s_), 1));
    p.setPen(QPen(Qt::black, 1));
    p.drawEllipse(m, 5, 5);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(Qt::white, 1));
    p.drawEllipse(m, 4, 4);
}
void ColorWheel::pick(QPointF q, bool snap) {
    const double R = (qMin(width(), height()) - 10) / 2.0;
    const QPointF d = q - QPointF(width() / 2.0, height() / 2.0);
    double a = std::atan2(-d.y(), d.x()) / (2 * M_PI);
    if (a < 0) a += 1;
    double s = qMin(1.0, std::hypot(d.x(), d.y()) / R);
    if (snap) { a = std::round(a * 12) / 12; if (a >= 1) a = 0; s = std::round(s * 4) / 4; }
    h_ = a;
    s_ = s;
    update();
    emit changed(a, s);
}
void ColorWheel::mousePressEvent(QMouseEvent *e) { pick(e->position(), e->modifiers() & Qt::ControlModifier); }
void ColorWheel::mouseMoveEvent(QMouseEvent *e) { pick(e->position(), e->modifiers() & Qt::ControlModifier); }

ColorSlider::ColorSlider(int max, QWidget *parent) : QWidget(parent), max_(max) { setFixedSize(84, 19); }
void ColorSlider::setValue(int v) { if (v != value_) { value_ = v; update(); } }
void ColorSlider::setColors(const QVector<QColor> &s, bool ck) { stops_ = s; checker_ = ck; update(); }
void ColorSlider::paintEvent(QPaintEvent *) {
    QPainter p(this);
    const QRectF r(4, 1, width() - 9, height() - 9);
    if (checker_) drawChecker(p, r);
    QLinearGradient g(r.topLeft(), r.topRight());
    for (int i = 0; i < stops_.size(); ++i) g.setColorAt(double(i) / qMax(1, int(stops_.size()) - 1), stops_[i]);
    p.fillRect(r, g);
    p.setPen(QColor(120, 120, 120));
    p.drawRect(r);
    p.setRenderHint(QPainter::Antialiasing);
    const double x = r.left() + r.width() * value_ / max_;
    QPainterPath t(QPointF(x, height() - 10));
    t.lineTo(x - 4, height() - 2);
    t.lineTo(x + 4, height() - 2);
    t.closeSubpath();
    p.fillPath(t, palette().color(QPalette::WindowText));
}
void ColorSlider::pick(double x) {
    const int v = qBound(0, qRound((x - 4) / (width() - 9) * max_), max_);
    if (v == value_) return;
    value_ = v;
    update();
    emit changed(v);
}
void ColorSlider::mousePressEvent(QMouseEvent *e) { pick(e->position().x()); }
void ColorSlider::mouseMoveEvent(QMouseEvent *e) { pick(e->position().x()); }

// Amostras primária/secundária, com trocar e restaurar preto e branco
class Swatches : public QWidget {
public:
    explicit Swatches(QWidget *p) : QWidget(p) { setFixedSize(66, 58); setToolTip("Primary and secondary colors.\nX swaps them, C changes the active one, D resets to black and white."); }
    QRect prim() const { return {2, 2, 32, 32}; }
    QRect sec() const { return {18, 18, 32, 32}; }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        App *a = App::get();
        auto box = [&](QRect r, QRgb c, bool active) {
            drawChecker(p, r);
            p.fillRect(r, QColor::fromRgba(c));
            p.setPen(Qt::white);
            p.setBrush(Qt::NoBrush);
            p.drawRect(r.adjusted(1, 1, -2, -2));
            p.setPen(active ? palette().color(QPalette::Highlight) : QColor(90, 90, 90));
            p.drawRect(r.adjusted(0, 0, -1, -1));
            if (active) p.drawRect(r.adjusted(-1, -1, 0, 0));
        };
        box(sec(), a->secondary, !a->editPrimary);
        box(prim(), a->primary, a->editPrimary);
        p.drawPixmap(QRect(50, 2, 14, 14), iconPixmap("swap", 14, devicePixelRatioF()));
        p.drawPixmap(QRect(1, 40, 14, 14), iconPixmap("bw", 14, devicePixelRatioF()));
    }
    void mousePressEvent(QMouseEvent *e) override {
        const QPoint q = e->position().toPoint();
        if (prim().contains(q)) App::get()->setEditPrimary(true);
        else if (sec().contains(q)) App::get()->setEditPrimary(false);
        else if (q.x() > 46 && q.y() < 18) App::get()->swapColors();
        else if (q.x() < 17 && q.y() > 36) App::get()->resetColors();
    }
};

class PaletteGrid : public QWidget {
public:
    explicit PaletteGrid(QWidget *p) : QWidget(p) { setMouseTracking(true); setCols(32); }
    int cols = 32, hov = -1;
    bool adding = false;
    void setCols(int c) { cols = c; setFixedSize(cols * 11 + 1, (c == 32 ? 3 : 2) * 11 + 1); update(); }
    int count() const { return cols == 32 ? 96 : 32; }
    QRect cell(int i) const { return QRect((i % cols) * 11, (i / cols) * 11, 11, 11); }
    // No modo compacto aparecem só as 32 primeiras cores.
    int at(QPoint q) const {
        const int i = q.y() / 11 * cols + q.x() / 11;
        return q.x() >= 0 && q.y() >= 0 && q.x() < cols * 11 && i < count() ? i : -1;
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        for (int i = 0; i < count(); ++i) {
            const QRect r = cell(i);
            const QRgb c = App::get()->palette[i];
            if (qAlpha(c) < 255) drawChecker(p, r, 3);
            p.fillRect(r, QColor::fromRgba(c));
            p.setPen(QColor(0, 0, 0, 60));
            p.drawRect(r);
        }
        if (hov >= 0) { p.setPen(Qt::white); p.drawRect(cell(hov).adjusted(1, 1, -1, -1)); p.setPen(Qt::black); p.drawRect(cell(hov)); }
    }
    void mouseMoveEvent(QMouseEvent *e) override { hov = at(e->position().toPoint()); update(); }
    void leaveEvent(QEvent *) override { hov = -1; update(); }
    void mousePressEvent(QMouseEvent *e) override {
        const int i = at(e->position().toPoint());
        if (i < 0) return;
        App *a = App::get();
        if (adding) { a->palette[i] = a->activeColor(); adding = false; unsetCursor(); update(); return; }
        const bool right = e->button() == Qt::RightButton;
        a->setColor(right ? !a->editPrimary : a->editPrimary, a->palette[i]);
    }
};

ColorsPanel::ColorsPanel(QWidget *parent) : QWidget(parent) {
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(4);
    root->setSizeConstraint(QLayout::SetFixedSize);
    auto *top = new QHBoxLayout;
    auto *left = new QVBoxLayout;
    auto *hd = new QHBoxLayout;
    which_ = new QComboBox(this);
    which_->addItems({"Primary", "Secondary"});
    which_->setFocusPolicy(Qt::NoFocus);
    more_ = new QPushButton(this);
    more_->setFocusPolicy(Qt::NoFocus);
    more_->setFixedWidth(72);
    hd->addWidget(which_);
    hd->addWidget(more_);
    left->addLayout(hd);
    auto *mid = new QHBoxLayout;
    swatches_ = new Swatches(this);
    wheel_ = new ColorWheel(this);
    mid->addWidget(swatches_, 0, Qt::AlignTop);
    mid->addWidget(wheel_);
    left->addLayout(mid);
    left->addStretch();
    top->addLayout(left);

    right_ = new QWidget(this);
    auto *g = new QGridLayout(right_);
    g->setContentsMargins(6, 0, 0, 0);
    g->setHorizontalSpacing(4);
    g->setVerticalSpacing(1);
    static const struct { const char *n; int max; } rows[7] = {{"R:", 255}, {"G:", 255}, {"B:", 255}, {"H:", 360}, {"S:", 100}, {"V:", 100}, {"A:", 255}};
    auto head = [&](const QString &t, int r) { auto *l = new QLabel("<small>" + t + "</small>", right_); g->addWidget(l, r, 0, 1, 3); };
    head("RGB", 0);
    hex_ = new QLineEdit(right_);
    hex_->setMaxLength(9);
    hex_->setFixedSize(84, 22);
    hex_->setToolTip("Hexadecimal: RRGGBB or AARRGGBB");
    int r = 1;
    for (int i = 0; i < 7; ++i) {
        if (i == 3) { g->addWidget(new QLabel("Hex:", right_), r, 0); g->addWidget(hex_, r++, 1, 1, 2, Qt::AlignRight); head("HSV", r++); }
        if (i == 6) head("Opacity - Alpha", r++);
        sl_[i] = new ColorSlider(rows[i].max, right_);
        sp_[i] = new QSpinBox(right_);
        sp_[i]->setRange(0, rows[i].max);
        sp_[i]->setFixedSize(58, 22);
        sp_[i]->setKeyboardTracking(false);
        g->addWidget(new QLabel(rows[i].n, right_), r, 0);
        g->addWidget(sl_[i], r, 1);
        g->addWidget(sp_[i], r++, 2);
        auto set = [this, i](int v) {
            if (busy_) return;
            QColor c = QColor::fromRgba(App::get()->activeColor());
            if (i < 3) {
                int ch[3] = {c.red(), c.green(), c.blue()};
                ch[i] = v;
                apply(QColor(ch[0], ch[1], ch[2], c.alpha()));
            } else if (i < 6) {
                if (i == 3) h_ = v / 360.0; else if (i == 4) s_ = v / 100.0; else v_ = v / 100.0;
                QColor n = QColor::fromHsvF(float(h_ >= 1 ? 0 : h_), float(s_), float(v_)).toRgb();
                n.setAlpha(c.alpha());
                apply(n);
            } else { c.setAlpha(v); apply(c); }
        };
        connect(sl_[i], &ColorSlider::changed, this, set);
        connect(sp_[i], &QSpinBox::valueChanged, this, set);
    }
    top->addWidget(right_);
    root->addLayout(top);

    auto *pal = new QHBoxLayout;
    pal->setSpacing(2);
    pal->setContentsMargins(0, 0, 0, 0);
    auto *addC = toolBtn("plus", "Add color to palette: click here, then click the palette slot", this, 12);
    auto *menuB = toolBtn("palette", "Manage palettes", this);
    menuB->setPopupMode(QToolButton::InstantPopup);
    auto *m = new QMenu(menuB);
    menuB->setMenu(m);
    palette_ = new PaletteGrid(this);
    pal->addWidget(addC, 0, Qt::AlignTop);
    pal->addWidget(menuB, 0, Qt::AlignTop);
    pal->addStretch();
    root->addLayout(pal);
    root->addWidget(palette_);
    connect(addC, &QToolButton::clicked, this, [this] { palette_->adding = true; palette_->setCursor(Qt::PointingHandCursor); });

    auto dir = [] {
        const QString d = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/palettes";
        QDir().mkpath(d);
        return d;
    };
    // Mesmo formato de texto das paletas do paint.net: um AARRGGBB por linha.
    auto loadPal = [this](const QString &f) {
        QFile file(f);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return;
        QList<QRgb> p;
        for (QString l : QString::fromUtf8(file.readAll()).split('\n')) {
            l = l.section(';', 0, 0).trimmed();
            bool ok = false;
            uint v = l.toUInt(&ok, 16);
            if (!ok || (l.size() != 8 && l.size() != 6)) continue;
            if (l.size() == 6) v |= 0xFF000000;
            if (p.size() < 96) p << v;
        }
        while (p.size() < 96) p << 0xFFFFFFFF;
        App::get()->palette = p;
        palette_->update();
    };
    connect(m, &QMenu::aboutToShow, this, [=, this] {
        m->clear();
        for (const QFileInfo &f : QDir(dir()).entryInfoList({"*.txt"}, QDir::Files))
            m->addAction(icon("palette"), f.completeBaseName(), this, [=] { loadPal(f.filePath()); });
        if (!m->isEmpty()) m->addSeparator();
        m->addAction("Open Palette...", this, [=, this] {
            const QString f = askOpenFiles(window(), "Open Palette", dir(), "Palette (*.txt)", false).value(0);
            if (!f.isEmpty()) loadPal(f);
        });
        m->addAction("Save Palette As...", this, [=, this] {
            QString f = askSaveFile(window(), "Save Palette As", dir() + "/My Palette.txt", "Palette (*.txt)");
            if (f.isEmpty()) return;
            if (!f.endsWith(".txt")) f += ".txt";
            QString t = "; paint.debian palette\n";
            for (QRgb c : App::get()->palette) t += QString("%1\n").arg(c, 8, 16, QChar('0')).toUpper();
            QSaveFile out(f);
            if (!out.open(QIODevice::WriteOnly) || out.write(t.toUtf8()) < 0 || !out.commit())
                showMessage(window(), QMessageBox::Warning, "Save Palette", "The palette could not be saved:\n" + out.errorString());
        });
        m->addSeparator();
        m->addAction("Reset to Default Palette", this, [this] { App::get()->palette = App::defaultPalette(); palette_->update(); });
    });

    connect(which_, &QComboBox::activated, this, [](int i) { App::get()->setEditPrimary(i == 0); });
    connect(more_, &QPushButton::clicked, this, [this] { setExpanded(!expanded_); });
    connect(wheel_, &ColorWheel::changed, this, [this](double h, double s) {
        h_ = h;
        s_ = s;
        if (v_ <= 0) v_ = 1; // ao escolher na roda partindo do preto, mostra a cor
        QColor n = QColor::fromHsvF(float(qMin(h_, 0.9999)), float(s_), float(v_)).toRgb();
        n.setAlpha(qAlpha(App::get()->activeColor()));
        apply(n);
    });
    connect(hex_, &QLineEdit::editingFinished, this, [this] {
        QString t = hex_->text().trimmed().remove('#');
        if (t.size() == 3) t = QString(2, t[0]) + QString(2, t[1]) + QString(2, t[2]);
        bool ok = false;
        uint v = t.toUInt(&ok, 16);
        if (ok && t.size() == 6) v |= uint(qAlpha(App::get()->activeColor())) << 24;
        if (ok && (t.size() == 6 || t.size() == 8)) App::get()->setActiveColor(v);
        sync();
    });
    connect(App::get(), &App::colorsChanged, this, &ColorsPanel::sync);
    setExpanded(QSettings().value("colorsExpanded", false).toBool());
    sync();
}
void ColorsPanel::setExpanded(bool e) {
    expanded_ = e;
    right_->setVisible(e);
    palette_->setCols(e ? 32 : 16);
    if (!e) palette_->setCols(16);
    more_->setText(e ? "<< Less" : "More >>");
    QSettings().setValue("colorsExpanded", e);
    layout()->activate();
    emit sizeMayChange();
}
void ColorsPanel::apply(QColor c) { App::get()->setActiveColor(c.rgba()); }

void ColorsPanel::sync() {
    busy_ = true;
    App *a = App::get();
    const QColor c = QColor::fromRgba(a->activeColor());
    which_->setCurrentIndex(a->editPrimary ? 0 : 1);
    // Mantém matiz e saturação quando a cor não os define (cinza ou preto).
    const QColor cur = QColor::fromHsvF(float(qMin(h_, 0.9999)), float(s_), float(v_)).toRgb();
    if (qAbs(cur.red() - c.red()) > 1 || qAbs(cur.green() - c.green()) > 1 || qAbs(cur.blue() - c.blue()) > 1) {
        const QColor hsv = c.toHsv();
        v_ = hsv.valueF();
        if (v_ > 0) { s_ = hsv.saturationF(); if (hsv.hueF() >= 0) h_ = hsv.hueF(); }
        else s_ = 0;
    }
    wheel_->setHsv(h_, s_, v_);
    const int vals[7] = {c.red(), c.green(), c.blue(), qRound(h_ * 360), qRound(s_ * 100), qRound(v_ * 100), c.alpha()};
    for (int i = 0; i < 7; ++i) { sl_[i]->setValue(vals[i]); if (sp_[i]->value() != vals[i]) sp_[i]->setValue(vals[i]); }
    sl_[0]->setColors({QColor(0, c.green(), c.blue()), QColor(255, c.green(), c.blue())});
    sl_[1]->setColors({QColor(c.red(), 0, c.blue()), QColor(c.red(), 255, c.blue())});
    sl_[2]->setColors({QColor(c.red(), c.green(), 0), QColor(c.red(), c.green(), 255)});
    QVector<QColor> hue;
    for (int i = 0; i <= 12; ++i) hue << QColor::fromHsvF(float(i % 12) / 12, 1, 1);
    const float hf = float(qMin(h_, 0.9999));
    sl_[3]->setColors(hue);
    sl_[4]->setColors({QColor::fromHsvF(hf, 0, float(v_)), QColor::fromHsvF(hf, 1, float(v_))});
    sl_[5]->setColors({Qt::black, QColor::fromHsvF(hf, float(s_), 1)});
    QColor op = c, tr = c;
    op.setAlpha(255);
    tr.setAlpha(0);
    sl_[6]->setColors({tr, op}, true);
    if (!hex_->hasFocus())
        hex_->setText((c.alpha() == 255 ? c.name(QColor::HexRgb) : c.name(QColor::HexArgb)).mid(1).toUpper());
    swatches_->update();
    busy_ = false;
}

// ================================================================ miniaturas
ImageStrip::ImageStrip(QWidget *parent) : QWidget(parent) {
    setMouseTracking(true);
    setFixedHeight(52);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}
QSize ImageStrip::sizeHint() const { return {qMax(80, int(docs_.size()) * 62), 52}; }
void ImageStrip::setDocuments(const QVector<Document *> &docs, int cur) {
    docs_.clear();
    for (Document *d : docs) docs_ << d;
    for (auto it = cache_.begin(); it != cache_.end();) it = docs.contains(it.key()) ? std::next(it) : cache_.erase(it);
    cur_ = cur;
    const int total = int(docs_.size()) * 62;
    const int x = cur * 62 - scroll_;
    if (x < 0) scroll_ += x;
    else if (x + 62 > width()) scroll_ += x + 62 - width();
    scroll_ = qBound(0, scroll_, qMax(0, total - width()));
    update();
}
void ImageStrip::invalidate(Document *d) { cache_.remove(d); update(); }
QRect ImageStrip::cell(int i) const {
    return QRect(i * 62 - scroll_, 2, 60, 48);
}
QRect ImageStrip::closeRect(int i) const { const QRect r = cell(i); return QRect(r.right() - 15, r.y() + 1, 15, 15); }
void ImageStrip::paintEvent(QPaintEvent *) {
    QPainter p(this);
    for (int i = 0; i < docs_.size(); ++i) {
        Document *d = docs_[i];
        if (!d) continue;
        const QRect r = cell(i);
        if (i == cur_ || i == hover_) {
            QColor hc = palette().color(QPalette::Highlight);
            hc.setAlpha(i == cur_ ? 70 : 30);
            p.setPen(i == cur_ ? palette().color(QPalette::Highlight) : Qt::transparent);
            p.setBrush(hc);
            p.drawRoundedRect(r.adjusted(0, 0, -1, -1), 4, 4);
        }
        QPixmap &pm = cache_[d];
        if (pm.isNull()) pm = QPixmap::fromImage(thumbnail(d->composite(), {52, 40}));
        QRect t(QPoint(), pm.size());
        t.moveCenter(r.center());
        p.drawPixmap(t, pm);
        p.setBrush(Qt::NoBrush);
        p.setPen(QColor(120, 120, 120));
        p.drawRect(t.adjusted(-1, -1, 0, 0));
        if (d->isDirty()) { // asterisco de imagem não salva
            QFont f = font();
            f.setPixelSize(20);
            f.setBold(true);
            p.setFont(f);
            p.setPen(QColor(224, 110, 20));
            p.drawText(QRect(r.x() + 3, r.y(), 16, 22), Qt::AlignCenter, "*");
        }
        if ((i == hover_ || i == cur_) && dropAt_ < 0) {
            p.setBrush(QColor(220, 60, 50));
            p.setPen(Qt::NoPen);
            const QRect c = closeRect(i);
            p.drawRoundedRect(c, 3, 3);
            p.setPen(QPen(Qt::white, 1.5));
            p.drawLine(c.x() + 4, c.y() + 4, c.right() - 3, c.bottom() - 3);
            p.drawLine(c.right() - 3, c.y() + 4, c.x() + 4, c.bottom() - 3);
        }
    }
    if (dropAt_ >= 0) { // marca onde a miniatura arrastada vai entrar
        const int x = dropAt_ * 62 - scroll_ - 1;
        p.fillRect(QRect(x - 1, 2, 3, 48), palette().color(QPalette::Highlight));
    }
}
int ImageStrip::dropIndex(QPoint p) const {
    return qBound(0, (p.x() + scroll_ + 31) / 62, int(docs_.size()));
}
void ImageStrip::mousePressEvent(QMouseEvent *e) {
    press_ = -1;
    for (int i = 0; i < docs_.size(); ++i) {
        if (!cell(i).contains(e->position().toPoint())) continue;
        if (e->button() == Qt::MiddleButton || (e->button() == Qt::LeftButton && closeRect(i).contains(e->position().toPoint())))
            emit closeRequested(i);
        else if (e->button() == Qt::LeftButton) {
            press_ = i;
            pressPos_ = e->position().toPoint();
            emit chosen(i);
        }
        return;
    }
}
void ImageStrip::mouseMoveEvent(QMouseEvent *e) {
    const QPoint pt = e->position().toPoint();
    if (press_ >= 0 && (e->buttons() & Qt::LeftButton) &&
        (dropAt_ >= 0 || (pt - pressPos_).manhattanLength() >= QApplication::startDragDistance())) {
        dropAt_ = dropIndex(pt);
        if (pt.x() < 10) scroll_ = qMax(0, scroll_ - 8);
        else if (pt.x() > width() - 10) scroll_ = qBound(0, scroll_ + 8, qMax(0, int(docs_.size()) * 62 - width()));
        setCursor(Qt::ClosedHandCursor);
    }
    hover_ = -1;
    for (int i = 0; i < docs_.size(); ++i) if (cell(i).contains(pt)) hover_ = i;
    update();
}
void ImageStrip::mouseReleaseEvent(QMouseEvent *e) {
    const int from = press_, at = dropAt_ < 0 ? -1 : dropIndex(e->position().toPoint());
    press_ = dropAt_ = -1;
    unsetCursor();
    update();
    if (from < 0 || at < 0) return;
    const int to = at > from ? at - 1 : at;
    if (to != from) emit moveRequested(from, to);
}
void ImageStrip::contextMenuEvent(QContextMenuEvent *e) {
    QMenu m(this);
    m.addSection("Sort Images");
    const int cur = App::get()->stripSort;
    const char *names[] = {"Manual (drag to reorder)", "By Name", "By Folder", "By Date Modified (newest first)", "By Date Modified (oldest first)", "By Size (largest first)"};
    for (int i = 0; i < 6; ++i) {
        QAction *a = m.addAction(names[i]);
        a->setCheckable(true);
        a->setChecked(i == cur);
        connect(a, &QAction::triggered, this, [this, i] { emit sortRequested(i); });
    }
    m.exec(e->globalPos());
}
void ImageStrip::wheelEvent(QWheelEvent *e) {
    scroll_ = qBound(0, scroll_ - e->angleDelta().y() / 2, qMax(0, int(docs_.size()) * 62 - width()));
    update();
}
bool ImageStrip::event(QEvent *e) {
    if (e->type() == QEvent::ToolTip) {
        auto *h = static_cast<QHelpEvent *>(e);
        for (int i = 0; i < docs_.size(); ++i)
            if (docs_[i] && cell(i).contains(h->pos())) {
                QToolTip::showText(h->globalPos(), docs_[i]->path.isEmpty() ? docs_[i]->title() : docs_[i]->path, this);
                return true;
            }
        QToolTip::hideText();
        return true;
    }
    return QWidget::event(e);
}
