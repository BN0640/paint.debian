#include "core.h"

// ================================================================ utilidades
void parallelRows(int y0, int y1, const std::function<void(int, int)> &fn) {
    const int n = y1 - y0;
    if (n <= 0) return;
    const int threads = qMax(1, QThread::idealThreadCount());
    if (n < 32 || threads == 1) { fn(y0, y1); return; }
    const int chunks = qMin(n / 8, threads * 3);
    QVector<QPair<int, int>> parts;
    for (int i = 0; i < chunks; ++i) {
        int a = y0 + int(qint64(n) * i / chunks), b = y0 + int(qint64(n) * (i + 1) / chunks);
        if (b > a) parts.append({a, b});
    }
    QtConcurrent::blockingMap(parts, [&](const QPair<int, int> &p) { fn(p.first, p.second); });
}

QImage newImage(QSize size, QRgb fill) {
    QImage img(size, QImage::Format_ARGB32);
    img.fill(fill);
    return img;
}

QImage toArgb(const QImage &img) {
    QImage r = img.convertToFormat(QImage::Format_ARGB32);
    r.setDevicePixelRatio(1);
    r.setOffset({});
    return r;
}

// ================================================================ mesclagem
QString blendModeName(BlendMode m) {
    static const char *n[] = {"Normal", "Multiply", "Additive", "Color Burn", "Color Dodge",
                              "Reflect", "Glow", "Overlay", "Difference", "Negation",
                              "Lighten", "Darken", "Screen", "Xor"};
    return n[int(m)];
}

namespace {
template <BlendMode M> inline int bf(int a, int b) {
    if constexpr (M == BlendMode::Normal) return b;
    else if constexpr (M == BlendMode::Multiply) return div255(a * b);
    else if constexpr (M == BlendMode::Additive) return qMin(255, a + b);
    else if constexpr (M == BlendMode::ColorBurn) return b == 0 ? 0 : 255 - qMin(255, (255 - a) * 255 / b);
    else if constexpr (M == BlendMode::ColorDodge) return b == 255 ? 255 : qMin(255, a * 255 / (255 - b));
    else if constexpr (M == BlendMode::Reflect) return b == 255 ? 255 : qMin(255, a * a / (255 - b));
    else if constexpr (M == BlendMode::Glow) return a == 255 ? 255 : qMin(255, b * b / (255 - a));
    else if constexpr (M == BlendMode::Overlay)
        return a < 128 ? div255(2 * a * b) : 255 - div255(2 * (255 - a) * (255 - b));
    else if constexpr (M == BlendMode::Difference) return qAbs(a - b);
    else if constexpr (M == BlendMode::Negation) return 255 - qAbs(255 - a - b);
    else if constexpr (M == BlendMode::Lighten) return qMax(a, b);
    else if constexpr (M == BlendMode::Darken) return qMin(a, b);
    else if constexpr (M == BlendMode::Screen) return a + b - div255(a * b);
    else return a ^ b;
}

template <BlendMode M> inline QRgb px(QRgb lo, QRgb hi, int op) {
    const int b = div255(qAlpha(hi) * op);
    if (b == 0) return lo;
    const int a = qAlpha(lo);
    if (a == 0) return (hi & 0xFFFFFF) | (uint(b) << 24);
    if (M == BlendMode::Normal && b == 255) return hi | 0xFF000000;
    // Pesos: só de baixo, só de cima e sobreposição (escala de 255²).
    const int wa = a * (255 - b), wb = b * (255 - a), wo = a * b;
    const int tot = wa + wb + wo;
    auto ch = [&](int A, int B) { return clamp255((A * wa + B * wb + bf<M>(A, B) * wo + tot / 2) / tot); };
    return qRgba(ch(qRed(lo), qRed(hi)), ch(qGreen(lo), qGreen(hi)), ch(qBlue(lo), qBlue(hi)),
                 clamp255((tot + 127) / 255));
}
template <BlendMode M> void rowT(QRgb *d, const QRgb *s, int n, int op) {
    for (int i = 0; i < n; ++i) d[i] = px<M>(d[i], s[i], op);
}
using RowFn = void (*)(QRgb *, const QRgb *, int, int);
using PxFn = QRgb (*)(QRgb, QRgb, int);
template <int... I> constexpr std::array<RowFn, sizeof...(I)> rows(std::integer_sequence<int, I...>) {
    return {rowT<BlendMode(I)>...};
}
template <int... I> constexpr std::array<PxFn, sizeof...(I)> pxs(std::integer_sequence<int, I...>) {
    return {px<BlendMode(I)>...};
}
constexpr auto kRows = rows(std::make_integer_sequence<int, int(BlendMode::Count)>{});
constexpr auto kPx = pxs(std::make_integer_sequence<int, int(BlendMode::Count)>{});
} // namespace

QRgb blendPixel(BlendMode m, QRgb lo, QRgb hi, int op) { return kPx[int(m)](lo, hi, op); }
void blendRow(BlendMode m, QRgb *d, const QRgb *s, int n, int op) { kRows[int(m)](d, s, n, op); }

QRgb lerpPixel(QRgb a, QRgb b, int t) {
    if (t <= 0) return a;
    if (t >= 255) return b;
    const int wa = qAlpha(a) * (255 - t), wb = qAlpha(b) * t, tot = wa + wb;
    if (tot == 0) return kTransparent;
    auto ch = [&](int A, int B) { return (A * wa + B * wb + tot / 2) / tot; };
    return qRgba(ch(qRed(a), qRed(b)), ch(qGreen(a), qGreen(b)), ch(qBlue(a), qBlue(b)), div255(tot));
}

void blendImage(QImage &dst, const QImage &src, QPoint at, BlendMode m, int opacity) {
    const QRect r = QRect(at, src.size()) & dst.rect();
    if (r.isEmpty()) return;
    uchar *bits = dst.bits();
    const qsizetype bpl = dst.bytesPerLine();
    parallelRows(r.top(), r.bottom() + 1, [&](int a, int b) {
        for (int y = a; y < b; ++y)
            blendRow(m, reinterpret_cast<QRgb *>(bits + y * bpl) + r.x(),
                     reinterpret_cast<const QRgb *>(src.constScanLine(y - at.y())) + (r.x() - at.x()),
                     r.width(), opacity);
    });
}

// ================================================================ seleção
Selection Selection::fromPath(const QPainterPath &path, bool aa, const QRect &clip) {
    Selection s;
    QRect r = path.boundingRect().toAlignedRect().adjusted(-1, -1, 1, 1);
    if (!clip.isNull()) r &= clip;
    if (r.isEmpty() || path.isEmpty()) return s;
    QImage m(r.size(), QImage::Format_Grayscale8);
    m.fill(0);
    QPainter p(&m);
    p.setRenderHint(QPainter::Antialiasing, aa);
    p.translate(-r.topLeft());
    p.fillPath(path, Qt::white);
    p.end();
    s = fromMask(m, r.topLeft());
    // O contorno exato só vale se nada foi recortado.
    const QRectF pb = path.boundingRect();
    if (clip.isNull() || QRectF(clip).adjusted(-.01, -.01, .01, .01).contains(pb)) s.vec = path;
    else { QPainterPath c; c.addRect(clip); if (path.elementCount() < 4000) s.vec = path.intersected(c); }
    return s;
}

Selection Selection::fromMask(const QImage &gray, QPoint origin) {
    Selection s;
    int x0 = gray.width(), x1 = -1, y0 = -1, y1 = -1;
    for (int y = 0; y < gray.height(); ++y) {
        const uchar *l = gray.constScanLine(y);
        int a = 0, b = gray.width() - 1;
        while (a <= b && !l[a]) ++a;
        if (a > b) continue;
        while (!l[b]) --b;
        x0 = qMin(x0, a); x1 = qMax(x1, b);
        if (y0 < 0) y0 = y;
        y1 = y;
    }
    if (x1 < 0) return s;
    const QRect r(QPoint(x0, y0), QPoint(x1, y1));
    s.mask = r == gray.rect() ? gray : gray.copy(r);
    s.bounds = r.translated(origin);
    return s;
}

Selection Selection::combined(const Selection &o, SelMode mode, const QRect &clip) const {
    if (mode == SelMode::Replace) return o.clipped(clip);
    if (isEmpty()) return (mode == SelMode::Add || mode == SelMode::Invert) ? o.clipped(clip) : Selection();
    const QRect r = (mode == SelMode::Subtract ? bounds
                     : mode == SelMode::Intersect ? (bounds & o.bounds) : (bounds | o.bounds)) & clip;
    if (r.isEmpty()) return {};
    QImage m(r.size(), QImage::Format_Grayscale8);
    for (int y = r.top(); y <= r.bottom(); ++y) {
        uchar *l = m.scanLine(y - r.top());
        for (int x = r.left(); x <= r.right(); ++x) {
            const int a = at(x, y), b = o.at(x, y);
            int v = 0;
            switch (mode) {
            case SelMode::Add: v = a + b - div255(a * b); break;
            case SelMode::Subtract: v = div255(a * (255 - b)); break;
            case SelMode::Intersect: v = div255(a * b); break;
            case SelMode::Invert: v = a + b - 2 * div255(a * b); break;
            default: break;
            }
            l[x - r.left()] = uchar(clamp255(v));
        }
    }
    return fromMask(m, r.topLeft());
}

Selection Selection::clipped(const QRect &clip) const {
    if (isEmpty() || clip.contains(bounds)) return *this;
    const QRect r = bounds & clip;
    if (r.isEmpty()) return {};
    return fromMask(mask.copy(r.translated(-bounds.topLeft())), r.topLeft());
}

Selection Selection::translated(QPoint d) const {
    Selection s = *this;
    s.bounds.translate(d);
    s.vec.translate(d);
    s.tracedKey_ = 0;
    return s;
}

Selection Selection::transformed(const QTransform &t, bool aa) const {
    if (isEmpty()) return *this;
    if (t.type() <= QTransform::TxTranslate && t.dx() == std::floor(t.dx()) && t.dy() == std::floor(t.dy()))
        return translated(QPoint(int(t.dx()), int(t.dy())));
    return fromPath(t.map(outline()), aa);
}

const QPainterPath &Selection::outline() const {
    if (!vec.isEmpty()) return vec;
    if (tracedKey_ != mask.cacheKey()) {
        traced_ = isEmpty() ? QPainterPath() : traceMask(mask, bounds.topLeft());
        tracedKey_ = mask.cacheKey();
    }
    return traced_;
}

// Percorre as bordas entre pixels dentro/fora, mantendo o interior à direita.
QPainterPath traceMask(const QImage &mask, QPoint org) {
    const int w = mask.width(), h = mask.height(), W = w + 1;
    auto in = [&](int x, int y) {
        return x >= 0 && y >= 0 && x < w && y < h && mask.constScanLine(y)[x] >= 128;
    };
    enum { R = 1, D = 2, L = 4, U = 8 };
    std::vector<uchar> e(size_t(W) * (h + 1), 0);
    for (int y = 0; y < h; ++y) {
        const uchar *l = mask.constScanLine(y);
        for (int x = 0; x < w; ++x) {
            if (l[x] < 128) continue;
            if (!in(x, y - 1)) e[size_t(y) * W + x] |= R;
            if (!in(x + 1, y)) e[size_t(y) * W + x + 1] |= D;
            if (!in(x, y + 1)) e[size_t(y + 1) * W + x + 1] |= L;
            if (!in(x - 1, y)) e[size_t(y + 1) * W + x] |= U;
        }
    }
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    const int dx[4] = {1, 0, -1, 0}, dy[4] = {0, 1, 0, -1};
    for (int y = 0; y <= h; ++y)
        for (int x = 0; x < W; ++x)
            while (e[size_t(y) * W + x]) {
                int cx = x, cy = y, dir = -1;
                path.moveTo(cx + org.x(), cy + org.y());
                for (;;) {
                    uchar &f = e[size_t(cy) * W + cx];
                    if (!f) break;
                    int nd = -1;
                    if (dir < 0) { for (int k = 0; k < 4; ++k) if (f & (1 << k)) { nd = k; break; } }
                    else for (int k : {(dir + 1) & 3, dir, (dir + 3) & 3}) if (f & (1 << k)) { nd = k; break; }
                    if (nd < 0) break;
                    if (nd != dir && dir >= 0) path.lineTo(cx + org.x(), cy + org.y());
                    f &= ~(1 << nd);
                    dir = nd;
                    cx += dx[nd]; cy += dy[nd];
                    if (cx == x && cy == y) break;
                }
                path.closeSubpath();
            }
    return path;
}

// ================================================================ documento
Document::Document(QSize size, QRgb fill, QObject *parent) : QObject(parent) {
    s.size = size;
    Layer l;
    l.id = nextLayerId();
    l.name = "Background";
    l.img = newImage(size, fill);
    s.layers << l;
    baseName = "New Image";
    baseIcon = "new";
    compDirty_ = rect();
}

Document::Document(const DocState &st, QObject *parent) : QObject(parent), s(st) {
    for (Layer &l : s.layers) l.id = nextLayerId();
    baseName = "Open Image";
    baseIcon = "open";
    compDirty_ = rect();
}

QString Document::title() const {
    if (!path.isEmpty()) return QFileInfo(path).fileName();
    return untitledNumber > 1 ? QString("Untitled %1").arg(untitledNumber) : QString("Untitled");
}

int Document::indexOfLayer(int id) const {
    for (int i = 0; i < s.layers.size(); ++i) if (s.layers[i].id == id) return i;
    return -1;
}

void Document::begin() { if (!before_) before_ = std::make_unique<DocState>(s); }

void Document::cancelEdit() {
    if (!before_) return;
    const DocState b = *before_;
    before_.reset();
    const bool resized = b.size != s.size, selCh = !(b.sel == s.sel);
    s = b;
    if (resized) emit sizeChanged();
    structure();
    if (selCh) emit selectionChanged();
}

static QByteArray packTile(const QImage &img, const QRect &r) {
    QByteArray raw(r.width() * r.height() * 4, Qt::Uninitialized);
    for (int y = 0; y < r.height(); ++y)
        memcpy(raw.data() + y * r.width() * 4,
               img.constScanLine(r.y() + y) + r.x() * 4, size_t(r.width()) * 4);
    return qCompress(raw, 1);
}

bool Document::commit(const QString &name, const QString &icon) {
    if (!before_) return false;
    Item it;
    it.name = name;
    it.icon = icon;
    it.before = *before_;
    it.after = s;
    before_.reset();

    const bool selCh = !(it.before.sel == it.after.sel);
    bool meta = it.before.size != it.after.size || it.before.layers.size() != it.after.layers.size() ||
                it.before.dpi != it.after.dpi;
    constexpr int T = 128;
    for (int bi0 = 0; bi0 < it.before.layers.size(); ++bi0) {
        Layer &b = it.before.layers[bi0];
        int ai = -1;
        for (int i = 0; i < it.after.layers.size(); ++i) if (it.after.layers[i].id == b.id) ai = i;
        if (ai < 0) { meta = true; continue; }
        Layer &a = it.after.layers[ai];
        if (a.name != b.name || a.visible != b.visible || a.opacity != b.opacity || a.mode != b.mode ||
            bi0 != ai)
            meta = true;
        if (a.img.size() != b.img.size()) { meta = true; continue; }
        if (a.img.cacheKey() != b.img.cacheKey()) {
            const QImage bi = b.img, aiImg = a.img;
            QVector<QRect> tiles;
            for (int y = 0; y < bi.height(); y += T)
                for (int x = 0; x < bi.width(); x += T)
                    tiles << (QRect(x, y, T, T) & bi.rect());
            const int id = b.id;
            auto map = [&bi, &aiImg, id](const QRect &r) {
                Patch p{id, r.topLeft(), r.size(), {}, {}};
                bool diff = false;
                for (int y = r.top(); y <= r.bottom() && !diff; ++y)
                    diff = memcmp(bi.constScanLine(y) + r.x() * 4, aiImg.constScanLine(y) + r.x() * 4,
                                  size_t(r.width()) * 4) != 0;
                if (diff) { p.before = packTile(bi, r); p.after = packTile(aiImg, r); }
                return p;
            };
            const QList<Patch> res = QtConcurrent::blockingMapped<QList<Patch>>(tiles, map);
            for (const Patch &p : res)
                if (!p.before.isEmpty()) {
                    it.bytes += p.before.size() + p.after.size();
                    it.patches.push_back(p);
                }
        }
        a.img = QImage();
        b.img = QImage();
    }
    if (!meta && !selCh && it.patches.empty()) return false;
    it.content = meta || !it.patches.empty();
    for (const DocState *st : {&it.before, &it.after}) {
        for (const Layer &l : st->layers) it.bytes += l.img.sizeInBytes();
        it.bytes += st->sel.mask.sizeInBytes();
    }

    // Ao descartar o refazer, o ponto salvo só sobrevive se até ele só mudou a seleção.
    if (savedPos_ > pos_) savedPos_ = onlySelection(pos_, savedPos_) ? pos_ : -1;
    items_.resize(size_t(pos_));
    items_.push_back(std::move(it));
    ++pos_;
    // Limite de memória: descarta os passos mais antigos.
    qint64 total = 0;
    for (const Item &i : items_) total += i.bytes;
    while (items_.size() > 1 && total > qint64(1536) << 20) {
        total -= items_.front().bytes;
        items_.erase(items_.begin());
        --pos_;
        savedPos_ = savedPos_ > 0 ? savedPos_ - 1 : -1;
        baseName = "History limit";
    }
    emit historyChanged();
    return true;
}

void Document::apply(const Item &it, bool fwd) {
    const DocState &target = fwd ? it.after : it.before;
    DocState n = target;
    for (Layer &l : n.layers)
        if (l.img.isNull()) {
            const int i = indexOfLayer(l.id);
            if (i >= 0) { l.img = s.layers[i].img; s.layers[i].img = QImage(); }
        }
    s = n;
    for (const Patch &p : it.patches) {
        const int i = indexOfLayer(p.layerId);
        if (i < 0) continue;
        const QByteArray raw = qUncompress(fwd ? p.after : p.before);
        QImage &img = s.layers[i].img;
        for (int y = 0; y < p.size.height(); ++y)
            memcpy(img.scanLine(p.pos.y() + y) + p.pos.x() * 4,
                   raw.constData() + y * p.size.width() * 4, size_t(p.size.width()) * 4);
    }
}

void Document::jumpTo(int pos) {
    pos = qBound(0, pos, int(items_.size()));
    if (before_) cancelEdit();
    if (pos == pos_) return;
    const QSize old = s.size;
    while (pos_ > pos) { apply(items_[size_t(pos_ - 1)], false); --pos_; }
    while (pos_ < pos) { apply(items_[size_t(pos_)], true); ++pos_; }
    if (old != s.size) emit sizeChanged();
    structure();
    emit selectionChanged();
    emit historyChanged();
}

bool Document::onlySelection(int a, int b) const {
    if (a > b) std::swap(a, b);
    if (a < 0 || b > int(items_.size())) return false;
    for (int i = a; i < b; ++i) if (items_[size_t(i)].content) return false;
    return true;
}
bool Document::isDirty() const { return savedPos_ < 0 || !onlySelection(savedPos_, pos_); }

void Document::markSaved() { savedPos_ = pos_; emit historyChanged(); }

void Document::touch(const QRect &r0) {
    const QRect r = r0 & rect();
    if (r.isEmpty()) return;
    compDirty_ |= r;
    for (QRect &m : mipDirty_) m |= r;
    emit pixelsChanged(r);
}

void Document::structure() {
    touchAll();
    emit structureChanged();
}

void Document::setSelection(const Selection &sel) { s.sel = sel; emit selectionChanged(); }

void Document::setActive(int i) {
    i = qBound(0, i, int(s.layers.size()) - 1);
    if (i == s.active) return;
    s.active = i;
    emit structureChanged();
}

void Document::setPreview(int id, const QImage &img, const QRect &dirty) {
    previewId_ = id;
    preview_ = img;
    touch(dirty);
}
void Document::clearPreview() {
    if (!previewId_) return;
    previewId_ = 0;
    preview_ = QImage();
    touchAll();
}

void Document::compositeInto(QImage &dst, const QRect &r, QPoint org) const {
    uchar *bits = dst.bits();
    const qsizetype bpl = dst.bytesPerLine();
    parallelRows(r.top(), r.bottom() + 1, [&](int a, int b) {
        for (int y = a; y < b; ++y) {
            QRgb *d = reinterpret_cast<QRgb *>(bits + (y - org.y()) * bpl) + (r.x() - org.x());
            std::fill(d, d + r.width(), kTransparent);
            for (const Layer &l : s.layers) {
                if (!l.visible || l.opacity == 0) continue;
                const QImage &src = l.id == previewId_ ? preview_ : l.img;
                blendRow(l.mode, d, reinterpret_cast<const QRgb *>(src.constScanLine(y)) + r.x(),
                         r.width(), l.opacity);
            }
        }
    });
}

const QImage &Document::composite() {
    if (comp_.size() != s.size) {
        comp_ = QImage(s.size, QImage::Format_ARGB32_Premultiplied);
        compDirty_ = rect();
        mips_.clear();
        mipDirty_.clear();
    }
    const QRect r = compDirty_ & rect();
    if (!r.isEmpty()) {
        compositeInto(comp_, r, QPoint(0, 0));
        uchar *bits = comp_.bits();
        const qsizetype bpl = comp_.bytesPerLine();
        parallelRows(r.top(), r.bottom() + 1, [&](int a, int b) {
            for (int y = a; y < b; ++y) {
                QRgb *d = reinterpret_cast<QRgb *>(bits + y * bpl);
                for (int x = r.left(); x <= r.right(); ++x) d[x] = qPremultiply(d[x]);
            }
        });
    }
    compDirty_ = QRect();
    return comp_;
}

const QImage &Document::mip(int level) {
    const QImage &base = composite();
    if (level <= 0) return base;
    while (mips_.size() < level) {
        const QImage &p = mips_.isEmpty() ? base : mips_.last();
        mips_ << QImage(qMax(1, (p.width() + 1) / 2), qMax(1, (p.height() + 1) / 2),
                        QImage::Format_ARGB32_Premultiplied);
        mipDirty_ << rect();
    }
    for (int i = 0; i < level; ++i) {
        if (mipDirty_[i].isEmpty()) continue;
        const QRect dr = mipDirty_[i];
        mipDirty_[i] = QRect();
        const QImage &src = i == 0 ? base : mips_[i - 1];
        QImage &dst = mips_[i];
        const int sh = i + 1;
        const QRect r = QRect(QPoint(dr.left() >> sh, dr.top() >> sh),
                              QPoint(dr.right() >> sh, dr.bottom() >> sh)).adjusted(-1, -1, 1, 1) & dst.rect();
        uchar *bits = dst.bits();
        const qsizetype bpl = dst.bytesPerLine();
        parallelRows(r.top(), r.bottom() + 1, [&](int a, int b) {
            for (int y = a; y < b; ++y) {
                const QRgb *s0 = reinterpret_cast<const QRgb *>(src.constScanLine(qMin(2 * y, src.height() - 1)));
                const QRgb *s1 = reinterpret_cast<const QRgb *>(src.constScanLine(qMin(2 * y + 1, src.height() - 1)));
                QRgb *d = reinterpret_cast<QRgb *>(bits + y * bpl);
                for (int x = r.left(); x <= r.right(); ++x) {
                    const int x0 = qMin(2 * x, src.width() - 1), x1 = qMin(2 * x + 1, src.width() - 1);
                    const QRgb p[4] = {s0[x0], s0[x1], s1[x0], s1[x1]};
                    uint rb = 0x00020002, ag = 0x00020002;
                    for (QRgb q : p) { rb += q & 0xFF00FF; ag += (q >> 8) & 0xFF00FF; }
                    d[x] = ((rb >> 2) & 0xFF00FF) | (((ag >> 2) & 0xFF00FF) << 8);
                }
            }
        });
    }
    return mips_[level - 1];
}

QImage Document::flattened(const QRect &r) const {
    QImage out(r.size(), QImage::Format_ARGB32);
    out.fill(kTransparent);
    const QRect c = r & rect();
    if (!c.isEmpty()) compositeInto(out, c, r.topLeft());
    return out;
}

QRgb Document::compositeAt(QPoint p) const {
    QRgb c = kTransparent;
    if (!rect().contains(p)) return c;
    for (const Layer &l : s.layers)
        if (l.visible) c = blendPixel(l.mode, c, l.img.pixel(p), l.opacity);
    return c;
}

// ================================================================ imagens
static double kernel(Resample r, double x) {
    x = std::fabs(x);
    switch (r) {
    case Resample::Bilinear: return x < 1 ? 1 - x : 0;
    case Resample::Bicubic:
        if (x < 1) return (1.5 * x - 2.5) * x * x + 1;
        if (x < 2) return ((-0.5 * x + 2.5) * x - 4) * x + 2;
        return 0;
    case Resample::Lanczos:
        if (x < 1e-8) return 1;
        if (x >= 3) return 0;
        return 3 * std::sin(M_PI * x) * std::sin(M_PI * x / 3) / (M_PI * M_PI * x * x);
    default: return x <= 0.5 ? 1 : 0;
    }
}

namespace {
struct Weights { std::vector<int> start; std::vector<std::vector<float>> w; };
Weights makeWeights(int src, int dst, Resample r) {
    Weights out;
    out.start.resize(size_t(dst));
    out.w.resize(size_t(dst));
    const double scale = double(src) / dst;
    const double sup = r == Resample::Bilinear ? 1 : r == Resample::Bicubic ? 2 : r == Resample::Lanczos ? 3 : 0.5;
    const double fs = qMax(1.0, scale);
    for (int i = 0; i < dst; ++i) {
        auto &w = out.w[size_t(i)];
        if (r == Resample::Fant && scale > 1) { // média exata por área
            const double a = i * scale, b = (i + 1) * scale;
            const int s0 = int(a), s1 = qMin(src - 1, int(std::ceil(b)) - 1);
            out.start[size_t(i)] = s0;
            for (int k = s0; k <= s1; ++k)
                w.push_back(float(qMin(b, k + 1.0) - qMax(a, double(k))));
        } else {
            const Resample k2 = r == Resample::Fant ? Resample::Bilinear : r;
            const double su = r == Resample::Fant ? 1 : sup;
            const double c = (i + 0.5) * scale - 0.5;
            const int s0 = int(std::ceil(c - su * fs)), s1 = int(std::floor(c + su * fs));
            // Nas bordas, o peso de fora vai para o pixel da borda.
            const int a = qBound(0, s0, src - 1), b = qBound(a, s1, src - 1);
            out.start[size_t(i)] = a;
            w.assign(size_t(b - a + 1), 0.f);
            for (int k = s0; k <= s1; ++k) w[size_t(qBound(a, k, b) - a)] += float(kernel(k2, (k - c) / fs));
        }
        float sum = 0;
        for (float f : w) sum += f;
        if (sum != 0) for (float &f : w) f /= sum;
        else w[0] = 1;
    }
    return out;
}
} // namespace

QImage resampleImage(const QImage &src0, QSize size, Resample r) {
    const QImage src = toArgb(src0);
    if (size == src.size()) return src;
    QImage out(size, QImage::Format_ARGB32);
    uchar *obits = out.bits();
    const qsizetype obpl = out.bytesPerLine();
    const int sw = src.width(), sh = src.height(), dw = size.width(), dh = size.height();
    if (r == Resample::NearestNeighbor) {
        parallelRows(0, dh, [&](int a, int b) {
            for (int y = a; y < b; ++y) {
                const QRgb *s = reinterpret_cast<const QRgb *>(src.constScanLine(int((y + 0.5) * sh / dh)));
                QRgb *d = reinterpret_cast<QRgb *>(obits + y * obpl);
                for (int x = 0; x < dw; ++x) d[x] = s[int((x + 0.5) * sw / dw)];
            }
        });
        return out;
    }
    const Weights wx = makeWeights(sw, dw, r), wy = makeWeights(sh, dh, r);
    std::vector<float> tmp(size_t(dw) * sh * 4); // RGBA pré-multiplicado
    parallelRows(0, sh, [&](int a, int b) {
        for (int y = a; y < b; ++y) {
            const QRgb *s = reinterpret_cast<const QRgb *>(src.constScanLine(y));
            float *t = &tmp[size_t(y) * dw * 4];
            for (int x = 0; x < dw; ++x, t += 4) {
                float c[4] = {0, 0, 0, 0};
                int k = wx.start[size_t(x)];
                for (float w : wx.w[size_t(x)]) {
                    const QRgb p = s[k++];
                    const float al = qAlpha(p) * w, m = al / 255.f;
                    c[0] += qRed(p) * m; c[1] += qGreen(p) * m; c[2] += qBlue(p) * m; c[3] += al;
                }
                for (int i = 0; i < 4; ++i) t[i] = c[i];
            }
        }
    });
    parallelRows(0, dh, [&](int a, int b) {
        std::vector<float> acc(size_t(dw) * 4);
        for (int y = a; y < b; ++y) {
            std::fill(acc.begin(), acc.end(), 0.f);
            int k = wy.start[size_t(y)];
            for (float w : wy.w[size_t(y)]) {
                const float *t = &tmp[size_t(k++) * dw * 4];
                for (size_t i = 0; i < acc.size(); ++i) acc[i] += t[i] * w;
            }
            QRgb *d = reinterpret_cast<QRgb *>(obits + y * obpl);
            for (int x = 0; x < dw; ++x) {
                const float *c = &acc[size_t(x) * 4];
                const int al = clamp255(int(std::lround(c[3])));
                if (!al) { d[x] = kTransparent; continue; }
                const float u = 255.f / c[3];
                d[x] = qRgba(clamp255(int(std::lround(c[0] * u))), clamp255(int(std::lround(c[1] * u))),
                             clamp255(int(std::lround(c[2] * u))), al);
            }
        }
    });
    return out;
}

QImage transformImage(const QImage &src, const QTransform &t, bool smooth, QPoint *origin) {
    if (t.type() <= QTransform::TxTranslate && t.dx() == std::floor(t.dx()) && t.dy() == std::floor(t.dy())) {
        *origin = QPoint(int(t.dx()), int(t.dy()));
        return src;
    }
    const QRect r = t.mapRect(QRectF(src.rect())).toAlignedRect().adjusted(-1, -1, 1, 1);
    *origin = r.topLeft();
    QImage out(r.size(), QImage::Format_ARGB32);
    out.fill(kTransparent);
    bool ok = false;
    const QTransform inv = (t * QTransform::fromTranslate(-r.x(), -r.y())).inverted(&ok);
    if (!ok) return out;
    uchar *bits = out.bits();
    const qsizetype bpl = out.bytesPerLine();
    const int sw = src.width(), sh = src.height();
    auto at = [&](int x, int y) -> QRgb {
        if (x < 0 || y < 0 || x >= sw || y >= sh) return 0;
        return reinterpret_cast<const QRgb *>(src.constScanLine(y))[x];
    };
    // Na redução, faz superamostragem para não serrilhar.
    const double sx = std::hypot(inv.m11(), inv.m12()), sy = std::hypot(inv.m21(), inv.m22());
    const int nx = smooth ? qBound(1, int(std::ceil(sx - 0.01)), 8) : 1;
    const int ny = smooth ? qBound(1, int(std::ceil(sy - 0.01)), 8) : 1;
    parallelRows(0, out.height(), [&](int a, int b) {
        for (int y = a; y < b; ++y) {
            QRgb *d = reinterpret_cast<QRgb *>(bits + y * bpl);
            for (int x = 0; x < out.width(); ++x) {
                if (!smooth) {
                    const QPointF p = inv.map(QPointF(x + 0.5, y + 0.5));
                    const QRgb c = at(int(std::floor(p.x())), int(std::floor(p.y())));
                    d[x] = qAlpha(c) ? c : kTransparent;
                    continue;
                }
                double cr = 0, cg = 0, cb = 0, ca = 0;
                for (int j = 0; j < ny; ++j)
                    for (int i = 0; i < nx; ++i) {
                        const QPointF p = inv.map(QPointF(x + (i + 0.5) / nx, y + (j + 0.5) / ny));
                        const double fx = p.x() - 0.5, fy = p.y() - 0.5;
                        const int ix = int(std::floor(fx)), iy = int(std::floor(fy));
                        if (ix < -1 || iy < -1 || ix >= sw || iy >= sh) continue;
                        const double tx = fx - ix, ty = fy - iy;
                        const double w[4] = {(1 - tx) * (1 - ty), tx * (1 - ty), (1 - tx) * ty, tx * ty};
                        const QRgb c[4] = {at(ix, iy), at(ix + 1, iy), at(ix, iy + 1), at(ix + 1, iy + 1)};
                        for (int k = 0; k < 4; ++k) {
                            const double al = qAlpha(c[k]) * w[k];
                            cr += qRed(c[k]) * al; cg += qGreen(c[k]) * al; cb += qBlue(c[k]) * al; ca += al;
                        }
                    }
                const int al = clamp255(int(std::lround(ca / (nx * ny))));
                d[x] = al ? qRgba(clamp255(int(std::lround(cr / ca))), clamp255(int(std::lround(cg / ca))),
                                  clamp255(int(std::lround(cb / ca))), al)
                          : kTransparent;
            }
        }
    });
    return out;
}
