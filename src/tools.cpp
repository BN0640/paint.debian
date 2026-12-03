#include "tools.h"
#include "canvas.h"

// ================================================================ auxiliares
static constexpr double kHandle = 5; // raio dos pontos de controle, na tela

static void drawNub(QPainter &p, QPointF v, bool hot = false) {
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(QColor(0, 0, 0, 200), 1));
    p.setBrush(hot ? QColor(120, 190, 255) : QColor(255, 255, 255));
    p.drawEllipse(v, kHandle, kHandle);
    p.setBrush(Qt::NoBrush);
}
static void drawMoveNub(QPainter &p, QPointF v) {
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(QColor(0, 0, 0, 200), 1));
    p.setBrush(QColor(255, 255, 255, 235));
    p.drawRoundedRect(QRectF(v.x() - 9, v.y() - 9, 18, 18), 3, 3);
    p.setPen(QPen(Qt::black, 1.3));
    for (int k = 0; k < 4; ++k) {
        p.save();
        p.translate(v);
        p.rotate(90 * k);
        p.drawLine(QPointF(0, 0), QPointF(0, -6));
        p.drawLine(QPointF(0, -6), QPointF(-2, -4));
        p.drawLine(QPointF(0, -6), QPointF(2, -4));
        p.restore();
    }
    p.setBrush(Qt::NoBrush);
}
static void dashedOutline(QPainter &p, const QPainterPath &path) {
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(255, 255, 255, 220), 1));
    p.drawPath(path);
    QPen d(QColor(0, 0, 0, 220), 1);
    d.setDashPattern({3, 3});
    p.setPen(d);
    p.drawPath(path);
}
static bool near(QPointF a, QPointF b, double r = kHandle + 4) { return std::hypot(a.x() - b.x(), a.y() - b.y()) <= r; }
static QPointF snapAngle(QPointF from, QPointF to) {
    const QPointF d = to - from;
    const double len = std::hypot(d.x(), d.y()), st = M_PI / 12;
    const double a = std::round(std::atan2(d.y(), d.x()) / st) * st;
    return from + QPointF(std::cos(a), std::sin(a)) * len;
}
static QTransform rotationAbout(QPointF c, double deg) {
    return QTransform::fromTranslate(-c.x(), -c.y()) * QTransform().rotate(deg) * QTransform::fromTranslate(c.x(), c.y());
}

void paintMask(QImage &dst, const QImage &base, const QImage &mask, QPoint mo, QRect r,
               const Selection &sel, const PaintSource &src, int blend) {
    r &= dst.rect() & QRect(mo, mask.size());
    if (!sel.isEmpty()) r &= sel.bounds;
    if (r.isEmpty()) return;
    uchar *bits = dst.bits();
    const qsizetype bpl = dst.bytesPerLine();
    const bool same = base.constBits() == bits;
    parallelRows(r.top(), r.bottom() + 1, [&](int a, int b) {
        for (int y = a; y < b; ++y) {
            QRgb *d = reinterpret_cast<QRgb *>(bits + y * bpl);
            const QRgb *s = same ? d : reinterpret_cast<const QRgb *>(base.constScanLine(y));
            const uchar *m = mask.constScanLine(y - mo.y()) - mo.x();
            for (int x = r.left(); x <= r.right(); ++x) {
                int cov = m[x];
                if (cov && !sel.isEmpty()) cov = div255(cov * sel.at(x, y));
                if (!cov) { d[x] = s[x]; continue; }
                const QRgb col = src.at(x, y);
                d[x] = blend == kOverwrite ? lerpPixel(s[x], col, cov) : blendPixel(BlendMode(blend), s[x], col, cov);
            }
        }
    });
}

static PaintSource colorSource(bool right) {
    App *a = App::get();
    PaintSource s{a->primary, a->secondary, a->opt.fill};
    if (right) std::swap(s.fg, s.bg);
    return s;
}

static bool similar(QRgb a, QRgb b, int limit) {
    const int dr = qRed(a) - qRed(b), dg = qGreen(a) - qGreen(b), db = qBlue(a) - qBlue(b), da = qAlpha(a) - qAlpha(b);
    const int al = (qAlpha(a) + qAlpha(b)) / 2;
    return (dr * dr + dg * dg + db * db) / 256 * al + ((dr * dr + dg * dg + db * db) % 256) * al / 256 + da * da <= limit;
}
static int toleranceLimit(int percent) {
    const double t = percent / 100.0 * percent / 100.0 * 256;
    return int(t * t * 4);
}

QImage floodMask(const QImage &img, QPoint st, int tol, bool global, const Selection *lim, QRect *bounds) {
    QImage mask(img.size(), QImage::Format_Grayscale8);
    mask.fill(0);
    *bounds = QRect();
    if (!img.rect().contains(st)) return mask;
    const int limit = toleranceLimit(tol), w = img.width(), h = img.height();
    const QRgb ref = img.pixel(st);
    uchar *mb = mask.bits();
    const qsizetype mbpl = mask.bytesPerLine();
    auto ok = [&](const QRgb *l, int x, int y) {
        return similar(l[x], ref, limit) && (!lim || lim->isEmpty() || lim->at(x, y) > 0);
    };
    if (global) {
        parallelRows(0, h, [&](int a, int b) {
            for (int y = a; y < b; ++y) {
                const QRgb *l = reinterpret_cast<const QRgb *>(img.constScanLine(y));
                for (int x = 0; x < w; ++x) if (ok(l, x, y)) mb[y * mbpl + x] = 255;
            }
        });
        *bounds = img.rect();
        return mask;
    }
    std::vector<QPoint> stack;
    if (lim && !lim->isEmpty() && !lim->at(st.x(), st.y())) return mask;
    stack.push_back(st);
    while (!stack.empty()) {
        const QPoint p = stack.back();
        stack.pop_back();
        const int y = p.y();
        uchar *m = mb + y * mbpl;
        if (m[p.x()]) continue;
        const QRgb *l = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        int a = p.x(), b = p.x();
        while (a > 0 && !m[a - 1] && ok(l, a - 1, y)) --a;
        while (b < w - 1 && !m[b + 1] && ok(l, b + 1, y)) ++b;
        memset(m + a, 255, size_t(b - a + 1));
        *bounds |= QRect(a, y, b - a + 1, 1);
        for (int ny : {y - 1, y + 1}) {
            if (ny < 0 || ny >= h) continue;
            const QRgb *nl = reinterpret_cast<const QRgb *>(img.constScanLine(ny));
            const uchar *nm = mb + ny * mbpl;
            bool run = false;
            for (int x = a; x <= b; ++x) {
                const bool f = !nm[x] && ok(nl, x, ny);
                if (f && !run) stack.push_back(QPoint(x, ny));
                run = f;
            }
        }
    }
    return mask;
}

// ================================================================ Tool
Tool::Tool(Canvas *cv, ToolId i) : QObject(cv), id(i), c(cv) {}
Document *Tool::doc() const { return c->doc(); }
bool Tool::key(QKeyEvent *e) {
    if (pending() && (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter || e->key() == Qt::Key_Escape)) {
        finish();
        return true;
    }
    return false;
}

namespace {
// ================================================================ seleção
class SelectTool : public Tool {
public:
    using Tool::Tool;
    void press(const MouseEv &e) override {
        mode_ = opt().selMode;
        const bool right = e.button == Qt::RightButton;
        if (e.mods & Qt::ControlModifier) mode_ = right ? SelMode::Invert : SelMode::Add;
        else if (e.mods & Qt::AltModifier) mode_ = right ? SelMode::Intersect : SelMode::Subtract;
        base_ = doc()->s.sel;
        doc()->begin();
        start_ = e.pos;
        startView_ = e.view;
        moved_ = false;
        lasso_ = QPolygonF{e.pos};
        active_ = true;
    }
    void move(const MouseEv &e) override {
        if (!active_) return;
        if (!moved_ && std::hypot(e.view.x() - startView_.x(), e.view.y() - startView_.y()) < 3 && !fixedSize()) return;
        moved_ = true;
        update(e);
    }
    void release(const MouseEv &e) override {
        if (!active_) return;
        active_ = false;
        if (fixedSize() && !moved_) { moved_ = true; update(e); }
        if (!moved_) {
            if (mode_ == SelMode::Replace && !base_.isEmpty()) {
                doc()->setSelection({});
                doc()->commit("Deselect", "deselect");
            } else doc()->cancelEdit();
            return;
        }
        if (!doc()->commit(info().name, info().icon)) doc()->cancelEdit();
    }
    bool key(QKeyEvent *e) override {
        if (e->key() == Qt::Key_Escape && active_) {
            active_ = false;
            doc()->cancelEdit();
            doc()->setSelection(base_);
            return true;
        }
        return false;
    }
private:
    bool fixedSize() const { return (id == ToolId::RectSelect || id == ToolId::EllipseSelect) && opt().rectMode == 2; }
    void update(const MouseEv &e) {
        QPainterPath path;
        if (id == ToolId::Lasso) {
            lasso_ << e.pos;
            path.setFillRule(Qt::WindingFill);
            path.addPolygon(lasso_);
            path.closeSubpath();
        } else {
            QPointF a = start_, b = e.pos;
            if (fixedSize()) {
                const double u = App::get()->units == 0 ? 1 : App::get()->units == 1 ? doc()->s.dpi : doc()->s.dpi / 2.54;
                a = b;
                b = a + QPointF(opt().rectW, opt().rectH) * u;
            } else if (opt().rectMode == 1 || (e.mods & Qt::ShiftModifier)) {
                const double ratio = (e.mods & Qt::ShiftModifier) || opt().rectH <= 0 ? 1 : opt().rectW / opt().rectH;
                double w = std::fabs(b.x() - a.x()), h = std::fabs(b.y() - a.y());
                if (w / ratio > h) w = h * ratio; else h = w / ratio;
                b = a + QPointF(b.x() < a.x() ? -w : w, b.y() < a.y() ? -h : h);
            }
            // Os limites sempre caem em bordas de pixels.
            const QRectF r = QRectF(a, b).normalized();
            const QPointF p0(std::floor(r.left()), std::floor(r.top()));
            const QPointF p1 = fixedSize() ? p0 + QPointF(qRound(r.width()), qRound(r.height()))
                                           : QPointF(std::ceil(r.right()), std::ceil(r.bottom()));
            const QRectF q(p0, p1);
            if (id == ToolId::EllipseSelect) path.addEllipse(q); else path.addRect(q);
        }
        const Selection n = Selection::fromPath(path, opt().selAA && id != ToolId::RectSelect, doc()->rect());
        doc()->setSelection(base_.combined(n, mode_, doc()->rect()));
    }
    Selection base_;
    SelMode mode_ = SelMode::Replace;
    QPointF start_, startView_;
    QPolygonF lasso_;
    bool active_ = false, moved_ = false;
};

// ================================================================ pincéis
class StrokeTool : public Tool {
public:
    using Tool::Tool;
    QCursor cursor() override {
        if (id == ToolId::CloneStamp && anchorSet_ == false) return Qt::PointingHandCursor;
        return Qt::CrossCursor;
    }
    void activate() override { if (id == ToolId::CloneStamp) anchorSet_ = anchorDoc_ && anchorDoc_ == doc(); }
    void press(const MouseEv &e) override {
        Document *d = doc();
        if (id == ToolId::CloneStamp) {
            if (e.mods & Qt::ControlModifier || (e.button == Qt::RightButton)) {
                anchor_ = e.pos;
                anchorSet_ = true;
                offsetSet_ = false;
                anchorDoc_ = d;
                anchorLayer_ = d->layer().id;
                c->update();
                return;
            }
            if (!anchorSet_ || anchorDoc_ != d) return;
            if (!offsetSet_) {
                offset_ = QPoint(qRound(anchor_.x() - e.pos.x()), qRound(anchor_.y() - e.pos.y()));
                offsetSet_ = true;
            }
            const int i = d->indexOfLayer(anchorLayer_);
            cloneSrc_ = (i >= 0 ? d->s.layers[i] : d->layer()).img;
        }
        d->begin();
        base_ = d->layer().img;
        mask_ = QImage(d->s.size, QImage::Format_Grayscale8);
        mask_.fill(0);
        src_ = colorSource(e.button == Qt::RightButton);
        right_ = e.button == Qt::RightButton;
        if (id == ToolId::Recolor) {
            limit_ = toleranceLimit(opt().tolerance);
            target_ = right_ ? App::get()->primary : App::get()->secondary;
            if (opt().recolor == 1 && d->rect().contains(e.px)) target_ = d->layer().img.pixel(e.px);
        }
        active_ = true;
        left_ = 0;
        last_ = e.pos;
        lastPx_ = e.px;
        lastPressure_ = e.pressure;
        if (id == ToolId::Pencil) pencil(e.px, e.px);
        else { const QRect r = segment(e.pos, e.pos, e.pressure, e.pressure, true); render(r); }
    }
    void move(const MouseEv &e) override {
        hover(e);
        if (!active_) return;
        if (id == ToolId::Pencil) { pencil(lastPx_, e.px); lastPx_ = e.px; return; }
        if (e.pos == last_) return;
        render(segment(last_, e.pos, lastPressure_, e.pressure, false));
        last_ = e.pos;
        lastPressure_ = e.pressure;
    }
    void release(const MouseEv &) override {
        if (!active_) return;
        active_ = false;
        base_ = mask_ = cloneSrc_ = QImage();
        doc()->commit(info().name, info().icon);
    }
    void hover(const MouseEv &e) override {
        const double r = opt().brushSize * c->zoom() / 2 + 12;
        c->update(QRectF(lastView_.x() - r, lastView_.y() - r, 2 * r, 2 * r).toAlignedRect());
        lastView_ = e.view;
        c->update(QRectF(lastView_.x() - r, lastView_.y() - r, 2 * r, 2 * r).toAlignedRect());
        if (id == ToolId::CloneStamp) c->update();
    }
    void paintOverlay(QPainter &p) override {
        if (id == ToolId::Pencil) return;
        const double r = opt().brushSize * c->zoom() / 2;
        auto ring = [&](QPointF v) {
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(QColor(255, 255, 255, 200), 1));
            p.drawEllipse(v, r + 1, r + 1);
            p.setPen(QPen(QColor(0, 0, 0, 200), 1));
            p.drawEllipse(v, r, r);
        };
        if (c->mouseInside() && r > 2) ring(lastView_);
        if (id == ToolId::CloneStamp && anchorSet_) {
            const QPointF a = offsetSet_ ? lastView_ + QPointF(offset_) * c->zoom() : c->toView(anchor_);
            ring(a);
            p.setPen(QPen(Qt::black, 1));
            p.drawLine(a - QPointF(5, 0), a + QPointF(5, 0));
            p.drawLine(a - QPointF(0, 5), a + QPointF(0, 5));
        }
    }
    bool key(QKeyEvent *e) override {
        if (e->key() == Qt::Key_Escape && active_) {
            active_ = false;
            doc()->cancelEdit();
            return true;
        }
        return false;
    }

private:
    void pencil(QPoint a, QPoint b) {
        Document *d = doc();
        QRect dirty = QRect(a, QSize(1, 1)) | QRect(b, QSize(1, 1));
        int x = a.x(), y = a.y();
        const int dx = std::abs(b.x() - x), dy = -std::abs(b.y() - y), sx = x < b.x() ? 1 : -1, sy = y < b.y() ? 1 : -1;
        int err = dx + dy;
        for (;;) {
            if (d->rect().contains(x, y)) mask_.scanLine(y)[x] = 255;
            if (x == b.x() && y == b.y()) break;
            const int e2 = 2 * err;
            if (e2 >= dy) { err += dy; x += sx; }
            if (e2 <= dx) { err += dx; y += sy; }
        }
        src_.hatch = 0;
        render(dirty);
    }

    // Acumula a cobertura do trecho a-b na máscara do traço.
    QRect segment(QPointF a, QPointF b, double pa, double pb, bool first) {
        const double size = opt().brushSize, hard = opt().hardness / 100.0;
        const bool aa = opt().aa;
        const double len = std::hypot(b.x() - a.x(), b.y() - a.y());
        if (!aa || hard >= 0.999) { // traço contínuo exato
            const double r = qMax(0.5, size * (pa + pb) / 4);
            const QRect box = QRectF(a, b).normalized().adjusted(-r - 2, -r - 2, r + 2, r + 2).toAlignedRect() & doc()->rect();
            const QPointF v = b - a;
            const double vv = v.x() * v.x() + v.y() * v.y();
            uchar *bits = mask_.bits();
            const qsizetype bpl = mask_.bytesPerLine();
            parallelRows(box.top(), box.bottom() + 1, [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) {
                    uchar *m = bits + y * bpl;
                    for (int x = box.left(); x <= box.right(); ++x) {
                        const double px = x + .5 - a.x(), py = y + .5 - a.y();
                        const double t = vv > 0 ? qBound(0., (px * v.x() + py * v.y()) / vv, 1.) : 0;
                        const double dd = std::hypot(px - t * v.x(), py - t * v.y());
                        const int cov = aa ? clamp255(int((r - dd + .5) * 255)) : dd <= r ? 255 : 0;
                        if (cov > m[x]) m[x] = uchar(cov);
                    }
                }
            });
            if (!aa && size <= 1) { // sem falhas em linhas finas
                const int n = int(len * 2) + 1;
                for (int i = 0; i <= n; ++i) {
                    const QPointF q = a + (b - a) * (double(i) / n);
                    const QPoint ip(int(std::floor(q.x())), int(std::floor(q.y())));
                    if (doc()->rect().contains(ip)) mask_.scanLine(ip.y())[ip.x()] = 255;
                }
            }
            return box;
        }
        const double step = qMax(0.5, size * opt().spacing / 100.0);
        QRect dirty;
        double pos = first ? 0 : left_;
        while (pos <= len) {
            const double t = len > 0 ? pos / len : 0;
            dirty |= dab(a + (b - a) * t, qMax(0.5, size * (pa + (pb - pa) * t) / 2), hard);
            pos += step;
            if (first && len == 0) break;
        }
        left_ = first && len == 0 ? step : pos - len;
        return dirty;
    }
    QRect dab(QPointF p, double r, double hard) {
        const QRect box = QRectF(p.x() - r - 1, p.y() - r - 1, 2 * r + 2, 2 * r + 2).toAlignedRect() & doc()->rect();
        if (box.isEmpty()) return box;
        const double inner = r * hard, w = qMax(1e-6, r - inner);
        uchar *bits = mask_.bits();
        const qsizetype bpl = mask_.bytesPerLine();
        parallelRows(box.top(), box.bottom() + 1, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                uchar *m = bits + y * bpl;
                for (int x = box.left(); x <= box.right(); ++x) {
                    const double dd = std::hypot(x + .5 - p.x(), y + .5 - p.y());
                    if (dd >= r + .5) continue;
                    double cv;
                    if (dd <= inner) cv = 1;
                    else { const double t = qMin(1., (dd - inner) / w); cv = (1 + std::cos(M_PI * t)) / 2; }
                    cv *= qBound(0., r - dd + .5, 1.);
                    if (cv <= 0) continue;
                    m[x] = uchar(qMin(255, m[x] + int((255 - m[x]) * cv + .5)));
                }
            }
        });
        return box;
    }

    void render(QRect r) {
        Document *d = doc();
        r &= d->rect();
        const Selection &sel = d->s.sel;
        if (!sel.isEmpty()) r &= sel.bounds;
        if (r.isEmpty()) return;
        QImage &dst = d->layer().img;
        if (id == ToolId::Paintbrush || id == ToolId::Pencil) {
            paintMask(dst, base_, mask_, {}, r, sel, src_, opt().blend);
            d->touch(r);
            return;
        }
        uchar *bits = dst.bits();
        const qsizetype bpl = dst.bytesPerLine();
        const int strength = qAlpha(right_ ? App::get()->secondary : App::get()->primary);
        const int blend = opt().blend;
        parallelRows(r.top(), r.bottom() + 1, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                QRgb *o = reinterpret_cast<QRgb *>(bits + y * bpl);
                const QRgb *s = reinterpret_cast<const QRgb *>(base_.constScanLine(y));
                const uchar *m = mask_.constScanLine(y);
                for (int x = r.left(); x <= r.right(); ++x) {
                    int cov = m[x];
                    if (cov && !sel.isEmpty()) cov = div255(cov * sel.at(x, y));
                    if (!cov) { o[x] = s[x]; continue; }
                    if (id == ToolId::Eraser) {
                        const int al = div255(qAlpha(s[x]) * (255 - div255(cov * strength)));
                        o[x] = al ? (s[x] & 0xFFFFFF) | uint(al) << 24 : kTransparent;
                    } else if (id == ToolId::CloneStamp) {
                        const int sx = x + offset_.x(), sy = y + offset_.y();
                        if (!cloneSrc_.rect().contains(sx, sy)) { o[x] = s[x]; continue; }
                        const QRgb q = reinterpret_cast<const QRgb *>(cloneSrc_.constScanLine(sy))[sx];
                        o[x] = blend == kOverwrite ? lerpPixel(s[x], q, cov) : blendPixel(BlendMode(blend), s[x], q, cov);
                    } else { // Recolor: mantém a diferença em relação à cor-alvo
                        if (!similar(s[x], target_, limit_) || !qAlpha(s[x])) { o[x] = s[x]; continue; }
                        const QRgb to = src_.fg;
                        const QRgb q = qRgba(clamp255(qRed(to) + qRed(s[x]) - qRed(target_)),
                                             clamp255(qGreen(to) + qGreen(s[x]) - qGreen(target_)),
                                             clamp255(qBlue(to) + qBlue(s[x]) - qBlue(target_)),
                                             clamp255(qAlpha(to) + qAlpha(s[x]) - qAlpha(target_)));
                        o[x] = lerpPixel(s[x], q, cov);
                    }
                }
            }
        });
        d->touch(r);
    }

    bool active_ = false, right_ = false;
    QImage base_, mask_, cloneSrc_;
    PaintSource src_{0, 0, 0};
    QPointF last_, lastView_{-1e4, -1e4};
    QPoint lastPx_;
    double lastPressure_ = 1, left_ = 0;
    QPointF anchor_;
    QPoint offset_;
    bool anchorSet_ = false, offsetSet_ = false;
    QPointer<Document> anchorDoc_;
    int anchorLayer_ = 0;
    QRgb target_ = 0;
    int limit_ = 0;
};

// ================================================================ sessão viva
class LiveTool : public Tool {
public:
    using Tool::Tool;
    bool pending() const override { return live_; }
    void finish() override {
        if (!live_) return;
        if (!keepResult()) { cancel(); return; }
        live_ = false;
        Document *d = doc_;
        base_ = QImage();
        clearSteps();
        if (d) d->commit(commitName(), info().icon);
        ended();
        emit pendingChanged();
        c->update();
    }
    void cancel() override {
        if (!live_) return;
        live_ = false;
        base_ = QImage();
        clearSteps();
        if (doc_) doc_->cancelEdit();
        ended();
        emit pendingChanged();
        c->update();
    }
    bool undoStep() override {
        if (!live_) return false;
        if (undo_.empty()) { cancel(); return true; }
        redo_.push_back(state());
        setState(undo_.back());
        undo_.pop_back();
        render();
        emit pendingChanged();
        return true;
    }
    bool redoStep() override {
        if (!live_ || redo_.empty()) return false;
        undo_.push_back(state());
        setState(redo_.back());
        redo_.pop_back();
        render();
        emit pendingChanged();
        return true;
    }
    bool canRedoStep() const override { return live_ && !redo_.empty(); }
    void optionsChanged() override { if (live_) render(); }
    void documentReset() override {
        if (!live_ || (doc_ && doc_->editing())) return;
        live_ = false;
        base_ = QImage();
        clearSteps();
        ended();
        emit pendingChanged();
    }
protected:
    void beginLive() {
        doc_ = doc();
        doc_->begin();
        base_ = doc_->layer().img;
        dirty_ = QRect();
        live_ = true;
        clearSteps();
    }
    void pushStep() { undo_.push_back(state()); redo_.clear(); }
    void dropStep() { if (!undo_.empty()) undo_.pop_back(); }
    // Restaura a área da última renderização antes de redesenhar.
    void restore() {
        const QRect r = dirty_ & base_.rect();
        if (!r.isEmpty()) {
            QImage &dst = doc_->layer().img;
            for (int y = r.top(); y <= r.bottom(); ++y)
                memcpy(dst.scanLine(y) + r.x() * 4, base_.constScanLine(y) + r.x() * 4, size_t(r.width()) * 4);
        }
        pendingTouch_ = r;
        dirty_ = QRect();
    }
    void rendered(const QRect &r) {
        dirty_ = r & doc_->rect();
        doc_->touch(dirty_ | pendingTouch_);
        pendingTouch_ = QRect();
        c->update();
    }
    virtual std::any state() const = 0;
    virtual void setState(const std::any &) = 0;
    virtual void render() = 0;
    virtual void ended() {}
    virtual bool keepResult() const { return true; }
    virtual QString commitName() const { return info().name; }
    void clearSteps() { undo_.clear(); redo_.clear(); }

    bool live_ = false;
    QPointer<Document> doc_;
    QImage base_;
    QRect dirty_, pendingTouch_;
    std::vector<std::any> undo_, redo_;
};

// ================================================================ mover
class MoveTool : public LiveTool {
public:
    using LiveTool::LiveTool;
    bool isPixels() const { return id == ToolId::MovePixels; }
    QString commitName() const override { return info().name; }
    QString macroLine() const override { return line_; }
    void finish() override {
        if (live_) line_ = describe();
        LiveTool::finish();
        line_.clear();
    }

    void armPaste(const QImage &base, const QImage &pixels, const Selection &sel) {
        armed_ = true;
        armBase_ = base;
        pixels_ = pixels;
        baseSel_ = sel;
        xf_ = QTransform();
        armKey_ = doc()->layer().img.cacheKey();
        armDoc_ = doc();
        c->update();
    }
    void press(const MouseEv &e) override {
        Document *d = doc();
        if (!live_) {
            if (armed_ && (armDoc_ != d || armKey_ != d->layer().img.cacheKey())) ended();
            if (!armed_) { baseSel_ = d->s.sel; xf_ = QTransform(); }
            if (baseSel_.isEmpty()) {
                if (!isPixels()) return;
                QPainterPath all;
                all.addRect(d->rect());
                baseSel_ = Selection::fromPath(all, false);
            }
        }
        handle_ = hit(e.view);
        start_ = e.pos;
        startView_ = e.view;
        startXf_ = xf_;
        rotating_ = e.button == Qt::RightButton || handle_ == 9;
        copy_ = (e.mods & Qt::ControlModifier) && isPixels();
        dragging_ = true;
        moved_ = false;
    }
    void move(const MouseEv &e) override {
        if (!dragging_) return;
        if (!moved_) {
            if (std::hypot(e.view.x() - startView_.x(), e.view.y() - startView_.y()) < 2) return;
            begin(copy_);
            moved_ = true;
        }
        apply(e);
        render();
    }
    void release(const MouseEv &) override {
        dragging_ = false;
        if (moved_ && !isPixels()) finish(); // cada arraste do contorno é um passo do histórico
        c->update();
    }
    void hover(const MouseEv &e) override { hover_ = hit(e.view); }
    QCursor cursor() override {
        if (!doc() || (!live_ && !armed_ && doc()->s.sel.isEmpty() && !isPixels())) return Qt::ArrowCursor;
        const int h = dragging_ ? handle_ : hover_;
        if (h == 9 || (dragging_ && rotating_)) return Qt::PointingHandCursor;
        if (h < 0) return Qt::SizeAllCursor;
        const QPointF ctr = mapView(QRectF(box()).center()), v = mapView(handles()[h]) - ctr;
        double a = std::fmod(std::atan2(v.y(), v.x()) * 180 / M_PI + 360, 180);
        if (a < 22.5 || a > 157.5) return Qt::SizeHorCursor;
        if (a < 67.5) return Qt::SizeFDiagCursor;
        if (a < 112.5) return Qt::SizeVerCursor;
        return Qt::SizeBDiagCursor;
    }
    void paintOverlay(QPainter &p) override {
        if (!live_ && !armed_ && doc()->s.sel.isEmpty()) return;
        const auto h = handles();
        QPolygonF poly{mapView(h[0]), mapView(h[2]), mapView(h[4]), mapView(h[6])};
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(QColor(0, 120, 215, 160), 1));
        p.setBrush(Qt::NoBrush);
        p.drawPolygon(poly);
        for (int i = 0; i < 8; ++i) drawNub(p, mapView(h[i]), hover_ == i);
        if (live_ || dragging_) {
            const QPointF o = mapView(QRectF(box()).center());
            p.setPen(QPen(QColor(0, 0, 0, 160), 1));
            p.drawLine(o - QPointF(5, 0), o + QPointF(5, 0));
            p.drawLine(o - QPointF(0, 5), o + QPointF(0, 5));
        }
    }
    bool key(QKeyEvent *e) override {
        QPoint d;
        switch (e->key()) {
        case Qt::Key_Left: d = {-1, 0}; break;
        case Qt::Key_Right: d = {1, 0}; break;
        case Qt::Key_Up: d = {0, -1}; break;
        case Qt::Key_Down: d = {0, 1}; break;
        default: return Tool::key(e);
        }
        if (!live_ && !armed_ && doc()->s.sel.isEmpty()) return false;
        if (e->modifiers() & Qt::ControlModifier) d *= 10;
        if (!live_ && !armed_) { baseSel_ = doc()->s.sel; xf_ = QTransform(); }
        begin(false);
        xf_ = xf_ * QTransform::fromTranslate(d.x(), d.y());
        render();
        if (!isPixels()) finish();
        return true;
    }

protected:
    struct St { QTransform xf; QImage base; };
    std::any state() const override { return St{xf_, base_}; }
    void setState(const std::any &s) override {
        const St st = std::any_cast<St>(s);
        xf_ = st.xf;
        if (base_.cacheKey() != st.base.cacheKey()) { dirty_ = doc_->rect(); base_ = st.base; }
    }
    void begin(bool copy) {
        if (!live_) { sessArmed_ = armed_; sessCopy_ = copy && isPixels(); sessComplex_ = false; }
        else if (copy && isPixels()) sessComplex_ = true; // várias cópias numa sessão
        if (live_) {
            pushStep();
            if (copy && isPixels()) { base_ = doc_->layer().img; base_.detach(); }
            return;
        }
        const bool armed = armed_;
        beginLive();
        if (!isPixels()) return;
        if (armed) {
            base_ = copy ? doc_->layer().img : armBase_;
            dirty_ = doc_->rect();
            return;
        }
        // Levanta os pixels: sobra um buraco transparente na camada.
        const QImage layer = doc_->layer().img;
        const QRect r = baseSel_.bounds & layer.rect();
        pixels_ = newImage(baseSel_.bounds.size(), kTransparent);
        QImage hole = layer.copy();
        for (int y = r.top(); y <= r.bottom(); ++y) {
            QRgb *h = reinterpret_cast<QRgb *>(hole.scanLine(y));
            QRgb *o = reinterpret_cast<QRgb *>(pixels_.scanLine(y - baseSel_.bounds.y())) - baseSel_.bounds.x();
            for (int x = r.left(); x <= r.right(); ++x) {
                const int cov = baseSel_.at(x, y), al = qAlpha(h[x]);
                const int up = div255(al * cov);
                if (up) o[x] = (h[x] & 0xFFFFFF) | uint(up) << 24;
                const int rest = al - up;
                h[x] = rest ? (h[x] & 0xFFFFFF) | uint(rest) << 24 : kTransparent;
            }
        }
        base_ = copy ? layer : hole;
        dirty_ = doc_->rect();
    }
    void apply(const MouseEv &e) {
        if (rotating_) {
            const QPointF o = startXf_.map(QRectF(box()).center());
            double a = (std::atan2(e.pos.y() - o.y(), e.pos.x() - o.x()) -
                        std::atan2(start_.y() - o.y(), start_.x() - o.x())) * 180 / M_PI;
            if (e.mods & Qt::ShiftModifier) a = std::round(a / 15) * 15;
            xf_ = startXf_ * rotationAbout(o, a);
        } else if (handle_ < 0) {
            QPointF d = e.pos - start_;
            if (e.mods & Qt::ShiftModifier) { if (std::fabs(d.x()) > std::fabs(d.y())) d.setY(0); else d.setX(0); }
            xf_ = startXf_ * QTransform::fromTranslate(std::round(d.x()), std::round(d.y()));
        } else {
            bool ok = false;
            const QTransform inv = startXf_.inverted(&ok);
            if (!ok) return;
            const auto h = handles();
            const QPointF hp = h[handle_], an = h[(handle_ + 4) % 8];
            QPointF m = inv.map(hp.isNull() ? e.pos : startXf_.map(hp) + (e.pos - start_));
            if (startXf_.type() <= QTransform::TxScale) { // sem rotação: bordas em pixels inteiros
                QPointF w = startXf_.map(m);
                m = inv.map(QPointF(std::round(w.x()), std::round(w.y())));
            }
            double sx = hp.x() == an.x() ? 1 : (m.x() - an.x()) / (hp.x() - an.x());
            double sy = hp.y() == an.y() ? 1 : (m.y() - an.y()) / (hp.y() - an.y());
            const bool corner = handle_ % 2 == 0;
            if (corner && (e.mods & Qt::ShiftModifier)) {
                const double s = qMax(std::fabs(sx), std::fabs(sy));
                sx = sx < 0 ? -s : s;
                sy = sy < 0 ? -s : s;
            }
            auto fix = [](double s) { return std::fabs(s) < 1e-3 ? (s < 0 ? -1e-3 : 1e-3) : s; };
            QTransform s;
            s.translate(an.x(), an.y());
            s.scale(fix(sx), fix(sy));
            s.translate(-an.x(), -an.y());
            xf_ = s * startXf_;
        }
    }
    void render() override {
        doc_->s.sel = baseSel_.transformed(xf_, opt().selAA);
        if (isPixels()) {
            restore();
            QPoint at;
            const QPoint o = baseSel_.bounds.topLeft();
            const QImage t = transformImage(pixels_, QTransform::fromTranslate(o.x(), o.y()) * xf_, opt().resample == 1, &at);
            blendImage(doc_->layer().img, t, at);
            rendered(QRect(at, t.size()));
        }
        emit doc_->selectionChanged();
        emit pendingChanged();
        c->update();
    }
    void ended() override {
        armed_ = false;
        dragging_ = false;
        pixels_ = armBase_ = QImage();
        baseSel_ = Selection();
        xf_ = QTransform();
    }
    void documentReset() override { LiveTool::documentReset(); if (!live_) ended(); }
    bool keepResult() const override { return true; }

private:
    // Só deslocamentos inteiros viram comando; girar ou redimensionar, não.
    QString describe() const {
        if (sessComplex_ || xf_.type() > QTransform::TxTranslate) return "!";
        const int dx = qRound(xf_.dx()), dy = qRound(xf_.dy());
        if (!dx && !dy) return {};
        if (!isPixels()) return QString("move-selection %1 %2").arg(dx).arg(dy);
        if (sessArmed_) return QString("%1 %2 %3").arg(sessCopy_ ? "paste-again" : "paste-offset").arg(dx).arg(dy);
        return QString("move-pixels %1 %2%3").arg(dx).arg(dy).arg(sessCopy_ ? " copy=true" : "");
    }
    QString line_;
    bool sessArmed_ = false, sessCopy_ = false, sessComplex_ = false;
    QRect box() const { return (live_ || armed_ || dragging_) ? baseSel_.bounds : doc()->s.sel.bounds; }
    QPointF mapView(QPointF p) const { return c->toView(live_ || armed_ || dragging_ ? xf_.map(p) : p); }
    QVector<QPointF> handles() const {
        const QRectF r(box());
        const QPointF m = r.center();
        return {r.topLeft(), {m.x(), r.top()}, r.topRight(), {r.right(), m.y()},
                r.bottomRight(), {m.x(), r.bottom()}, r.bottomLeft(), {r.left(), m.y()}};
    }
    int hit(QPointF v) const {
        if (!doc() || (!live_ && !armed_ && !dragging_ && doc()->s.sel.isEmpty())) return -1;
        const auto h = handles();
        for (int i = 0; i < 8; ++i) if (near(mapView(h[i]), v)) return i;
        QPolygonF poly{mapView(h[0]), mapView(h[2]), mapView(h[4]), mapView(h[6])};
        if (!poly.containsPoint(v, Qt::WindingFill))
            for (int i = 0; i < 8; i += 2) if (near(mapView(h[i]), v, 26)) return 9; // perto do canto, por fora: gira
        return -1;
    }
    Selection baseSel_;
    QImage pixels_, armBase_;
    QTransform xf_, startXf_;
    QPointF start_, startView_;
    int handle_ = -1, hover_ = -1;
    bool dragging_ = false, moved_ = false, rotating_ = false, copy_ = false, armed_ = false;
    qint64 armKey_ = 0;
    QPointer<Document> armDoc_;
};

// ================================================================ balde e varinha
class FloodTool : public LiveTool {
public:
    using LiveTool::LiveTool;
    bool wand() const { return id == ToolId::MagicWand; }
    void press(const MouseEv &e) override {
        if (live_ && near(c->toView(st_.origin), e.view, 12)) { pushStep(); dragging_ = true; return; }
        finish();
        if (!doc()->rect().contains(e.px)) return;
        mode_ = opt().selMode;
        right_ = e.button == Qt::RightButton;
        if (wand()) {
            if (e.mods & Qt::ControlModifier) mode_ = right_ ? SelMode::Invert : SelMode::Add;
            else if (e.mods & Qt::AltModifier) mode_ = right_ ? SelMode::Intersect : SelMode::Subtract;
        }
        beginLive();
        baseSel_ = doc_->s.sel;
        st_ = {e.pos, (e.mods & Qt::ShiftModifier) ? opt().flood == 0 : opt().flood == 1};
        sampled_ = opt().sampling == 0 ? doc_->flattened(doc_->rect()) : base_;
        sampling_ = opt().sampling;
        render();
        emit pendingChanged();
    }
    void move(const MouseEv &e) override {
        if (!dragging_) return;
        const QRectF r(doc()->rect());
        st_.origin = QPointF(qBound(0., e.pos.x(), r.width() - .5), qBound(0., e.pos.y(), r.height() - .5));
        render();
    }
    void release(const MouseEv &) override { dragging_ = false; }
    void paintOverlay(QPainter &p) override { if (live_) drawMoveNub(p, c->toView(st_.origin)); }
protected:
    struct St { QPointF origin; bool global = false; } st_;
    std::any state() const override { return st_; }
    void setState(const std::any &s) override { st_ = std::any_cast<St>(s); }
    void ended() override { dragging_ = false; sampled_ = QImage(); }
    void render() override {
        if (sampling_ != opt().sampling) {
            sampling_ = opt().sampling;
            restore();
            doc_->touch(pendingTouch_);
            sampled_ = sampling_ == 0 ? doc_->flattened(doc_->rect()) : base_;
        }
        const QPoint o(int(st_.origin.x()), int(st_.origin.y()));
        QRect b;
        if (wand()) {
            const QImage m = floodMask(sampled_, o, opt().tolerance, st_.global, nullptr, &b);
            const Selection n = b.isEmpty() ? Selection() : Selection::fromMask(m.copy(b), b.topLeft());
            doc_->setSelection(baseSel_.combined(n, mode_, doc_->rect()));
        } else {
            const QImage m = floodMask(sampled_, o, opt().tolerance, st_.global, &baseSel_, &b);
            restore();
            paintMask(doc_->layer().img, base_, m, {}, b, baseSel_, colorSource(right_), opt().blend);
            rendered(b);
        }
        c->update();
    }
private:
    Selection baseSel_;
    QImage sampled_;
    SelMode mode_ = SelMode::Replace;
    int sampling_ = 1;
    bool right_ = false, dragging_ = false;
};

// ================================================================ gradiente
class GradientTool : public LiveTool {
public:
    using LiveTool::LiveTool;
    void press(const MouseEv &e) override {
        drag_ = 0;
        if (live_) {
            for (int i : {1, 2}) {
                if (!near(c->toView(i == 1 ? st_.a : st_.b), e.view)) continue;
                pushStep();
                if (e.button == Qt::RightButton) { st_.swap = !st_.swap; render(); return; }
                drag_ = i;
                return;
            }
            if (near(moveNub(), e.view, 12)) { pushStep(); drag_ = 3; last_ = e.pos; return; }
            finish();
        }
        start_ = e.pos;
        swap_ = e.button == Qt::RightButton;
        drag_ = 4;
    }
    void move(const MouseEv &e) override {
        const bool sh = e.mods & Qt::ShiftModifier;
        if (drag_ == 4) {
            if (std::hypot(e.pos.x() - start_.x(), e.pos.y() - start_.y()) * c->zoom() < 3) return;
            beginLive();
            st_ = {start_, e.pos, swap_};
            drag_ = 2;
            emit pendingChanged();
        }
        if (!live_) return;
        if (drag_ == 1) st_.a = sh ? snapAngle(st_.b, e.pos) : e.pos;
        else if (drag_ == 2) st_.b = sh ? snapAngle(st_.a, e.pos) : e.pos;
        else if (drag_ == 3) { st_.a += e.pos - last_; st_.b += e.pos - last_; last_ = e.pos; }
        else return;
        render();
    }
    void release(const MouseEv &) override { drag_ = 0; }
    void paintOverlay(QPainter &p) override {
        if (!live_) return;
        QPainterPath l(c->toView(st_.a));
        l.lineTo(c->toView(st_.b));
        dashedOutline(p, l);
        drawNub(p, c->toView(st_.a));
        drawNub(p, c->toView(st_.b));
        drawMoveNub(p, moveNub());
    }
    void connectColors() { connect(App::get(), &App::colorsChanged, this, [this] { if (live_) render(); }); }
protected:
    struct St { QPointF a, b; bool swap = false; } st_;
    std::any state() const override { return st_; }
    void setState(const std::any &s) override { st_ = std::any_cast<St>(s); }
    void render() override {
        const Selection &sel = doc_->s.sel;
        const QRect r = sel.isEmpty() ? doc_->rect() : sel.bounds & doc_->rect();
        restore();
        QRgb c0 = App::get()->primary, c1 = App::get()->secondary;
        if (st_.swap) std::swap(c0, c1);
        const ToolOptions o = opt();
        const QPointF a = st_.a, v = st_.b - st_.a;
        const double len2 = qMax(1e-9, v.x() * v.x() + v.y() * v.y()), len = std::sqrt(len2);
        const double ang = std::atan2(v.y(), v.x());
        QImage &dst = doc_->layer().img;
        uchar *bits = dst.bits();
        const qsizetype bpl = dst.bytesPerLine();
        parallelRows(r.top(), r.bottom() + 1, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                QRgb *d = reinterpret_cast<QRgb *>(bits + y * bpl);
                const QRgb *s = reinterpret_cast<const QRgb *>(base_.constScanLine(y));
                for (int x = r.left(); x <= r.right(); ++x) {
                    const int cov = sel.isEmpty() ? 255 : sel.at(x, y);
                    if (!cov) continue;
                    const double px = x + .5 - a.x(), py = y + .5 - a.y();
                    const double u = (px * v.x() + py * v.y()) / len2, w = (py * v.x() - px * v.y()) / len2;
                    double t = 0;
                    double turn = std::atan2(py, px) - ang;
                    switch (o.gradType) {
                    case 0: t = u; break;
                    case 1: t = std::fabs(u); break;
                    case 2: t = std::fabs(u) + std::fabs(w); break;
                    case 3: t = std::hypot(px, py) / len; break;
                    case 4: turn = std::remainder(turn, 2 * M_PI); t = std::fabs(turn) / M_PI; break;
                    case 5: case 6:
                        if (o.gradType == 6) turn = -turn;
                        turn /= 2 * M_PI;
                        t = std::hypot(px, py) / len - (turn - std::floor(turn));
                        t -= std::floor(t);
                        break;
                    }
                    if (o.gradRepeat == 1) t -= std::floor(t);
                    else if (o.gradRepeat == 2) t = std::fabs(std::remainder(t, 2.0));
                    t = qBound(0., t, 1.);
                    if (!o.aa) t = std::round(t * 255) / 255;
                    // Pontilhado leve evita faixas visíveis.
                    const uint h = (uint(x) * 73856093u ^ uint(y) * 19349663u) * 2654435761u;
                    const double n = o.aa ? (h >> 24) / 255.0 : 0.5;
                    if (o.gradAlpha) { // só altera a transparência
                        const double k = qAlpha(c0) + (qAlpha(c1) - qAlpha(c0)) * t;
                        const double k2 = qAlpha(c0) == qAlpha(c1) ? 255 * (1 - t) : k;
                        const int al = div255(qAlpha(s[x]) * clamp255(int(k2 + n)));
                        const QRgb q = al ? (s[x] & 0xFFFFFF) | uint(al) << 24 : kTransparent;
                        d[x] = lerpPixel(s[x], q, cov);
                        continue;
                    }
                    const double a0 = qAlpha(c0) * (1 - t), a1 = qAlpha(c1) * t, at = a0 + a1;
                    auto ch = [&](int p, int q) { return clamp255(int((at > 0 ? (p * a0 + q * a1) / at : p) + n)); };
                    const QRgb col = qRgba(ch(qRed(c0), qRed(c1)), ch(qGreen(c0), qGreen(c1)),
                                           ch(qBlue(c0), qBlue(c1)), clamp255(int(at + .5)));
                    d[x] = o.blend == kOverwrite ? lerpPixel(s[x], col, cov) : blendPixel(BlendMode(o.blend), s[x], col, cov);
                }
            }
        });
        rendered(r);
    }
private:
    QPointF moveNub() const { return c->toView((st_.a + st_.b) / 2) + QPointF(0, 24); }
    QPointF start_, last_;
    bool swap_ = false;
    int drag_ = 0;
};

// ================================================================ traços comuns
Qt::PenStyle dashStyle(int d) {
    static const Qt::PenStyle s[] = {Qt::SolidLine, Qt::DashLine, Qt::DotLine, Qt::DashDotLine, Qt::DashDotDotLine};
    return s[qBound(0, d, 4)];
}
// Desenha um caminho preenchido em uma máscara própria e o aplica à camada.
QRect paintPath(Document *d, const QImage &base, const QPainterPath &path, bool aa, const PaintSource &src, int blend) {
    const QRect r = path.boundingRect().toAlignedRect().adjusted(-2, -2, 2, 2) & d->rect();
    if (r.isEmpty()) return {};
    QImage m(r.size(), QImage::Format_Grayscale8);
    m.fill(0);
    QPainter p(&m);
    p.setRenderHint(QPainter::Antialiasing, aa);
    p.translate(-r.topLeft());
    p.fillPath(path, Qt::white);
    p.end();
    paintMask(d->layer().img, base, m, r.topLeft(), r, d->s.sel, src, blend);
    return r;
}

// ================================================================ linha/curva
class LineTool : public LiveTool {
public:
    using LiveTool::LiveTool;
    void press(const MouseEv &e) override {
        drag_ = -1;
        if (live_) {
            for (int i = 3; i >= 0; --i)
                if (near(c->toView(st_.p[i]), e.view)) { pushStep(); drag_ = i; return; }
            if (near(moveNub(), e.view, 12)) { pushStep(); drag_ = 4; last_ = e.pos; return; }
            finish();
        }
        start_ = e.pos;
        startRight_ = e.button == Qt::RightButton;
        drag_ = 5;
    }
    void move(const MouseEv &e) override {
        const bool sh = e.mods & Qt::ShiftModifier;
        if (drag_ == 5) {
            if (std::hypot(e.pos.x() - start_.x(), e.pos.y() - start_.y()) * c->zoom() < 2) return;
            beginLive();
            st_ = {};
            st_.right = startRight_;
            drag_ = 6;
            emit pendingChanged();
        }
        if (!live_) return;
        if (drag_ == 6) {
            const QPointF b = sh ? snapAngle(start_, e.pos) : e.pos;
            for (int i = 0; i < 4; ++i) st_.p[i] = start_ + (b - start_) * (i / 3.0);
        } else if (drag_ >= 0 && drag_ < 4) {
            st_.p[drag_] = sh ? snapAngle(st_.p[drag_ == 0 ? 1 : drag_ - 1], e.pos) : e.pos;
        } else if (drag_ == 4) {
            for (QPointF &p : st_.p) p += e.pos - last_;
            last_ = e.pos;
        } else return;
        render();
    }
    void release(const MouseEv &) override { drag_ = -1; c->update(); }
    void paintOverlay(QPainter &p) override {
        if (!live_ || drag_ == 6) return;
        for (const QPointF &q : st_.p) drawNub(p, c->toView(q));
        drawMoveNub(p, moveNub());
    }
protected:
    struct St { std::array<QPointF, 4> p; bool right = false; } st_;
    std::any state() const override { return st_; }
    void setState(const std::any &s) override { st_ = std::any_cast<St>(s); }
    void render() override {
        restore();
        const auto &q = st_.p;
        QPainterPath line(q[0]);
        if (opt().curve == 1) line.cubicTo(q[1], q[2], q[3]);
        else { // spline cardinal que passa pelos quatro pontos
            auto tan = [&](int i) { return (q[qMin(3, i + 1)] - q[qMax(0, i - 1)]) / (i == 0 || i == 3 ? 1.0 : 2.0); };
            for (int i = 0; i < 3; ++i) line.cubicTo(q[i] + tan(i) / 3, q[i + 1] - tan(i + 1) / 3, q[i + 1]);
        }
        const double w = opt().brushSize;
        QPainterPathStroker st;
        st.setWidth(w);
        st.setJoinStyle(Qt::RoundJoin);
        st.setCapStyle(Qt::FlatCap);
        if (opt().dash) st.setDashPattern(dashStyle(opt().dash));
        // As setas encurtam a linha para que a ponta fique no lugar certo.
        const double len = line.length(), head = qMax(8.0, w * 3.5);
        QPainterPath caps, body = line;
        auto cap = [&](int kind, bool atStart) {
            if (kind == 0 || len < 1e-6) return;
            const double t = atStart ? 0 : 1;
            const QPointF tip = line.pointAtPercent(t);
            if (kind == 3) { caps.addEllipse(tip, w / 2, w / 2); return; }
            const QPointF in = line.pointAtPercent(line.percentAtLength(atStart ? qMin(len, head) : qMax(0., len - head)));
            QPointF dir = tip - in;
            const double l = std::hypot(dir.x(), dir.y());
            if (l < 1e-6) return;
            dir /= l;
            const QPointF nrm(-dir.y(), dir.x());
            const QPointF b1 = tip - dir * head + nrm * head * .5, b2 = tip - dir * head - nrm * head * .5;
            QPainterPath a(b1);
            a.lineTo(tip);
            a.lineTo(b2);
            if (kind == 1) { QPainterPathStroker s2; s2.setWidth(w); s2.setJoinStyle(Qt::MiterJoin); s2.setCapStyle(Qt::FlatCap); caps.addPath(s2.createStroke(a)); }
            else { a.closeSubpath(); caps.addPath(a); }
        };
        cap(opt().startCap, true);
        cap(opt().endCap, false);
        const double cutA = opt().startCap == 2 ? head * .6 : opt().startCap == 1 ? w * .7 : 0;
        const double cutB = opt().endCap == 2 ? head * .6 : opt().endCap == 1 ? w * .7 : 0;
        if ((cutA > 0 || cutB > 0) && len > cutA + cutB) {
            body = QPainterPath(line.pointAtPercent(line.percentAtLength(cutA)));
            const int n = qBound(16, int(len / 2), 2000);
            for (int i = 1; i <= n; ++i)
                body.lineTo(line.pointAtPercent(line.percentAtLength(cutA + (len - cutA - cutB) * i / n)));
        }
        QPainterPath all = st.createStroke(body);
        all.setFillRule(Qt::WindingFill);
        all.addPath(caps);
        all.setFillRule(Qt::WindingFill);
        rendered(paintPath(doc_, base_, all, opt().aa, colorSource(st_.right), opt().blend));
        emit pendingChanged();
    }
private:
    QPointF moveNub() const {
        double x = -1e18, y = -1e18;
        for (const QPointF &p : st_.p) { x = qMax(x, p.x()); y = qMax(y, p.y()); }
        return c->toView(QPointF(x, y)) + QPointF(22, 22);
    }
    QPointF start_, last_;
    bool startRight_ = false;
    int drag_ = -1;
};

// ================================================================ formas
class ShapeTool : public LiveTool {
public:
    using LiveTool::LiveTool;
    QString commitName() const override { return shapeNames().value(opt().shape); }
    void press(const MouseEv &e) override {
        drag_ = -1;
        if (live_) {
            const auto h = handles();
            for (int i = 0; i < 8; ++i)
                if (near(view(h[i]), e.view)) { pushStep(); drag_ = i; from_ = st_; last_ = e.pos; return; }
            if (near(rotNub(), e.view)) { pushStep(); drag_ = 9; return; }
            if (near(moveNub(), e.view, 12) || view(st_.r).containsPoint(e.view, Qt::WindingFill)) {
                pushStep(); drag_ = 8; last_ = e.pos; return;
            }
            finish();
        }
        start_ = e.pos;
        startRight_ = e.button == Qt::RightButton;
        drag_ = 10;
    }
    void move(const MouseEv &e) override {
        const bool sh = e.mods & Qt::ShiftModifier;
        if (drag_ == 10) {
            if (std::hypot(e.pos.x() - start_.x(), e.pos.y() - start_.y()) * c->zoom() < 2) return;
            beginLive();
            st_ = {};
            st_.right = startRight_;
            drag_ = 11;
            emit pendingChanged();
        }
        if (!live_) return;
        const QPointF ctr = st_.r.center();
        if (drag_ == 11) {
            QPointF b = e.pos;
            if (sh) {
                const double s = qMax(std::fabs(b.x() - start_.x()), std::fabs(b.y() - start_.y()));
                b = start_ + QPointF(b.x() < start_.x() ? -s : s, b.y() < start_.y() ? -s : s);
            }
            st_.r = QRectF(start_, b).normalized();
        } else if (drag_ == 8) {
            st_.r.translate(e.pos - last_);
            last_ = e.pos;
        } else if (drag_ == 9) {
            double a = std::atan2(e.pos.y() - ctr.y(), e.pos.x() - ctr.x()) * 180 / M_PI + 90;
            if (sh) a = std::round(a / 15) * 15;
            st_.angle = a;
        } else if (drag_ >= 0 && drag_ < 8) {
            // Trabalha no referencial sem rotação, mantendo fixo o lado oposto.
            const QPointF oc = from_.r.center();
            const QTransform rot = rotationAbout(oc, from_.angle), inv = rotationAbout(oc, -from_.angle);
            const QPointF m = inv.map(e.pos) + (handlesOf(from_.r)[drag_] - inv.map(last_));
            QRectF r = from_.r;
            if (drag_ == 0 || drag_ == 6 || drag_ == 7) r.setLeft(m.x());
            if (drag_ >= 2 && drag_ <= 4) r.setRight(m.x());
            if (drag_ <= 2) r.setTop(m.y());
            if (drag_ >= 4 && drag_ <= 6) r.setBottom(m.y());
            if (sh && drag_ % 2 == 0 && from_.r.width() > 0 && from_.r.height() > 0) {
                const double k = qMax(std::fabs(r.width()) / from_.r.width(), std::fabs(r.height()) / from_.r.height());
                const double w = from_.r.width() * k, h = from_.r.height() * k;
                if (drag_ == 0 || drag_ == 6) r.setLeft(r.right() - w); else r.setRight(r.left() + w);
                if (drag_ == 0 || drag_ == 2) r.setTop(r.bottom() - h); else r.setBottom(r.top() + h);
            }
            r = r.normalized();
            const QPointF nc = rot.map(r.center());
            r.moveCenter(nc);
            st_.r = r;
        } else return;
        render();
    }
    void release(const MouseEv &) override { drag_ = -1; c->update(); }
    QCursor cursor() override { return drag_ == 8 ? QCursor(Qt::SizeAllCursor) : QCursor(Qt::CrossCursor); }
    void paintOverlay(QPainter &p) override {
        if (!live_ || drag_ == 11) return;
        QPainterPath o;
        o.addPolygon(view(st_.r));
        o.closeSubpath();
        dashedOutline(p, o);
        const QPointF top = view(handles()[1]);
        p.drawLine(top, rotNub());
        for (const QPointF &h : handles()) drawNub(p, view(h));
        drawNub(p, rotNub(), true);
        drawMoveNub(p, moveNub());
    }
    bool key(QKeyEvent *e) override {
        QPointF d;
        switch (e->key()) {
        case Qt::Key_Left: d = {-1, 0}; break;
        case Qt::Key_Right: d = {1, 0}; break;
        case Qt::Key_Up: d = {0, -1}; break;
        case Qt::Key_Down: d = {0, 1}; break;
        default: return Tool::key(e);
        }
        if (!live_) return false;
        pushStep();
        st_.r.translate(e->modifiers() & Qt::ControlModifier ? d * 10 : d);
        render();
        return true;
    }
protected:
    struct St { QRectF r; double angle = 0; bool right = false; } st_, from_;
    std::any state() const override { return st_; }
    void setState(const std::any &s) override { st_ = std::any_cast<St>(s); }
    void render() override {
        restore();
        const ToolOptions &o = opt();
        QPainterPath path = rotationAbout(st_.r.center(), st_.angle).map(shapePath(o.shape, st_.r, o.corner));
        PaintSource prim = colorSource(st_.right), sec = prim;
        std::swap(sec.fg, sec.bg);
        QRect dirty;
        if (o.drawType != 0) {
            const PaintSource &f = o.drawType == 2 ? sec : prim;
            dirty |= paintPath(doc_, base_, path, o.aa, f, o.blend);
        }
        if (o.drawType != 1) {
            QPainterPathStroker st;
            st.setWidth(o.brushSize);
            st.setJoinStyle(Qt::MiterJoin);
            st.setMiterLimit(4);
            if (o.dash) st.setDashPattern(dashStyle(o.dash));
            QPainterPath s = st.createStroke(path);
            s.setFillRule(Qt::WindingFill);
            // O contorno vai por cima do preenchimento já pintado.
            const QImage under = o.drawType == 2 ? doc_->layer().img : base_;
            dirty |= paintPath(doc_, under, s, o.aa, prim, o.blend);
        }
        rendered(dirty);
        emit pendingChanged();
    }
private:
    static QVector<QPointF> handlesOf(const QRectF &r) {
        const QPointF m = r.center();
        return {r.topLeft(), {m.x(), r.top()}, r.topRight(), {r.right(), m.y()},
                r.bottomRight(), {m.x(), r.bottom()}, r.bottomLeft(), {r.left(), m.y()}};
    }
    QVector<QPointF> handles() const { return handlesOf(st_.r); }
    QPointF view(QPointF p) const { return c->toView(rotationAbout(st_.r.center(), st_.angle).map(p)); }
    QPolygonF view(const QRectF &r) const { return {view(r.topLeft()), view(r.topRight()), view(r.bottomRight()), view(r.bottomLeft())}; }
    QPointF rotNub() const {
        const QPointF t = view(handles()[1]);
        const double a = (st_.angle - 90) * M_PI / 180;
        return t + QPointF(std::cos(a), std::sin(a)) * 26;
    }
    QPointF moveNub() const { return view(st_.r.bottomRight()) + QPointF(22, 22); }
    QPointF start_, last_;
    bool startRight_ = false;
    int drag_ = -1;
};

// ================================================================ texto
class TextTool : public LiveTool {
public:
    TextTool(Canvas *cv, ToolId i) : LiveTool(cv, i) {
        blink_.setInterval(530);
        connect(&blink_, &QTimer::timeout, this, [this] { caretOn_ = !caretOn_; c->update(); });
        connect(App::get(), &App::colorsChanged, this, [this] { if (live_) render(); });
    }
    QCursor cursor() override { return dragging_ ? Qt::SizeAllCursor : Qt::IBeamCursor; }
    bool wantsText() const override { return live_; }
    bool keepResult() const override { return !st_.text.isEmpty(); }
    void press(const MouseEv &e) override {
        if (live_) {
            if (near(moveNub(), e.view, 12)) { pushStep(); dragging_ = true; last_ = e.pos; return; }
            if (textRect().adjusted(-4, -4, 4, 4).contains(e.pos) && !st_.text.isEmpty()) {
                st_.cur = indexAt(e.pos);
                if (!(e.mods & Qt::ShiftModifier)) st_.anchor = st_.cur;
                selecting_ = true;
                wake();
                return;
            }
            finish();
        }
        beginLive();
        st_ = {};
        st_.pos = e.pos;
        st_.right = e.button == Qt::RightButton;
        typing_ = false;
        blink_.start();
        wake();
        c->setAttribute(Qt::WA_InputMethodEnabled, true);
        QGuiApplication::inputMethod()->update(Qt::ImQueryAll);
        emit pendingChanged();
    }
    void move(const MouseEv &e) override {
        if (dragging_) { st_.pos += e.pos - last_; last_ = e.pos; render(); }
        else if (selecting_) { st_.cur = indexAt(e.pos); wake(); }
    }
    void release(const MouseEv &) override { dragging_ = selecting_ = false; c->update(); }

    bool wantsKey(QKeyEvent *e) override {
        if (!live_) return false;
        const auto m = e->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
        if (!m) return !(e->key() >= Qt::Key_F1 && e->key() <= Qt::Key_F35);
        if (m == Qt::ControlModifier)
            for (int k : {Qt::Key_A, Qt::Key_C, Qt::Key_X, Qt::Key_V, Qt::Key_B, Qt::Key_I, Qt::Key_U, Qt::Key_Left,
                          Qt::Key_Right, Qt::Key_Home, Qt::Key_End, Qt::Key_Backspace, Qt::Key_Delete})
                if (e->key() == k) return true;
        return !e->text().isEmpty() && e->text()[0].isPrint(); // AltGr
    }
    bool key(QKeyEvent *e) override {
        if (!live_) return false;
        const bool ctrl = e->modifiers() & Qt::ControlModifier, shift = e->modifiers() & Qt::ShiftModifier;
        auto go = [&](int p) {
            st_.cur = qBound(0, p, int(st_.text.size()));
            if (!shift) st_.anchor = st_.cur;
            typing_ = false;
            wake();
        };
        auto word = [&](int dir) {
            int p = st_.cur;
            if (!ctrl) return p + dir;
            const auto sp = [&](int i) { return st_.text[i].isSpace(); };
            if (dir < 0) { while (p > 0 && sp(p - 1)) --p; while (p > 0 && !sp(p - 1)) --p; }
            else { while (p < st_.text.size() && !sp(p)) ++p; while (p < st_.text.size() && sp(p)) ++p; }
            return p;
        };
        switch (e->key()) {
        case Qt::Key_Escape: finish(); return true;
        case Qt::Key_Return: case Qt::Key_Enter: insert("\n"); return true;
        case Qt::Key_Backspace:
            if (st_.cur == st_.anchor) { if (!st_.cur) return true; st_.anchor = word(-1); }
            insert(QString());
            return true;
        case Qt::Key_Delete:
            if (st_.cur == st_.anchor) { if (st_.cur >= st_.text.size()) return true; st_.anchor = word(1); }
            insert(QString());
            return true;
        case Qt::Key_Left: go(word(-1)); return true;
        case Qt::Key_Right: go(word(1)); return true;
        case Qt::Key_Up: case Qt::Key_Down: {
            const QRectF cr = caret();
            go(indexAt(cr.center() + QPointF(0, (e->key() == Qt::Key_Up ? -1 : 1) * cr.height())));
            return true;
        }
        case Qt::Key_Home: go(ctrl ? 0 : int(st_.text.lastIndexOf('\n', st_.cur - 1 < 0 ? -int(st_.text.size()) - 1 : st_.cur - 1)) + 1); return true;
        case Qt::Key_End: {
            const int n = int(st_.text.indexOf('\n', st_.cur));
            go(ctrl || n < 0 ? int(st_.text.size()) : n);
            return true;
        }
        default: break;
        }
        if (ctrl && !(e->modifiers() & Qt::AltModifier)) {
            const int a = qMin(st_.cur, st_.anchor), n = std::abs(st_.cur - st_.anchor);
            switch (e->key()) {
            case Qt::Key_A: st_.anchor = 0; st_.cur = int(st_.text.size()); wake(); return true;
            case Qt::Key_C: if (n) QApplication::clipboard()->setText(st_.text.mid(a, n)); return true;
            case Qt::Key_X: if (n) { QApplication::clipboard()->setText(st_.text.mid(a, n)); insert(QString()); } return true;
            case Qt::Key_V: { typing_ = false; QString t = QApplication::clipboard()->text(); t.replace("\r\n", "\n").replace('\r', '\n'); if (!t.isEmpty()) insert(t); return true; }
            case Qt::Key_B: opt().bold = !opt().bold; App::get()->notifyOptions(); return true;
            case Qt::Key_I: opt().italic = !opt().italic; App::get()->notifyOptions(); return true;
            case Qt::Key_U: opt().underline = !opt().underline; App::get()->notifyOptions(); return true;
            default: return false;
            }
        }
        const QString t = e->text();
        if (!t.isEmpty() && (t[0].isPrint() || t[0] == '\t')) { insert(t == "\t" ? QString("    ") : t); return true; }
        return false;
    }
    void inputMethod(QInputMethodEvent *e) override { // acentos e teclas mortas
        if (live_ && !e->commitString().isEmpty()) insert(e->commitString());
    }
    QRect caretRect() const override { return live_ ? c->toView(caret()).toAlignedRect() : QRect(); }
    void paintOverlay(QPainter &p) override {
        if (!live_) return;
        const int a = qMin(st_.cur, st_.anchor), b = qMax(st_.cur, st_.anchor);
        if (a != b) {
            int off = 0, ln = 0;
            for (const QString &l : st_.text.split('\n')) {
                const int s = qMax(a, off), t = qMin(b, off + int(l.size()));
                if (s <= t && a <= off + l.size() && b >= off) {
                    const QFontMetricsF fm(font());
                    const double x0 = lineX(l) + fm.horizontalAdvance(l.left(s - off));
                    double x1 = lineX(l) + fm.horizontalAdvance(l.left(t - off));
                    if (b > off + l.size()) x1 += fm.averageCharWidth() / 2;
                    p.fillRect(c->toView(QRectF(x0, st_.pos.y() + (ln - .5) * fm.lineSpacing(), x1 - x0, fm.lineSpacing())), QColor(0, 120, 215, 90));
                }
                off += int(l.size()) + 1;
                ++ln;
            }
        }
        if (caretOn_) {
            const QRectF r = c->toView(caret());
            p.setRenderHint(QPainter::Antialiasing, false);
            p.setPen(QPen(Qt::white, 3));
            p.drawLine(r.topLeft(), r.bottomLeft());
            p.setPen(QPen(Qt::black, 1));
            p.drawLine(r.topLeft(), r.bottomLeft());
        }
        drawMoveNub(p, moveNub());
    }
protected:
    struct St { QString text; int cur = 0, anchor = 0; QPointF pos; bool right = false; } st_;
    std::any state() const override { return st_; }
    void setState(const std::any &s) override { st_ = std::any_cast<St>(s); typing_ = false; }
    void ended() override { blink_.stop(); dragging_ = selecting_ = false; st_ = {}; }
    void render() override {
        restore();
        const QFont f = font();
        const QFontMetricsF fm(f);
        QRect r = textRect().adjusted(-fm.height(), -fm.height() / 2, fm.height(), fm.height() / 2).toAlignedRect() & doc_->rect();
        if (!st_.text.isEmpty() && !r.isEmpty()) {
            QImage m(r.size(), QImage::Format_Grayscale8);
            m.fill(0);
            m.setDotsPerMeterX(qRound(96 / 0.0254));
            m.setDotsPerMeterY(qRound(96 / 0.0254));
            QPainter p(&m);
            p.setRenderHint(QPainter::TextAntialiasing, opt().textAA != 2);
            p.setFont(f);
            p.setPen(Qt::white);
            int i = 0;
            for (const QString &l : st_.text.split('\n')) {
                p.drawText(QPointF(lineX(l) - r.x(), baseline(i, fm) - r.y()), l);
                ++i;
            }
            p.end();
            if (opt().textAA == 2) // sem suavização
                for (int y = 0; y < m.height(); ++y) {
                    uchar *q = m.scanLine(y);
                    for (int x = 0; x < m.width(); ++x) q[x] = q[x] >= 128 ? 255 : 0;
                }
            paintMask(doc_->layer().img, base_, m, r.topLeft(), r, doc_->s.sel, colorSource(st_.right), opt().blend);
        } else r = QRect();
        rendered(r);
        wake();
    }
private:
    QFont font() const {
        const ToolOptions &o = opt();
        QFont f(o.font);
        f.setPixelSize(qMax(1, qRound(o.fontSize * 96 / 72)));
        f.setBold(o.bold);
        f.setItalic(o.italic);
        f.setUnderline(o.underline);
        f.setStrikeOut(o.strike);
        f.setHintingPreference(o.textAA == 0 ? QFont::PreferNoHinting : QFont::PreferFullHinting);
        f.setStyleStrategy(o.textAA == 2 ? QFont::NoAntialias : QFont::PreferAntialias);
        return f;
    }
    // A posição clicada é o meio vertical da primeira linha.
    double baseline(int ln, const QFontMetricsF &fm) const {
        return std::round(st_.pos.y() + (ln - .5) * fm.lineSpacing() + (fm.lineSpacing() - fm.height()) / 2 + fm.ascent());
    }
    double lineX(const QString &l) const {
        const double w = QFontMetricsF(font()).horizontalAdvance(l);
        return std::round(st_.pos.x() - (opt().align == 1 ? w / 2 : opt().align == 2 ? w : 0));
    }
    QRectF textRect() const {
        const QFontMetricsF fm(font());
        QRectF r;
        int i = 0;
        for (const QString &l : st_.text.split('\n'))
            r |= QRectF(lineX(l), st_.pos.y() + (i++ - .5) * fm.lineSpacing(), qMax(1.0, fm.horizontalAdvance(l)), fm.lineSpacing());
        return r;
    }
    QRectF caret() const {
        const QFontMetricsF fm(font());
        const QString before = st_.text.left(st_.cur);
        const int ln = int(before.count('\n'));
        const QString l = st_.text.split('\n').value(ln);
        const int col = st_.cur - int(before.lastIndexOf('\n')) - 1;
        return QRectF(lineX(l) + fm.horizontalAdvance(l.left(col)), st_.pos.y() + (ln - .5) * fm.lineSpacing(), 1, fm.lineSpacing());
    }
    int indexAt(QPointF p) const {
        const QFontMetricsF fm(font());
        const QStringList ls = st_.text.split('\n');
        const int ln = qBound(0, int(std::floor((p.y() - st_.pos.y()) / fm.lineSpacing() + .5)), int(ls.size()) - 1);
        int off = 0;
        for (int i = 0; i < ln; ++i) off += int(ls[i].size()) + 1;
        const double x = p.x() - lineX(ls[ln]);
        int best = 0;
        double bd = 1e18;
        for (int k = 0; k <= ls[ln].size(); ++k) {
            const double dd = std::fabs(fm.horizontalAdvance(ls[ln].left(k)) - x);
            if (dd < bd) { bd = dd; best = k; }
        }
        return off + best;
    }
    QPointF moveNub() const { return c->toView(textRect().bottomRight()) + QPointF(16, 16); }
    void insert(const QString &t) {
        // Letras seguidas formam um só passo de desfazer.
        const bool simple = t.size() == 1 && !t[0].isSpace();
        if (!(typing_ && simple)) pushStep();
        typing_ = simple;
        redo_.clear();
        const int a = qMin(st_.cur, st_.anchor), n = std::abs(st_.cur - st_.anchor);
        st_.text.replace(a, n, t);
        st_.cur = st_.anchor = a + int(t.size());
        render();
        emit pendingChanged();
    }
    void wake() {
        caretOn_ = true;
        if (live_) blink_.start();
        c->update();
        QGuiApplication::inputMethod()->update(Qt::ImCursorRectangle);
    }
    QTimer blink_;
    bool caretOn_ = true, dragging_ = false, selecting_ = false, typing_ = false;
    QPointF last_;
};

// ================================================================ utilitários
class PickerTool : public Tool {
public:
    using Tool::Tool;
    void press(const MouseEv &e) override { pick(e); }
    void move(const MouseEv &e) override { pick(e); }
    void release(const MouseEv &) override {
        if (opt().pickAfter == 1) emit requestTool(-1);
        else if (opt().pickAfter == 2) emit requestTool(int(ToolId::Pencil));
    }
private:
    void pick(const MouseEv &e) {
        Document *d = doc();
        if (!d->rect().contains(e.px)) return;
        static const int sizes[] = {1, 3, 5, 11, 31, 51};
        const int n = sizes[qBound(0, opt().pickSize, 5)];
        const QRect r = QRect(e.px - QPoint(n / 2, n / 2), QSize(n, n)) & d->rect();
        const QImage img = opt().sampling == 0 ? d->flattened(r) : d->layer().img.copy(r);
        double s[4] = {0, 0, 0, 0};
        for (int y = 0; y < img.height(); ++y)
            for (int x = 0; x < img.width(); ++x) {
                const QRgb p = img.pixel(x, y);
                const int a = qAlpha(p);
                s[0] += qRed(p) * a; s[1] += qGreen(p) * a; s[2] += qBlue(p) * a; s[3] += a;
            }
        const double cnt = double(img.width()) * img.height();
        const QRgb col = s[3] > 0 ? qRgba(qRound(s[0] / s[3]), qRound(s[1] / s[3]), qRound(s[2] / s[3]), qRound(s[3] / cnt)) : kTransparent;
        App::get()->setColor(e.button != Qt::RightButton, col);
    }
};

class ZoomTool : public Tool {
public:
    using Tool::Tool;
    void press(const MouseEv &e) override { a_ = b_ = e.view; down_ = true; }
    void move(const MouseEv &e) override { if (down_ && e.button == Qt::LeftButton) { b_ = e.view; c->update(); } }
    void release(const MouseEv &e) override {
        down_ = false;
        const QRectF r = QRectF(a_, b_).normalized();
        if (r.width() > 8 && r.height() > 8) c->zoomToRect(QRectF(c->toDoc(r.topLeft()), c->toDoc(r.bottomRight())));
        else if (e.button == Qt::RightButton) c->zoomOut(e.view);
        else c->zoomIn(e.view);
        c->update();
    }
    void paintOverlay(QPainter &p) override {
        if (!down_ || a_ == b_) return;
        QPainterPath r;
        r.addRect(QRectF(a_, b_).normalized());
        dashedOutline(p, r);
    }
private:
    QPointF a_, b_;
    bool down_ = false;
};

class PanTool : public Tool {
public:
    using Tool::Tool;
    void press(const MouseEv &e) override { last_ = e.view; down_ = true; }
    void move(const MouseEv &e) override { c->panBy(e.view - last_); last_ = e.view; }
    void release(const MouseEv &) override { down_ = false; }
    QCursor cursor() override { return down_ ? Qt::ClosedHandCursor : Qt::OpenHandCursor; }
private:
    QPointF last_;
    bool down_ = false;
};
} // namespace

// ================================================================ criação
QVector<Tool *> createTools(Canvas *c) {
    QVector<Tool *> v;
    for (int i = 0; i < int(ToolId::Count); ++i) {
        const ToolId id = ToolId(i);
        Tool *t = nullptr;
        switch (id) {
        case ToolId::RectSelect: case ToolId::Lasso: case ToolId::EllipseSelect: t = new SelectTool(c, id); break;
        case ToolId::MovePixels: case ToolId::MoveSelection: t = new MoveTool(c, id); break;
        case ToolId::Zoom: t = new ZoomTool(c, id); break;
        case ToolId::Pan: t = new PanTool(c, id); break;
        case ToolId::MagicWand: case ToolId::PaintBucket: t = new FloodTool(c, id); break;
        case ToolId::Gradient: { auto *g = new GradientTool(c, id); g->connectColors(); t = g; break; }
        case ToolId::ColorPicker: t = new PickerTool(c, id); break;
        case ToolId::Text: t = new TextTool(c, id); break;
        case ToolId::LineCurve: t = new LineTool(c, id); break;
        case ToolId::Shapes: t = new ShapeTool(c, id); break;
        default: t = new StrokeTool(c, id); break;
        }
        QObject::connect(App::get(), &App::optionsChanged, t, [t] { t->optionsChanged(); });
        if (id == ToolId::PaintBucket || id == ToolId::LineCurve || id == ToolId::Shapes)
            QObject::connect(App::get(), &App::colorsChanged, t, [t] { t->optionsChanged(); });
        v << t;
    }
    return v;
}

void beginPaste(Tool *tool, const QImage &img, const Selection &sel, QPoint at, const QString &name,
                const std::function<void()> &prepare) {
    auto *mt = dynamic_cast<MoveTool *>(tool);
    if (!mt) return;
    Canvas *cv = qobject_cast<Canvas *>(tool->parent());
    Document *d = cv->doc();
    d->begin();
    if (prepare) prepare(); // pode aumentar a tela ou criar uma camada
    const QImage base = d->layer().img;
    blendImage(d->layer().img, img, at);
    Selection s = sel.isEmpty() ? Selection() : sel.translated(at - sel.bounds.topLeft());
    if (s.isEmpty()) {
        QPainterPath p;
        p.addRect(QRect(at, img.size()));
        s = Selection::fromPath(p, false);
    }
    d->touchAll();
    d->setSelection(s);
    d->commit(name, "paste");
    mt->armPaste(base, img, s);
}

// ================================================================ formas
const QStringList &dashNames() {
    static const QStringList l{"Solid", "Dash", "Dot", "Dash Dot", "Dash Dot Dot"};
    return l;
}
const QStringList &capNames() {
    static const QStringList l{"Flat", "Arrow", "Filled Arrow", "Rounded"};
    return l;
}
QStringList shapeNames() {
    return {"Rectangle", "Rounded Rectangle", "Ellipse", "Diamond", "Trapezoid", "Parallelogram", "Triangle",
            "Right Triangle", "Pentagon", "Hexagon", "Octagon", "Three-Point Star", "Four-Point Star", "Five-Point Star", "Six-Point Star",
            "Right Arrow", "Left Arrow", "Up Arrow", "Down Arrow", "Double Arrow",
            "Rectangular Callout", "Elliptical Callout", "Cloud", "Lightning", "Check Mark", "Multiply", "Plus", "Gear", "Heart"};
}

QPainterPath shapePath(int shape, const QRectF &r, double corner) {
    QPainterPath p;
    const double x = r.x(), y = r.y(), w = r.width(), h = r.height();
    auto poly = [&](std::initializer_list<QPointF> pts) { // coordenadas de 0 a 1
        bool first = true;
        for (const QPointF &q : pts) {
            const QPointF m(x + q.x() * w, y + q.y() * h);
            if (first) p.moveTo(m); else p.lineTo(m);
            first = false;
        }
        p.closeSubpath();
    };
    // Polígono radial ajustado para ocupar todo o retângulo.
    auto radial = [&](int n, double inner, double startDeg) {
        QPolygonF q;
        const int total = inner > 0 ? n * 2 : n;
        for (int i = 0; i < total; ++i) {
            const double a = (startDeg + 360.0 * i / total) * M_PI / 180, rr = inner > 0 && i % 2 ? inner : 1;
            q << QPointF(std::cos(a) * rr, std::sin(a) * rr);
        }
        const QRectF b = q.boundingRect();
        for (int i = 0; i < q.size(); ++i) {
            const QPointF m(x + (q[i].x() - b.x()) / b.width() * w, y + (q[i].y() - b.y()) / b.height() * h);
            if (i) p.lineTo(m); else p.moveTo(m);
        }
        p.closeSubpath();
    };
    switch (shape) {
    default:
    case 0: p.addRect(r); break;
    case 1: { const double c = qMin(corner, qMin(w, h) / 2); p.addRoundedRect(r, c, c); break; }
    case 2: p.addEllipse(r); break;
    case 3: poly({{.5, 0}, {1, .5}, {.5, 1}, {0, .5}}); break;
    case 4: poly({{.25, 0}, {.75, 0}, {1, 1}, {0, 1}}); break;
    case 5: poly({{.25, 0}, {1, 0}, {.75, 1}, {0, 1}}); break;
    case 6: poly({{.5, 0}, {1, 1}, {0, 1}}); break;
    case 7: poly({{0, 0}, {1, 1}, {0, 1}}); break;
    case 8: radial(5, 0, -90); break;
    case 9: radial(6, 0, 0); break;
    case 10: radial(8, 0, 22.5); break;
    case 11: radial(3, .25, -90); break;
    case 12: radial(4, .4, -90); break;
    case 13: radial(5, .382, -90); break;
    case 14: radial(6, .577, -90); break;
    case 15: poly({{0, .25}, {.5, .25}, {.5, 0}, {1, .5}, {.5, 1}, {.5, .75}, {0, .75}}); break;
    case 16: poly({{1, .25}, {.5, .25}, {.5, 0}, {0, .5}, {.5, 1}, {.5, .75}, {1, .75}}); break;
    case 17: poly({{.25, 1}, {.25, .5}, {0, .5}, {.5, 0}, {1, .5}, {.75, .5}, {.75, 1}}); break;
    case 18: poly({{.25, 0}, {.25, .5}, {0, .5}, {.5, 1}, {1, .5}, {.75, .5}, {.75, 0}}); break;
    case 19: poly({{0, .5}, {.25, 0}, {.25, .25}, {.75, .25}, {.75, 0}, {1, .5}, {.75, 1}, {.75, .75}, {.25, .75}, {.25, 1}}); break;
    case 20: poly({{0, 0}, {1, 0}, {1, .75}, {.45, .75}, {.2, 1}, {.22, .75}, {0, .75}}); break;
    case 21: {
        const QRectF e(x, y, w, h * .8);
        QPainterPath a, t;
        a.addEllipse(e);
        t.moveTo(x + w * .2, y + h * .6); t.lineTo(x + w * .12, y + h); t.lineTo(x + w * .48, y + h * .7);
        t.closeSubpath();
        p = a.united(t);
        break;
    }
    case 22: {
        static const double c[][3] = {{.25, .55, .25}, {.4, .32, .25}, {.65, .3, .22}, {.78, .55, .22}, {.6, .68, .25}, {.38, .72, .22}};
        for (const auto &k : c) {
            QPainterPath e;
            e.addEllipse(QPointF(x + k[0] * w, y + k[1] * h), k[2] * w, k[2] * h);
            p = p.united(e);
        }
        p = p.simplified();
        const QRectF b = p.boundingRect();
        QTransform t;
        t.translate(x, y);
        t.scale(w / qMax(1e-6, b.width()), h / qMax(1e-6, b.height()));
        t.translate(-b.x(), -b.y());
        p = t.map(p);
        break;
    }
    case 23: poly({{.38, 0}, {.58, .3}, {.5, .34}, {.75, .58}, {.67, .62}, {1, 1}, {.46, .7}, {.55, .65}, {.22, .46}, {.33, .39}, {0, .18}}); break;
    case 24: poly({{0, .55}, {.14, .4}, {.36, .65}, {.86, .08}, {1, .22}, {.37, .92}}); break;
    case 25: poly({{.2, 0}, {.5, .3}, {.8, 0}, {1, .2}, {.7, .5}, {1, .8}, {.8, 1}, {.5, .7}, {.2, 1}, {0, .8}, {.3, .5}, {0, .2}}); break;
    case 26: poly({{.35, 0}, {.65, 0}, {.65, .35}, {1, .35}, {1, .65}, {.65, .65}, {.65, 1}, {.35, 1}, {.35, .65}, {0, .65}, {0, .35}, {.35, .35}}); break;
    case 27: {
        QPolygonF q;
        for (int i = 0; i < 8; ++i)
            for (auto [off, rr] : {std::pair{-16.0, .76}, {-10.0, 1.0}, {10.0, 1.0}, {16.0, .76}}) {
                const double a = (45.0 * i + off) * M_PI / 180;
                q << QPointF(x + w / 2 + std::cos(a) * rr * w / 2, y + h / 2 + std::sin(a) * rr * h / 2);
            }
        p.addPolygon(q);
        p.closeSubpath();
        p.addEllipse(QPointF(x + w / 2, y + h / 2), w * .16, h * .16);
        break;
    }
    case 28:
        p.moveTo(x + w / 2, y + h);
        p.cubicTo(x - w * .35, y + h * .45, x + w * .1, y - h * .3, x + w / 2, y + h * .25);
        p.cubicTo(x + w * .9, y - h * .3, x + w * 1.35, y + h * .45, x + w / 2, y + h);
        p.closeSubpath();
        break;
    }
    return p;
}
