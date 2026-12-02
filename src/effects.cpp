#include "effects.h"

// ================================================================ parâmetros
QVariant Param::defaultValue() const {
    switch (kind) {
    case Int: case Choice: return int(def);
    case Double: case Angle: return def;
    case Bool: return def != 0;
    case Point: return defPt;
    case Color: return uint(def);
    case Seed: return 1;
    }
    return {};
}
QVariantMap Effect::defaults() const {
    QVariantMap m;
    for (const Param &p : params) m[p.id] = p.defaultValue();
    return m;
}

namespace {
Param I(const char *id, const char *l, int def, int mn, int mx) { return {Param::Int, id, l, double(def), double(mn), double(mx), 0, {}, {}}; }
Param D(const char *id, const char *l, double def, double mn, double mx, int dec = 2) { return {Param::Double, id, l, def, mn, mx, dec, {}, {}}; }
Param B(const char *id, const char *l, bool def) { return {Param::Bool, id, l, def ? 1. : 0., 0, 1, 0, {}, {}}; }
Param C(const char *id, const char *l, QStringList ch, int def = 0) { return {Param::Choice, id, l, double(def), 0, 0, 0, ch, {}}; }
Param A(const char *id, const char *l, double def) { return {Param::Angle, id, l, def, -180, 180, 2, {}, {}}; }
Param P(const char *id, const char *l, QPointF def = {}) { return {Param::Point, id, l, 0, -1, 1, 2, {}, def}; }
Param K(const char *id, const char *l, QRgb def) { return {Param::Color, id, l, double(def), 0, 0, 0, {}, {}}; }
Param Seed() { return {Param::Seed, "seed", "Random Noise", 1, 0, 0, 0, {}, {}}; }

// ================================================================ auxiliares
inline int lum(QRgb c) { return (qRed(c) * 19595 + qGreen(c) * 38470 + qBlue(c) * 7471 + 32768) >> 16; }
inline int c255(double v) { return v <= 0 ? 0 : v >= 255 ? 255 : int(v + 0.5); }
inline QRgb withAlpha(QRgb c, int a) { return (c & 0xFFFFFF) | (uint(a) << 24); }
inline const QRgb *line(const QImage &s, int y) { return reinterpret_cast<const QRgb *>(s.constScanLine(y)); }
inline uint hash2(uint x, uint y, uint s) {
    uint h = x * 374761393u + y * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h = (h ^ (h >> 15)) * 2654435761u;
    return h ^ (h >> 16);
}
inline double rnd(uint x, uint y, uint s) { return hash2(x, y, s) / 4294967296.0; }

using PixFn = std::function<std::function<QRgb(QRgb)>(const EffectCtx &)>;
// Efeito que depende só do próprio pixel.
std::function<void(const EffectCtx &, const Dst &, const QRect &)> perPixel(PixFn make) {
    return [make](const EffectCtx &c, const Dst &d, const QRect &r) {
        const auto f = make(c);
        for (int y = r.top(); y <= r.bottom(); ++y) {
            const QRgb *s = line(c.src, y);
            QRgb *o = d.row(y);
            for (int x = r.left(); x <= r.right(); ++x) o[x] = f(s[x]);
        }
    };
}
// Efeito que calcula a imagem inteira no prepare() e só copia no render().
using FullFn = std::function<QImage(const EffectCtx &)>;
Effect fullEffect(Effect e, FullFn fn) {
    e.prepare = [fn](const EffectCtx &c) -> std::shared_ptr<void> { return std::make_shared<QImage>(fn(c)); };
    e.render = [](const EffectCtx &c, const Dst &d, const QRect &r) {
        const QImage &img = *static_cast<QImage *>(c.data.get());
        if (img.size() != c.src.size()) return;
        for (int y = r.top(); y <= r.bottom(); ++y)
            memcpy(d.row(y) + r.x(), line(img, y) + r.x(), size_t(r.width()) * 4);
    };
    return e;
}
// Tabela 3x256 (R, G, B).
struct Lut { uchar v[3][256]; };
std::function<void(const EffectCtx &, const Dst &, const QRect &)> lutRender() {
    return perPixel([](const EffectCtx &c) {
        auto l = std::static_pointer_cast<Lut>(c.data);
        return [l](QRgb p) { return qRgba(l->v[0][qRed(p)], l->v[1][qGreen(p)], l->v[2][qBlue(p)], qAlpha(p)); };
    });
}

// Amostragem bilinear, com alfa.
enum class Edge { Clamp, Wrap, Reflect, Transparent };
inline int edgeIdx(int v, int n, Edge e) {
    if (v >= 0 && v < n) return v;
    switch (e) {
    case Edge::Clamp: return v < 0 ? 0 : n - 1;
    case Edge::Wrap: v %= n; return v < 0 ? v + n : v;
    case Edge::Reflect: { const int m = 2 * n; v %= m; if (v < 0) v += m; return v < n ? v : m - 1 - v; }
    default: return -1;
    }
}
QRgb sample(const QImage &s, double x, double y, Edge e = Edge::Clamp) {
    if (!(std::fabs(x) < 1e8 && std::fabs(y) < 1e8)) return kTransparent;
    x -= 0.5; y -= 0.5;
    const int ix = int(std::floor(x)), iy = int(std::floor(y));
    const float tx = float(x - ix), ty = float(y - iy);
    const float w[4] = {(1 - tx) * (1 - ty), tx * (1 - ty), (1 - tx) * ty, tx * ty};
    float r = 0, g = 0, b = 0, a = 0;
    for (int k = 0; k < 4; ++k) {
        const int px = edgeIdx(ix + (k & 1), s.width(), e), py = edgeIdx(iy + (k >> 1), s.height(), e);
        if (px < 0 || py < 0) continue;
        const QRgb c = line(s, py)[px];
        const float al = qAlpha(c) * w[k];
        r += qRed(c) * al; g += qGreen(c) * al; b += qBlue(c) * al; a += al;
    }
    if (a < 0.5f) return kTransparent;
    return qRgba(int(r / a + .5f), int(g / a + .5f), int(b / a + .5f), qMin(255, int(a + .5f)));
}
struct Acc {
    double r = 0, g = 0, b = 0, a = 0; int n = 0;
    void add(QRgb c) { const int al = qAlpha(c); r += qRed(c) * al; g += qGreen(c) * al; b += qBlue(c) * al; a += al; ++n; }
    QRgb get() const {
        if (a <= 0 || !n) return kTransparent;
        return qRgba(c255(r / a), c255(g / a), c255(b / a), c255(a / n));
    }
};
// Distorção geométrica com superamostragem. fn converte destino -> origem.
using WarpFn = std::function<std::function<QPointF(QPointF)>(const EffectCtx &)>;
std::function<void(const EffectCtx &, const Dst &, const QRect &)> warp(WarpFn make, Edge edge = Edge::Clamp) {
    return [make, edge](const EffectCtx &c, const Dst &d, const QRect &r) {
        const auto f = make(c);
        const int q = c.p.contains("quality") ? qBound(1, c.i("quality"), 5) : 2;
        const Edge e = c.p.contains("edge") ? Edge(c.i("edge")) : edge;
        for (int y = r.top(); y <= r.bottom() && !c.cancelled(); ++y) {
            QRgb *o = d.row(y);
            for (int x = r.left(); x <= r.right(); ++x) {
                Acc acc;
                for (int j = 0; j < q; ++j)
                    for (int i = 0; i < q; ++i) {
                        const QPointF s = f(QPointF(x + (i + .5) / q, y + (j + .5) / q));
                        acc.add(sample(c.src, s.x(), s.y(), e));
                    }
                o[x] = acc.get();
            }
        }
    };
}

// Imagem de ponto flutuante pré-multiplicada
struct FImg {
    int w = 0, h = 0;
    std::vector<float> d;
    float *row(int y) { return &d[size_t(y) * w * 4]; }
    const float *row(int y) const { return &d[size_t(y) * w * 4]; }
};
FImg toF(const QImage &s) {
    FImg f{s.width(), s.height(), {}};
    f.d.resize(size_t(f.w) * f.h * 4);
    parallelRows(0, f.h, [&](int a, int b) {
        for (int y = a; y < b; ++y) {
            float *o = f.row(y);
            const QRgb *l = line(s, y);
            for (int x = 0; x < f.w; ++x, o += 4) {
                const float m = qAlpha(l[x]) / 255.f;
                o[0] = qRed(l[x]) * m; o[1] = qGreen(l[x]) * m; o[2] = qBlue(l[x]) * m; o[3] = qAlpha(l[x]);
            }
        }
    });
    return f;
}
QImage fromF(const FImg &f) {
    QImage o(f.w, f.h, QImage::Format_ARGB32);
    uchar *bits = o.bits();
    const qsizetype bpl = o.bytesPerLine();
    parallelRows(0, f.h, [&](int a, int b) {
        for (int y = a; y < b; ++y) {
            const float *s = f.row(y);
            QRgb *d = reinterpret_cast<QRgb *>(bits + y * bpl);
            for (int x = 0; x < f.w; ++x, s += 4) {
                const int al = c255(s[3]);
                if (!al) { d[x] = kTransparent; continue; }
                const float u = 255.f / s[3];
                d[x] = qRgba(c255(s[0] * u), c255(s[1] * u), c255(s[2] * u), al);
            }
        }
    });
    return o;
}
FImg transpose(const FImg &s) {
    FImg o{s.h, s.w, {}};
    o.d.resize(s.d.size());
    parallelRows(0, o.h, [&](int a, int b) {
        constexpr int BL = 32;
        for (int x0 = 0; x0 < o.w; x0 += BL)
            for (int y = a; y < b; ++y) {
                float *d = o.row(y) + size_t(x0) * 4;
                for (int x = x0; x < qMin(o.w, x0 + BL); ++x, d += 4)
                    memcpy(d, s.row(x) + size_t(y) * 4, 16);
            }
    });
    return o;
}
// Três passadas de média móvel com largura fracionária ≈ gaussiana.
void blurRows(FImg &f, double sigma, const std::atomic<bool> *cancel) {
    const double W = std::sqrt(12.0 * sigma * sigma / 3 + 1);
    const int r = int((W - 1) / 2);
    const float frac = float((W - (2 * r + 1)) / 2), inv = float(1.0 / W);
    parallelRows(0, f.h, [&](int a, int b) {
        std::vector<float> tmp(size_t(f.w) * 4);
        for (int y = a; y < b; ++y) {
            if (cancel && cancel->load()) return;
            float *row = f.row(y);
            for (int pass = 0; pass < 3; ++pass) {
                memcpy(tmp.data(), row, tmp.size() * 4);
                auto at = [&](int x) { return &tmp[size_t(qBound(0, x, f.w - 1)) * 4]; };
                double sum[4] = {0, 0, 0, 0};
                for (int k = -r; k <= r; ++k) for (int c = 0; c < 4; ++c) sum[c] += at(k)[c];
                for (int x = 0; x < f.w; ++x) {
                    const float *l = at(x - r - 1), *rr = at(x + r + 1), *out = at(x - r);
                    float *o = row + size_t(x) * 4;
                    for (int c = 0; c < 4; ++c) {
                        o[c] = qMax(0.f, (float(sum[c]) + frac * (l[c] + rr[c])) * inv);
                        sum[c] += rr[c] - out[c];
                    }
                }
            }
        }
    });
}
} // namespace

QImage gaussianBlur(const QImage &src, double sigma, const std::atomic<bool> *cancel) {
    if (sigma <= 0.01) return src;
    FImg f = toF(src);
    blurRows(f, sigma, cancel);
    f = transpose(f);
    blurRows(f, sigma, cancel);
    if (cancel && cancel->load()) return src;
    return fromF(transpose(f));
}

namespace {
QImage discBlur(const QImage &src, double radius, double gamma, const EffectCtx &c) {
    if (radius < 0.5) return src;
    FImg f = toF(src);
    if (gamma != 1)
        for (size_t i = 0; i < f.d.size(); ++i) if (i % 4 != 3) f.d[i] = 255.f * std::pow(f.d[i] / 255.f, float(gamma));
    const int r = int(radius + 0.5);
    std::vector<int> hw(size_t(2 * r + 1));
    int area = 0;
    for (int dy = -r; dy <= r; ++dy) {
        hw[size_t(dy + r)] = int(std::sqrt(qMax(0.0, (r + .4) * (r + .4) - dy * dy)));
        area += 2 * hw[size_t(dy + r)] + 1;
    }
    FImg o{f.w, f.h, std::vector<float>(f.d.size())};
    parallelRows(0, f.h, [&](int a, int b) {
        for (int y = a; y < b; ++y) {
            if (c.cancelled()) return;
            double sum[4] = {0, 0, 0, 0};
            auto at = [&](int x, int yy) { return f.row(qBound(0, yy, f.h - 1)) + size_t(qBound(0, x, f.w - 1)) * 4; };
            for (int dy = -r; dy <= r; ++dy)
                for (int dx = -hw[size_t(dy + r)]; dx <= hw[size_t(dy + r)]; ++dx)
                    for (int k = 0; k < 4; ++k) sum[k] += at(dx, y + dy)[k];
            float *out = o.row(y);
            for (int x = 0; x < f.w; ++x) {
                for (int k = 0; k < 4; ++k) out[x * 4 + k] = float(qMax(0.0, sum[k] / area));
                for (int dy = -r; dy <= r; ++dy) {
                    const int h = hw[size_t(dy + r)];
                    const float *add = at(x + h + 1, y + dy), *rem = at(x - h, y + dy);
                    for (int k = 0; k < 4; ++k) sum[k] += add[k] - rem[k];
                }
            }
        }
    });
    if (gamma != 1)
        for (size_t i = 0; i < o.d.size(); ++i) if (i % 4 != 3) o.d[i] = 255.f * std::pow(o.d[i] / 255.f, float(1 / gamma));
    return fromF(o);
}

// Histograma local deslizante num disco.
struct Hist { int b[256], g[256], r[256], a[256], n; };
template <class F> void localHist(const EffectCtx &c, const Dst &d, const QRect &roi, int rad, F fn) {
    const QImage &s = c.src;
    const int w = s.width(), h = s.height();
    std::vector<int> hw(size_t(2 * rad + 1));
    for (int dy = -rad; dy <= rad; ++dy)
        hw[size_t(dy + rad)] = int(std::sqrt(qMax(0.0, (rad + .5) * (rad + .5) - dy * dy)));
    auto H = std::make_unique<Hist>();
    auto upd = [&](QRgb p, int v) {
        if (!qAlpha(p)) return;
        H->b[qBlue(p)] += v; H->g[qGreen(p)] += v; H->r[qRed(p)] += v; H->a[qAlpha(p)] += v; H->n += v;
    };
    for (int y = roi.top(); y <= roi.bottom() && !c.cancelled(); ++y) {
        memset(H.get(), 0, sizeof(Hist));
        const int y0 = qMax(0, y - rad), y1 = qMin(h - 1, y + rad);
        for (int yy = y0; yy <= y1; ++yy) {
            const int k = hw[size_t(yy - y + rad)];
            for (int xx = qMax(0, roi.left() - k); xx <= qMin(w - 1, roi.left() + k); ++xx) upd(line(s, yy)[xx], 1);
        }
        QRgb *o = d.row(y);
        for (int x = roi.left(); x <= roi.right(); ++x) {
            o[x] = fn(line(s, y)[x], *H);
            for (int yy = y0; yy <= y1; ++yy) {
                const int k = hw[size_t(yy - y + rad)];
                if (x - k >= 0) upd(line(s, yy)[x - k], -1);
                if (x + k + 1 < w) upd(line(s, yy)[x + k + 1], 1);
            }
        }
    }
}
inline int percentile(const int *h, int n, double pc) {
    const int target = qBound(1, int(std::ceil(n * pc / 100)), n);
    int acc = 0;
    for (int i = 0; i < 256; ++i) { acc += h[i]; if (acc >= target) return i; }
    return 255;
}

// Convolução direcional 3x3 (relevo, bordas)
std::function<void(const EffectCtx &, const Dst &, const QRect &)> directional(int mode) {
    return [mode](const EffectCtx &c, const Dst &d, const QRect &r) {
        const double ang = c.d("angle") * M_PI / 180;
        double w[3][3];
        for (int j = -1; j <= 1; ++j)
            for (int i = -1; i <= 1; ++i)
                w[j + 1][i + 1] = (i || j) ? std::cos(std::atan2(-j, i) - ang) * (mode == 0 ? 1 : 1) : (mode == 2 ? 1 : 0);
        for (int y = r.top(); y <= r.bottom() && !c.cancelled(); ++y) {
            QRgb *o = d.row(y);
            for (int x = r.left(); x <= r.right(); ++x) {
                double sr = 0, sg = 0, sb = 0;
                for (int j = -1; j <= 1; ++j) {
                    const QRgb *l = line(c.src, qBound(0, y + j, c.src.height() - 1));
                    for (int i = -1; i <= 1; ++i) {
                        const QRgb p = l[qBound(0, x + i, c.src.width() - 1)];
                        const double k = w[j + 1][i + 1];
                        sr += k * qRed(p); sg += k * qGreen(p); sb += k * qBlue(p);
                    }
                }
                const int a = qAlpha(line(c.src, y)[x]);
                if (mode == 0) { // entalhe em tons de cinza
                    const int v = c255(128 + 0.299 * sr + 0.587 * sg + 0.114 * sb);
                    o[x] = qRgba(v, v, v, a);
                } else o[x] = qRgba(c255(sr), c255(sg), c255(sb), a);
            }
        }
    };
}

// Ruído de Perlin
double perlin(double x, double y, uint seed) {
    const int ix = int(std::floor(x)), iy = int(std::floor(y));
    const double fx = x - ix, fy = y - iy;
    auto fade = [](double t) { return t * t * t * (t * (t * 6 - 15) + 10); };
    auto grad = [&](int gx, int gy, double dx, double dy) {
        const double a = rnd(uint(gx), uint(gy), seed) * 2 * M_PI;
        return std::cos(a) * dx + std::sin(a) * dy;
    };
    const double u = fade(fx), v = fade(fy);
    const double a = grad(ix, iy, fx, fy), b = grad(ix + 1, iy, fx - 1, fy);
    const double c = grad(ix, iy + 1, fx, fy - 1), e = grad(ix + 1, iy + 1, fx - 1, fy - 1);
    return (a + u * (b - a)) * (1 - v) + (c + u * (e - c)) * v;
}
double fbm(double x, double y, double rough, int oct, uint seed) {
    double t = 0, amp = 1;
    for (int i = 0; i < oct; ++i) { t += perlin(x, y, seed + uint(i) * 17) * amp; x *= 2; y *= 2; amp *= rough; }
    return t;
}

QStringList blendNames() {
    QStringList l;
    for (int i = 0; i < int(BlendMode::Count); ++i) l << blendModeName(BlendMode(i));
    return l;
}
struct HSV { double h, s, v; };
HSV toHsv(QRgb c) {
    const double r = qRed(c), g = qGreen(c), b = qBlue(c);
    const double mx = qMax(r, qMax(g, b)), mn = qMin(r, qMin(g, b)), dd = mx - mn;
    double h = 0;
    if (dd > 0) {
        if (mx == r) h = std::fmod((g - b) / dd + 6, 6);
        else if (mx == g) h = (b - r) / dd + 2;
        else h = (r - g) / dd + 4;
    }
    return {h * 60, mx > 0 ? dd / mx : 0, mx / 255};
}
QRgb fromHsl(double h, double s, double l, int a) {
    h = std::fmod(h + 720, 360); s = qBound(0., s, 1.); l = qBound(0., l, 1.);
    const double ch = (1 - std::fabs(2 * l - 1)) * s, x = ch * (1 - std::fabs(std::fmod(h / 60, 2) - 1)), m = l - ch / 2;
    double r = 0, g = 0, b = 0;
    switch (int(h / 60)) {
    case 0: r = ch; g = x; break; case 1: r = x; g = ch; break; case 2: g = ch; b = x; break;
    case 3: g = x; b = ch; break; case 4: r = x; b = ch; break; default: r = ch; b = x;
    }
    return qRgba(c255((r + m) * 255), c255((g + m) * 255), c255((b + m) * 255), a);
}

// Fractais, com suavização por superamostragem
Effect fractal(bool julia) {
    Effect e;
    e.name = julia ? "Julia Fractal" : "Mandelbrot Fractal";
    e.category = "Render";
    if (julia) e.params = {D("factor", "Factor", 4, 1, 10), D("zoom", "Zoom", 1, 0.1, 50), A("angle", "Angle", 0), I("quality", "Quality", 2, 1, 5)};
    else e.params = {I("factor", "Factor", 1, 1, 10), D("zoom", "Zoom", 1, 0, 100), P("offset", "Offset"), A("angle", "Angle", 0),
                     I("quality", "Quality", 2, 1, 5), B("invert", "Invert Colors", false)};
    e.render = [julia](const EffectCtx &c, const Dst &d, const QRect &r) {
        const double ang = c.d("angle") * M_PI / 180, ca = std::cos(ang), sa = std::sin(ang);
        const double zoom = julia ? c.d("zoom") : std::pow(1.2, c.d("zoom") - 1);
        const int q = c.i("quality");
        const double f = c.d("factor");
        const QPointF off = julia ? QPointF() : c.pt("offset");
        const double sc = 3.0 / (qMin(c.sel.width(), c.sel.height()) * zoom);
        const int maxIt = julia ? 256 : int(100 * f + 60);
        const QPointF mid = QRectF(c.sel).center();
        for (int y = r.top(); y <= r.bottom() && !c.cancelled(); ++y) {
            QRgb *o = d.row(y);
            for (int x = r.left(); x <= r.right(); ++x) {
                double sr = 0, sg = 0, sb = 0;
                for (int k = 0; k < q * q; ++k) {
                    const double px = (x + (k % q + .5) / q - mid.x()) * sc, py = (y + (k / q + .5) / q - mid.y()) * sc;
                    double zx = px * ca - py * sa, zy = px * sa + py * ca, cx, cy;
                    if (julia) { cx = 0.3125; cy = 0.03; }
                    else { cx = zx - 0.7 + off.x() * 1.5; cy = zy + off.y() * 1.5; zx = zy = 0; }
                    int it = 0;
                    while (it < maxIt && zx * zx + zy * zy < 100) {
                        const double t = zx * zx - zy * zy + cx;
                        zy = 2 * zx * zy + cy; zx = t; ++it;
                    }
                    const double m = it >= maxIt ? 0 : it + 1 - std::log2(qMax(1e-9, std::log(zx * zx + zy * zy) / 2));
                    if (julia) {
                        const double v = it >= maxIt ? 255 : m * 4 * f / 4;
                        sr += qBound(0., v * 2 - 60, 255.); sg += qBound(0., v, 255.); sb += qBound(0., v * 3, 255.);
                    } else {
                        const double v = m * 8;
                        sr += it >= maxIt ? 0 : qBound(0., v - 128, 255.);
                        sg += it >= maxIt ? 0 : qBound(0., v - 20, 255.);
                        sb += it >= maxIt ? 0 : qBound(0., v + 40, 255.);
                    }
                }
                const double n = q * q;
                QRgb res = qRgb(c255(sr / n), c255(sg / n), c255(sb / n));
                if (!julia && c.b("invert")) res ^= 0xFFFFFF;
                o[x] = res;
            }
        }
    };
    return e;
}

std::shared_ptr<void> levelsLut(const EffectCtx &c) {
    auto l = std::make_shared<Lut>();
    for (int ch = 0; ch < 3; ++ch) {
        auto v = [&](const char *k, double def) {
            const QVariantList list = c.p.value(QLatin1String(k)).toList();
            return list.size() > ch ? list[ch].toDouble() : def;
        };
        const double il = v("inLow", 0), ih = qMax(il + 1, v("inHigh", 255)), g = qMax(0.01, v("gamma", 1));
        const double ol = v("outLow", 0), oh = v("outHigh", 255);
        for (int i = 0; i < 256; ++i) {
            const double t = qBound(0., (i - il) / (ih - il), 1.);
            l->v[ch][i] = uchar(c255(ol + std::pow(t, 1 / g) * (oh - ol)));
        }
    }
    return l;
}

struct CurveLut { bool luma; uchar v[3][256]; };
void buildCurve(QVariantList pts, uchar *out) {
    // Spline cúbica monotônica (Fritsch-Carlson): passa pelos pontos sem oscilar.
    std::map<double, double> m;
    for (const QVariant &v : pts) { const QPointF p = v.toPointF(); m[p.x()] = p.y(); }
    if (m.empty()) { m[0] = 0; m[255] = 255; }
    std::vector<double> x, y;
    for (auto &[a, b] : m) { x.push_back(a); y.push_back(b); }
    const size_t n = x.size();
    std::vector<double> dl(n, 0), t(n, 0);
    for (size_t i = 0; i + 1 < n; ++i) dl[i] = (y[i + 1] - y[i]) / (x[i + 1] - x[i]);
    if (n > 1) {
        t[0] = dl[0]; t[n - 1] = dl[n - 2];
        for (size_t i = 1; i + 1 < n; ++i) t[i] = dl[i - 1] * dl[i] <= 0 ? 0 : (dl[i - 1] + dl[i]) / 2;
        for (size_t i = 0; i + 1 < n; ++i) {
            if (dl[i] == 0) { t[i] = t[i + 1] = 0; continue; }
            const double a = t[i] / dl[i], b = t[i + 1] / dl[i], s = a * a + b * b;
            if (s > 9) { const double k = 3 / std::sqrt(s); t[i] = k * a * dl[i]; t[i + 1] = k * b * dl[i]; }
        }
    }
    size_t k = 0;
    for (int i = 0; i < 256; ++i) {
        if (i <= x[0]) { out[i] = uchar(c255(y[0])); continue; }
        if (i >= x[n - 1]) { out[i] = uchar(c255(y[n - 1])); continue; }
        while (k + 2 < n && i > x[k + 1]) ++k;
        const double h = x[k + 1] - x[k], u = (i - x[k]) / h, u2 = u * u, u3 = u2 * u;
        out[i] = uchar(c255((2 * u3 - 3 * u2 + 1) * y[k] + (u3 - 2 * u2 + u) * h * t[k] +
                            (-2 * u3 + 3 * u2) * y[k + 1] + (u3 - u2) * h * t[k + 1]));
    }
}
} // namespace

// ================================================================ quantização
QImage quantizeImage(const QImage &src0, int maxColors, double dither, const std::atomic<bool> *cancel) {
    const QImage src = toArgb(src0);
    struct Bin { uint n = 0; quint64 r = 0, g = 0, b = 0; };
    std::vector<Bin> bins(32768);
    bool transp = false;
    for (int y = 0; y < src.height(); ++y) {
        const QRgb *l = line(src, y);
        for (int x = 0; x < src.width(); ++x) {
            if (qAlpha(l[x]) < 128) { transp = true; continue; }
            Bin &b = bins[size_t((qRed(l[x]) >> 3) << 10 | (qGreen(l[x]) >> 3) << 5 | qBlue(l[x]) >> 3)];
            ++b.n; b.r += uint(qRed(l[x])); b.g += uint(qGreen(l[x])); b.b += uint(qBlue(l[x]));
        }
    }
    struct Col { int c[3]; uint n; };
    std::vector<Col> cols;
    for (const Bin &b : bins) if (b.n) cols.push_back({{int(b.r / b.n), int(b.g / b.n), int(b.b / b.n)}, b.n});
    const int target = qMax(1, maxColors - (transp ? 1 : 0));
    struct Box { size_t a, b; };
    std::vector<Box> boxes;
    if (!cols.empty()) boxes.push_back({0, cols.size()});
    while (int(boxes.size()) < target) { // corte mediano ponderado
        double best = 0; size_t bi = 0; int bc = 0;
        for (size_t i = 0; i < boxes.size(); ++i) {
            if (boxes[i].b - boxes[i].a < 2) continue;
            for (int ch = 0; ch < 3; ++ch) {
                double sum = 0, sq = 0, n = 0;
                for (size_t k = boxes[i].a; k < boxes[i].b; ++k) {
                    sum += double(cols[k].c[ch]) * cols[k].n; sq += double(cols[k].c[ch]) * cols[k].c[ch] * cols[k].n; n += cols[k].n;
                }
                const double var = sq - sum * sum / n;
                if (var > best) { best = var; bi = i; bc = ch; }
            }
        }
        if (best <= 0) break;
        Box &bx = boxes[bi];
        std::sort(cols.begin() + qsizetype(bx.a), cols.begin() + qsizetype(bx.b),
                  [bc](const Col &p, const Col &q) { return p.c[bc] < q.c[bc]; });
        double sum = 0, n = 0;
        for (size_t k = bx.a; k < bx.b; ++k) { sum += double(cols[k].c[bc]) * cols[k].n; n += cols[k].n; }
        size_t cut = bx.a + 1;
        while (cut < bx.b - 1 && cols[cut].c[bc] <= sum / n) ++cut;
        const Box nb{cut, bx.b};
        bx.b = cut;
        boxes.push_back(nb);
    }
    QList<QRgb> pal;
    for (const Box &b : boxes) {
        double r = 0, g = 0, bl = 0, n = 0;
        for (size_t k = b.a; k < b.b; ++k) { r += double(cols[k].c[0]) * cols[k].n; g += double(cols[k].c[1]) * cols[k].n; bl += double(cols[k].c[2]) * cols[k].n; n += cols[k].n; }
        pal << qRgb(c255(r / n), c255(g / n), c255(bl / n));
    }
    const int nOpaque = int(pal.size());
    if (transp || pal.isEmpty()) pal << qRgba(255, 255, 255, 0);
    std::vector<short> cache(32768, -1);
    auto nearest = [&](int r, int g, int b) {
        short &slot = cache[size_t((r >> 3) << 10 | (g >> 3) << 5 | b >> 3)];
        if (slot >= 0) return int(slot);
        int bd = INT_MAX, bi = 0;
        for (int i = 0; i < nOpaque; ++i) {
            const int dr = r - qRed(pal[i]), dg = g - qGreen(pal[i]), db = b - qBlue(pal[i]);
            const int dd = 2 * dr * dr + 4 * dg * dg + 3 * db * db;
            if (dd < bd) { bd = dd; bi = i; }
        }
        slot = short(bi);
        return bi;
    };
    QImage out(src.size(), QImage::Format_Indexed8);
    out.setColorTable(pal);
    std::vector<float> e0(size_t(src.width() + 2) * 3, 0.f), e1(e0.size(), 0.f);
    for (int y = 0; y < src.height(); ++y) {
        if (cancel && cancel->load()) break;
        const QRgb *l = line(src, y);
        uchar *o = out.scanLine(y);
        std::fill(e1.begin(), e1.end(), 0.f);
        for (int x = 0; x < src.width(); ++x) {
            if (qAlpha(l[x]) < 128 || !nOpaque) { o[x] = uchar(nOpaque); continue; }
            const float *e = &e0[size_t(x + 1) * 3];
            const int v[3] = {c255(qRed(l[x]) + e[0]), c255(qGreen(l[x]) + e[1]), c255(qBlue(l[x]) + e[2])};
            const int idx = nearest(v[0], v[1], v[2]);
            o[x] = uchar(idx);
            if (dither > 0) {
                const int q[3] = {qRed(pal[idx]), qGreen(pal[idx]), qBlue(pal[idx])};
                for (int c = 0; c < 3; ++c) {
                    const float er = float((v[c] - q[c]) * dither);
                    e0[size_t(x + 2) * 3 + c] += er * 7 / 16;
                    e1[size_t(x) * 3 + c] += er * 3 / 16;
                    e1[size_t(x + 1) * 3 + c] += er * 5 / 16;
                    e1[size_t(x + 2) * 3 + c] += er / 16;
                }
            }
        }
        std::swap(e0, e1);
    }
    return out;
}

// ================================================================ catálogo
static QVector<Effect> buildEffects() {
    QVector<Effect> v;
    auto add = [&](Effect e) { v << e; };
    const QStringList edges{"Clamp", "Wrap", "Reflect", "Transparent"};

    // ------------------------------------------------------------- ajustes
    add({"Auto-Level", "", "fx-autolevel", "Ctrl+Shift+L", {},
         [](const EffectCtx &c) -> std::shared_ptr<void> {
             quint64 h[3][256] = {}, n = 0;
             for (int y = c.sel.top(); y <= c.sel.bottom(); ++y)
                 for (int x = c.sel.left(); x <= c.sel.right(); ++x) {
                     const QRgb p = line(c.src, y)[x];
                     if (!qAlpha(p)) continue;
                     ++h[0][qRed(p)]; ++h[1][qGreen(p)]; ++h[2][qBlue(p)]; ++n;
                 }
             auto l = std::make_shared<Lut>();
             for (int ch = 0; ch < 3; ++ch) {
                 int lo = 0, hi = 255;
                 quint64 acc = 0;
                 while (lo < 255 && (acc += h[ch][lo]) <= n / 200) ++lo;
                 acc = 0;
                 while (hi > 0 && (acc += h[ch][hi]) <= n / 200) --hi;
                 for (int i = 0; i < 256; ++i)
                     l->v[ch][i] = uchar(hi > lo ? c255((i - lo) * 255.0 / (hi - lo)) : i);
             }
             return l;
         }, lutRender(), "", false});
    add({"Black and White", "", "fx-bw", "Ctrl+Shift+G", {}, nullptr,
         perPixel([](const EffectCtx &) { return [](QRgb p) { const int g = lum(p); return qRgba(g, g, g, qAlpha(p)); }; }), "", false});
    add({"Brightness / Contrast", "", "fx-brightness", "Ctrl+Shift+T",
         {I("brightness", "Brightness", 0, -100, 100), I("contrast", "Contrast", 0, -100, 100)},
         [](const EffectCtx &c) -> std::shared_ptr<void> {
             auto l = std::make_shared<Lut>();
             const double br = c.i("brightness") * 1.275, ct = c.i("contrast");
             const double k = ct < 0 ? (100 + ct) / 100 : 100 / qMax(0.4, 100 - ct);
             for (int i = 0; i < 256; ++i)
                 l->v[0][i] = l->v[1][i] = l->v[2][i] = uchar(c255((i - 127.5) * k + 127.5 + br));
             return l;
         }, lutRender(), "", false});
    {
        Effect e{"Curves", "", "fx-curves", "Ctrl+Shift+M", {}, nullptr, nullptr, "curves", false};
        e.prepare = [](const EffectCtx &c) -> std::shared_ptr<void> {
            auto l = std::make_shared<CurveLut>();
            l->luma = !c.p.value("rgb").toBool();
            const char *keys[3] = {"r", "g", "b"};
            for (int k = 0; k < 3; ++k) buildCurve(c.p.value(l->luma ? "l" : keys[k]).toList(), l->v[k]);
            return l;
        };
        e.render = perPixel([](const EffectCtx &c) {
            auto l = std::static_pointer_cast<CurveLut>(c.data);
            return [l](QRgb p) -> QRgb {
                if (!l->luma) return qRgba(l->v[0][qRed(p)], l->v[1][qGreen(p)], l->v[2][qBlue(p)], qAlpha(p));
                const int y = lum(p), dy = l->v[0][y] - y;
                return qRgba(clamp255(qRed(p) + dy), clamp255(qGreen(p) + dy), clamp255(qBlue(p) + dy), qAlpha(p));
            };
        });
        add(e);
    }
    add({"Exposure", "", "fx-exposure", "", {D("exposure", "Exposure", 0, -4, 4)},
         [](const EffectCtx &c) -> std::shared_ptr<void> {
             auto l = std::make_shared<Lut>();
             const double k = std::pow(2, c.d("exposure"));
             for (int i = 0; i < 256; ++i) {
                 const double lin = std::pow(i / 255.0, 2.2) * k;
                 l->v[0][i] = l->v[1][i] = l->v[2][i] = uchar(c255(255 * std::pow(lin, 1 / 2.2)));
             }
             return l;
         }, lutRender(), "", false});
    add({"Highlights / Shadows", "", "fx-highlights", "",
         {I("shadows", "Shadows", 0, -100, 100), I("highlights", "Highlights", 0, -100, 100),
          D("radius", "Radius", 2, 0, 10)},
         [](const EffectCtx &c) -> std::shared_ptr<void> {
             return std::make_shared<QImage>(gaussianBlur(c.src, c.d("radius") * 4, c.cancel));
         },
         [](const EffectCtx &c, const Dst &d, const QRect &r) {
             const QImage &bl = *static_cast<QImage *>(c.data.get());
             const double sh = c.i("shadows") / 100.0, hi = c.i("highlights") / 100.0;
             for (int y = r.top(); y <= r.bottom(); ++y)
                 for (int x = r.left(); x <= r.right(); ++x) {
                     const QRgb p = line(c.src, y)[x];
                     const double l = lum(line(bl, y)[x]) / 255.0;
                     const double k = sh * (1 - l) * (1 - l) * 0.9 + hi * l * l * 0.9;
                     auto f = [&](int ch) {
                         const double t = ch / 255.0;
                         return c255(255 * std::pow(t, std::pow(2, -k * 1.5)));
                     };
                     d.row(y)[x] = qRgba(f(qRed(p)), f(qGreen(p)), f(qBlue(p)), qAlpha(p));
                 }
         }, "", false});
    add({"Hue / Saturation", "", "fx-hue", "Ctrl+Shift+U",
         {I("hue", "Hue", 0, -180, 180), I("saturation", "Saturation", 100, 0, 200), I("lightness", "Lightness", 0, -100, 100)},
         nullptr, perPixel([](const EffectCtx &c) {
             const int hue = c.i("hue"), sat = c.i("saturation"), li = c.i("lightness");
             return [=](QRgb p) -> QRgb {
                 double r = qRed(p), g = qGreen(p), b = qBlue(p);
                 if (hue) {
                     const HSV h = toHsv(p);
                     const double l = h.v * (1 - h.s / 2);
                     const double s = (l <= 0 || l >= 1) ? 0 : (h.v - l) / qMin(l, 1 - l);
                     const QRgb q = fromHsl(h.h + hue, s, l, 255);
                     r = qRed(q); g = qGreen(q); b = qBlue(q);
                 }
                 if (sat != 100) {
                     const double y = 0.299 * r + 0.587 * g + 0.114 * b, k = sat / 100.0;
                     r = y + (r - y) * k; g = y + (g - y) * k; b = y + (b - y) * k;
                 }
                 if (li) {
                     const double t = std::abs(li) / 100.0, to = li > 0 ? 255 : 0;
                     r += (to - r) * t; g += (to - g) * t; b += (to - b) * t;
                 }
                 return qRgba(c255(r), c255(g), c255(b), qAlpha(p));
             };
         }), "", false});
    add({"Invert Alpha", "", "fx-invertalpha", "", {}, nullptr,
         perPixel([](const EffectCtx &) { return [](QRgb p) { return p ^ 0xFF000000; }; }), "", false});
    add({"Invert Colors", "", "fx-invert", "Ctrl+Shift+I", {}, nullptr,
         perPixel([](const EffectCtx &) { return [](QRgb p) { return p ^ 0x00FFFFFF; }; }), "", false});
    add({"Levels", "", "fx-levels", "Ctrl+L", {}, levelsLut, lutRender(), "levels", false});
    add({"Posterize", "", "fx-posterize", "Ctrl+Shift+P",
         {I("r", "Red", 16, 2, 64), I("g", "Green", 16, 2, 64), I("b", "Blue", 16, 2, 64), B("linked", "Linked", true)},
         [](const EffectCtx &c) -> std::shared_ptr<void> {
             auto l = std::make_shared<Lut>();
             const char *k[3] = {"r", "g", "b"};
             for (int ch = 0; ch < 3; ++ch) {
                 const int n = c.i(k[ch]);
                 for (int i = 0; i < 256; ++i) l->v[ch][i] = uchar(qMin(n - 1, i * n / 256) * 255 / (n - 1));
             }
             return l;
         }, lutRender(), "", false});
    add({"Sepia", "", "fx-sepia", "Ctrl+Shift+E", {I("intensity", "Intensity", 50, 0, 100)}, nullptr,
         perPixel([](const EffectCtx &c) {
             const double t = c.i("intensity") / 100.0;
             return [t](QRgb p) {
                 const double y = lum(p) / 255.0;
                 return qRgba(c255(255 * std::pow(y, 1 - 0.36 * t)), c255(255 * y), c255(255 * std::pow(y, 1 + 0.46 * t)), qAlpha(p));
             };
         }), "", false});
    add({"Temperature / Tint", "", "fx-temperature", "",
         {I("temperature", "Temperature", 0, -100, 100), I("tint", "Tint", 0, -100, 100)},
         [](const EffectCtx &c) -> std::shared_ptr<void> {
             auto l = std::make_shared<Lut>();
             const double t = c.i("temperature") / 100.0, n = c.i("tint") / 100.0;
             const double k[3] = {1 + 0.3 * t + 0.1 * n, 1 - 0.25 * n, 1 - 0.3 * t + 0.1 * n};
             for (int ch = 0; ch < 3; ++ch)
                 for (int i = 0; i < 256; ++i) l->v[ch][i] = uchar(c255(i * k[ch]));
             return l;
         }, lutRender(), "", false});

    // ------------------------------------------------------------ Artistic
    {
        Effect e{"Ink Sketch", "Artistic", "", "", {I("ink", "Ink Outline", 50, 0, 99), I("coloring", "Coloring", 50, 0, 100)}, nullptr, nullptr, "", false};
        add(fullEffect(e, [](const EffectCtx &c) {
            const QImage soft = gaussianBlur(c.src, 3, c.cancel), fine = gaussianBlur(c.src, 1.2, c.cancel);
            QImage o = c.src.copy();
            const double col = c.i("coloring") / 100.0, ink = c.i("ink") / 100.0;
            uchar *bits = o.bits(); const qsizetype bpl = o.bytesPerLine();
            parallelRows(0, o.height(), [&](int a, int b) {
                for (int y = a; y < b; ++y) {
                    QRgb *d = reinterpret_cast<QRgb *>(bits + y * bpl);
                    for (int x = 0; x < o.width(); ++x) {
                        const QRgb s = line(soft, y)[x], p = line(c.src, y)[x];
                        const QRgb base = blendPixel(BlendMode::Screen, p | 0xFF000000, s | 0xFF000000);
                        const double yv = lum(base);
                        const double edge = (lum(line(fine, y)[x]) - lum(p)) * (1 + 5 * ink) - 28 * (1 - ink);
                        const double k = 1 - qBound(0., edge / 28, 1.);
                        auto f = [&](int ch) { return c255((yv + (ch - yv) * col * 1.2) * k); };
                        d[x] = qRgba(f(qRed(base)), f(qGreen(base)), f(qBlue(base)), qAlpha(p));
                    }
                }
            });
            return o;
        }));
    }
    add({"Oil Painting", "Artistic", "", "", {I("size", "Brush Size", 3, 1, 8), I("coarse", "Coarseness", 50, 3, 255)}, nullptr,
         [](const EffectCtx &c, const Dst &d, const QRect &r) {
             const int rad = c.i("size"), lv = c.i("coarse");
             std::vector<int> cnt(size_t(lv + 1)), R(cnt), G(cnt), Bl(cnt), Al(cnt);
             for (int y = r.top(); y <= r.bottom() && !c.cancelled(); ++y)
                 for (int x = r.left(); x <= r.right(); ++x) {
                     for (auto *vv : {&cnt, &R, &G, &Bl, &Al}) std::fill(vv->begin(), vv->end(), 0);
                     for (int yy = qMax(0, y - rad); yy <= qMin(c.src.height() - 1, y + rad); ++yy)
                         for (int xx = qMax(0, x - rad); xx <= qMin(c.src.width() - 1, x + rad); ++xx) {
                             const QRgb p = line(c.src, yy)[xx];
                             const size_t k = size_t(div255(lum(p) * lv));
                             ++cnt[k]; R[k] += qRed(p); G[k] += qGreen(p); Bl[k] += qBlue(p); Al[k] += qAlpha(p);
                         }
                     const size_t k = size_t(std::max_element(cnt.begin(), cnt.end()) - cnt.begin());
                     d.row(y)[x] = qRgba(R[k] / cnt[k], G[k] / cnt[k], Bl[k] / cnt[k], Al[k] / cnt[k]);
                 }
         }, "", false});
    {
        Effect e{"Pencil Sketch", "Artistic", "", "", {I("tip", "Pencil Tip Size", 2, 1, 20), I("range", "Range", 0, -20, 20)}, nullptr, nullptr, "", false};
        add(fullEffect(e, [](const EffectCtx &c) {
            QImage inv = c.src.copy();
            inv.invertPixels(QImage::InvertRgb);
            inv = gaussianBlur(inv, c.i("tip") * 0.8 + 0.3, c.cancel);
            QImage o = c.src.copy();
            const int range = c.i("range") * 3;
            for (int y = 0; y < o.height() && !c.cancelled(); ++y) {
                QRgb *d = reinterpret_cast<QRgb *>(o.scanLine(y));
                for (int x = 0; x < o.width(); ++x) {
                    const int g = lum(d[x]), i = clamp255(lum(line(inv, y)[x]) - range);
                    const int k = i == 255 ? 255 : qMin(255, g * 255 / (255 - i));
                    d[x] = qRgba(k, k, k, qAlpha(d[x]));
                }
            }
            return o;
        }));
    }

    // --------------------------------------------------------------- Blurs
    {
        Effect e{"Bokeh", "Blurs", "", "", {D("radius", "Radius", 10, 0, 100, 1), D("gamma", "Gamma Exponent", 2.2, 1, 6)}, nullptr, nullptr, "", false};
        add(fullEffect(e, [](const EffectCtx &c) { return discBlur(c.src, c.d("radius"), c.d("gamma"), c); }));
    }
    add({"Fragment", "Blurs", "", "", {I("count", "Fragment Count", 4, 2, 50), I("distance", "Distance", 8, 0, 100), A("angle", "Rotation", 0)}, nullptr,
         [](const EffectCtx &c, const Dst &d, const QRect &r) {
             const int n = c.i("count");
             QVector<QPoint> off;
             for (int k = 0; k < n; ++k) {
                 const double a = c.d("angle") * M_PI / 180 + 2 * M_PI * k / n;
                 off << QPoint(qRound(std::cos(a) * c.i("distance")), qRound(-std::sin(a) * c.i("distance")));
             }
             for (int y = r.top(); y <= r.bottom() && !c.cancelled(); ++y)
                 for (int x = r.left(); x <= r.right(); ++x) {
                     Acc acc;
                     for (const QPoint &o : off) {
                         const QPoint q(x + o.x(), y + o.y());
                         if (c.src.rect().contains(q)) acc.add(line(c.src, q.y())[q.x()]);
                     }
                     d.row(y)[x] = acc.get();
                 }
         }, "", false});
    {
        Effect e{"Gaussian Blur", "Blurs", "", "", {D("radius", "Radius", 2, 0, 300, 1)}, nullptr, nullptr, "", false};
        add(fullEffect(e, [](const EffectCtx &c) { return gaussianBlur(c.src, c.d("radius") / 2.5, c.cancel); }));
    }
    const Param medianR = I("radius", "Radius", 10, 1, 200);
    auto median = [](const EffectCtx &c, const Dst &d, const QRect &r) {
        const double pc = c.i("percentile");
        localHist(c, d, r, c.i("radius"), [pc](QRgb p, const Hist &h) {
            if (!h.n) return p;
            return qRgba(percentile(h.r, h.n, pc), percentile(h.g, h.n, pc), percentile(h.b, h.n, pc), qAlpha(p));
        });
    };
    add({"Median", "Blurs", "", "", {medianR, I("percentile", "Percentile", 50, 0, 100)}, nullptr, median, "", false});
    add({"Motion Blur", "Blurs", "", "", {A("angle", "Angle", 25), B("centered", "Centered", true), I("distance", "Distance", 10, 1, 200)}, nullptr,
         [](const EffectCtx &c, const Dst &d, const QRect &r) {
             const double a = c.d("angle") * M_PI / 180, dist = c.i("distance");
             const double dx = std::cos(a), dy = -std::sin(a), st = c.b("centered") ? -dist / 2 : 0;
             const int n = int(dist) + 1;
             for (int y = r.top(); y <= r.bottom() && !c.cancelled(); ++y)
                 for (int x = r.left(); x <= r.right(); ++x) {
                     Acc acc;
                     for (int k = 0; k < n; ++k) {
                         const double t = st + dist * k / qMax(1, n - 1);
                         const double sx = x + .5 + dx * t, sy = y + .5 + dy * t;
                         if (sx >= 0 && sy >= 0 && sx < c.src.width() && sy < c.src.height()) acc.add(sample(c.src, sx, sy));
                     }
                     d.row(y)[x] = acc.get();
                 }
         }, "", false});
    add({"Radial Blur", "Blurs", "", "", {D("angle", "Angle", 2, 0, 360), P("center", "Center"), I("quality", "Quality", 2, 1, 5)}, nullptr,
         [](const EffectCtx &c, const Dst &d, const QRect &r) {
             const QPointF o = c.center("center");
             const double ang = c.d("angle") * M_PI / 180;
             for (int y = r.top(); y <= r.bottom() && !c.cancelled(); ++y)
                 for (int x = r.left(); x <= r.right(); ++x) {
                     const double dx = x + .5 - o.x(), dy = y + .5 - o.y();
                     const int n = qBound(1, int(std::hypot(dx, dy) * ang * c.i("quality") / 2), 64 * c.i("quality"));
                     Acc acc;
                     for (int k = 0; k <= n; ++k) {
                         const double a = ang * (double(k) / n - .5), ca = std::cos(a), sa = std::sin(a);
                         const double sx = o.x() + dx * ca - dy * sa, sy = o.y() + dx * sa + dy * ca;
                         if (sx >= 0 && sy >= 0 && sx < c.src.width() && sy < c.src.height()) acc.add(sample(c.src, sx, sy));
                     }
                     d.row(y)[x] = acc.get();
                 }
         }, "", false});
    {
        Effect e{"Square Blur", "Blurs", "", "", {I("radius", "Radius", 5, 0, 200)}, nullptr, nullptr, "", false};
        add(fullEffect(e, [](const EffectCtx &c) {
            const int rad = c.i("radius");
            if (!rad) return c.src;
            auto pass = [&](const FImg &f) {
                FImg o{f.w, f.h, std::vector<float>(f.d.size())};
                parallelRows(0, f.h, [&](int a, int b) {
                    for (int y = a; y < b && !c.cancelled(); ++y) {
                        auto at = [&](int x) { return f.row(y) + size_t(qBound(0, x, f.w - 1)) * 4; };
                        double s[4] = {0, 0, 0, 0};
                        for (int k = -rad; k <= rad; ++k) for (int q = 0; q < 4; ++q) s[q] += at(k)[q];
                        for (int x = 0; x < f.w; ++x)
                            for (int q = 0; q < 4; ++q) {
                                o.row(y)[x * 4 + q] = float(qMax(0., s[q] / (2 * rad + 1)));
                                s[q] += at(x + rad + 1)[q] - at(x - rad)[q];
                            }
                    }
                });
                return o;
            };
            return fromF(transpose(pass(transpose(pass(toF(c.src))))));
        }));
    }
    add({"Surface Blur", "Blurs", "", "", {I("radius", "Radius", 6, 1, 100), I("threshold", "Threshold", 15, 1, 100)}, nullptr,
         [](const EffectCtx &c, const Dst &d, const QRect &r) {
             const int th = qMax(1, c.i("threshold") * 255 / 100);
             localHist(c, d, r, c.i("radius"), [th](QRgb p, const Hist &h) {
                 if (!h.n) return p;
                 auto f = [&](const int *hh, int v) {
                     qint64 s = 0, w = 0;
                     for (int i = qMax(0, v - th); i <= qMin(255, v + th); ++i) {
                         const qint64 k = qint64(hh[i]) * (th + 1 - std::abs(i - v));
                         w += k; s += k * i;
                     }
                     return w ? int((s + w / 2) / w) : v;
                 };
                 return qRgba(f(h.r, qRed(p)), f(h.g, qGreen(p)), f(h.b, qBlue(p)), qAlpha(p));
             });
         }, "", false});
    {
        Effect e{"Unfocus", "Blurs", "", "", {I("radius", "Radius", 4, 1, 200)}, nullptr, nullptr, "", false};
        add(fullEffect(e, [](const EffectCtx &c) { return discBlur(c.src, c.i("radius"), 1, c); }));
    }
    add({"Zoom Blur", "Blurs", "", "", {I("amount", "Zoom Amount", 10, 0, 100), P("center", "Center"), I("quality", "Quality", 3, 1, 5)}, nullptr,
         [](const EffectCtx &c, const Dst &d, const QRect &r) {
             const QPointF o = c.center("center");
             const double amt = c.i("amount") / 100.0;
             for (int y = r.top(); y <= r.bottom() && !c.cancelled(); ++y)
                 for (int x = r.left(); x <= r.right(); ++x) {
                     const double dx = x + .5 - o.x(), dy = y + .5 - o.y();
                     const int n = qBound(1, int(std::hypot(dx, dy) * amt * c.i("quality") / 3), 40 * c.i("quality"));
                     Acc acc;
                     for (int k = 0; k <= n; ++k) {
                         const double s = 1 - amt * k / n;
                         acc.add(sample(c.src, o.x() + dx * s, o.y() + dy * s));
                     }
                     d.row(y)[x] = acc.get();
                 }
         }, "", false});

    // --------------------------------------------------------------- Color
    {
        Effect e{"Quantize", "Color", "", "", {I("colors", "Palette Size", 16, 2, 256), I("dither", "Dithering", 100, 0, 100)}, nullptr, nullptr, "", false};
        add(fullEffect(e, [](const EffectCtx &c) {
            return toArgb(quantizeImage(c.src, c.i("colors"), c.i("dither") / 100.0, c.cancel));
        }));
    }

    // ------------------------------------------------------------- Distort
    add({"Bulge", "Distort", "", "", {I("amount", "Bulge", 45, -200, 100), P("center", "Center")}, nullptr,
         warp([](const EffectCtx &c) {
             const QPointF o = c.center("center");
             const double R = qMin(c.sel.width(), c.sel.height()) / 2.0, amt = c.i("amount") / 100.0;
             return [=](QPointF p) {
                 const QPointF v = p - o;
                 const double t = std::hypot(v.x(), v.y()) / R;
                 if (t >= 1) return p;
                 const double k = 1 - amt * (1 - t) * (1 - t);
                 return QPointF(o + v * k);
             };
         }), "", false});
    {
        Effect e{"Crystalize", "Distort", "", "", {I("size", "Cell Size", 8, 2, 250), Seed()}, nullptr, nullptr, "", false};
        add(fullEffect(e, [](const EffectCtx &c) {
            const int cs = c.i("size"), w = c.src.width(), h = c.src.height();
            const int gw = w / cs + 3, gh = h / cs + 3;
            const uint seed = uint(c.i("seed"));
            std::vector<int> id(size_t(w) * h);
            parallelRows(0, h, [&](int a, int b) {
                for (int y = a; y < b && !c.cancelled(); ++y)
                    for (int x = 0; x < w; ++x) {
                        const int gx = x / cs, gy = y / cs;
                        double bd = 1e18; int bi = 0;
                        for (int j = gy - 1; j <= gy + 1; ++j)
                            for (int i = gx - 1; i <= gx + 1; ++i) {
                                const double px = (i + rnd(uint(i + 9), uint(j + 9), seed)) * cs, py = (j + rnd(uint(i + 9), uint(j + 9), seed + 1)) * cs;
                                const double dd = (px - x) * (px - x) + (py - y) * (py - y);
                                if (dd < bd) { bd = dd; bi = (j + 1) * gw + i + 1; }
                            }
                        id[size_t(y) * w + x] = bi;
                    }
            });
            std::vector<Acc> acc(size_t(gw) * gh);
            QImage o = c.src.copy();
            if (c.cancelled()) return o;
            for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) acc[size_t(id[size_t(y) * w + x])].add(line(c.src, y)[x]);
            for (int y = 0; y < h; ++y) {
                QRgb *d = reinterpret_cast<QRgb *>(o.scanLine(y));
                for (int x = 0; x < w; ++x) d[x] = acc[size_t(id[size_t(y) * w + x])].get();
            }
            return o;
        }));
    }
    add({"Dents", "Distort", "", "",
         {D("scale", "Scale", 25, 1, 200), D("refraction", "Refraction", 50, 0, 200), D("roughness", "Roughness", 10, 0, 100),
          D("tension", "Tension", 10, 0, 100), I("quality", "Quality", 2, 1, 5), Seed()}, nullptr,
         warp([](const EffectCtx &c) {
             const double sc = c.d("scale"), rf = c.d("refraction") / 100 * sc * 0.6, ro = c.d("roughness") / 100;
             const double te = c.d("tension") / 10 * 0.5;
             const uint seed = uint(c.i("seed"));
             return [=](QPointF p) {
                 const double n = fbm(p.x() / sc, p.y() / sc, ro, 4, seed);
                 const double a = n * 2 * M_PI * (1 + te);
                 return QPointF(p.x() + std::cos(a) * rf * std::fabs(n) * 2, p.y() + std::sin(a) * rf * std::fabs(n) * 2);
             };
         }, Edge::Reflect), "", false});
    add({"Frosted Glass", "Distort", "", "",
         {D("max", "Maximum Scatter Radius", 3, 0, 200, 1), D("min", "Minimum Scatter Radius", 0, 0, 200, 1), I("smooth", "Smoothness", 2, 1, 8), Seed()}, nullptr,
         [](const EffectCtx &c, const Dst &d, const QRect &r) {
             const double mx = c.d("max"), mn = qMin(mx, c.d("min"));
             const int n = c.i("smooth");
             const uint seed = uint(c.i("seed")) * 131;
             for (int y = r.top(); y <= r.bottom() && !c.cancelled(); ++y)
                 for (int x = r.left(); x <= r.right(); ++x) {
                     Acc acc;
                     for (int k = 0; k < n * n; ++k) {
                         const double a = rnd(uint(x), uint(y), seed + uint(k) * 2) * 2 * M_PI;
                         const double u = rnd(uint(x), uint(y), seed + uint(k) * 2 + 1);
                         const double rr = std::sqrt(mn * mn + u * (mx * mx - mn * mn));
                         acc.add(sample(c.src, x + .5 + std::cos(a) * rr, y + .5 + std::sin(a) * rr));
                     }
                     d.row(y)[x] = acc.get();
                 }
         }, "", false});
    {
        Effect e{"Morphology", "Distort", "", "", {C("mode", "Mode", {"Dilate", "Erode"}), I("w", "Width", 3, 1, 100), I("h", "Height", 3, 1, 100)}, nullptr, nullptr, "", false};
        add(fullEffect(e, [](const EffectCtx &c) {
            const bool dil = c.i("mode") == 0;
            auto pick = [dil](QRgb a, QRgb b) {
                QRgb o = 0;
                for (int sft = 0; sft < 32; sft += 8) {
                    const uint x = (a >> sft) & 255, y = (b >> sft) & 255;
                    o |= (dil ? qMax(x, y) : qMin(x, y)) << sft;
                }
                return o;
            };
            QImage t = c.src.copy(), o = c.src.copy();
            const int rw = c.i("w") / 2, rh = c.i("h") / 2, w = t.width(), h = t.height();
            uchar *tb = t.bits(), *ob = o.bits();
            const qsizetype bpl = t.bytesPerLine();
            parallelRows(0, h, [&](int a, int b) {
                for (int y = a; y < b && !c.cancelled(); ++y)
                    for (int x = 0; x < w; ++x) {
                        QRgb v0 = line(c.src, y)[x];
                        for (int k = qMax(0, x - rw); k <= qMin(w - 1, x + rw); ++k) v0 = pick(v0, line(c.src, y)[k]);
                        reinterpret_cast<QRgb *>(tb + y * bpl)[x] = v0;
                    }
            });
            parallelRows(0, h, [&](int a, int b) {
                for (int y = a; y < b && !c.cancelled(); ++y) {
                    QRgb *d = reinterpret_cast<QRgb *>(ob + y * bpl);
                    memcpy(d, tb + y * bpl, size_t(w) * 4);
                    for (int k = qMax(0, y - rh); k <= qMin(h - 1, y + rh); ++k) {
                        const QRgb *s = reinterpret_cast<const QRgb *>(tb + k * bpl);
                        for (int x = 0; x < w; ++x) d[x] = pick(d[x], s[x]);
                    }
                }
            });
            return o;
        }));
    }
    add({"Pixelate", "Distort", "", "", {I("size", "Cell Size", 2, 1, 200)}, nullptr,
         [](const EffectCtx &c, const Dst &d, const QRect &r) {
             const int cs = c.i("size");
             for (int cy = r.top() / cs; cy <= r.bottom() / cs && !c.cancelled(); ++cy)
                 for (int cx = r.left() / cs; cx <= r.right() / cs; ++cx) {
                     const QRect cell = QRect(cx * cs, cy * cs, cs, cs) & c.src.rect();
                     Acc acc;
                     for (int y = cell.top(); y <= cell.bottom(); ++y)
                         for (int x = cell.left(); x <= cell.right(); ++x) acc.add(line(c.src, y)[x]);
                     const QRgb v0 = acc.get();
                     const QRect w = cell & r;
                     for (int y = w.top(); y <= w.bottom(); ++y)
                         for (int x = w.left(); x <= w.right(); ++x) d.row(y)[x] = v0;
                 }
         }, "", false});
    add({"Polar Inversion", "Distort", "", "", {D("amount", "Amount", 2, -4, 4), P("center", "Offset"), C("edge", "Edge Behavior", edges, 1), I("quality", "Quality", 2, 1, 5)}, nullptr,
         warp([](const EffectCtx &c) {
             const QPointF o = c.center("center");
             const double R = qMin(c.sel.width(), c.sel.height()) / 2.0, amt = c.d("amount");
             return [=](QPointF p) {
                 const QPointF v = p - o;
                 const double l2 = qMax(1e-6, v.x() * v.x() + v.y() * v.y());
                 return QPointF(o + v * (1 + amt * (R * R / l2 - 1) / 2));
             };
         }), "", false});
    add({"Tile Reflection", "Distort", "", "", {A("angle", "Angle", 30), D("size", "Tile Size", 40, 1, 800), D("curve", "Curvature", 8, -100, 100), I("quality", "Quality", 2, 1, 5)}, nullptr,
         warp([](const EffectCtx &c) {
             const double a = c.d("angle") * M_PI / 180, ca = std::cos(a), sa = std::sin(a);
             const double k = M_PI / c.d("size"), in = c.d("curve") * c.d("curve") / 10 * (c.d("curve") < 0 ? -1 : 1);
             const QPointF o = QRectF(c.sel).center();
             return [=](QPointF p) {
                 const double i = p.x() - o.x(), j = p.y() - o.y();
                 double s = ca * i + sa * j, t = -sa * i + ca * j;
                 s += in * std::tan(qBound(-1.5, std::remainder(s * k, M_PI), 1.5));
                 t += in * std::tan(qBound(-1.5, std::remainder(t * k, M_PI), 1.5));
                 return QPointF(o.x() + ca * s - sa * t, o.y() + sa * s + ca * t);
             };
         }, Edge::Wrap), "", false});
    add({"Twist", "Distort", "", "", {D("amount", "Amount", 30, -200, 200), D("size", "Size", 1, 0.01, 2), P("center", "Center"), I("quality", "Quality", 2, 1, 5)}, nullptr,
         warp([](const EffectCtx &c) {
             const QPointF o = c.center("center");
             const double R = qMin(c.sel.width(), c.sel.height()) / 2.0 * c.d("size"), tw = c.d("amount");
             return [=](QPointF p) {
                 const QPointF v = p - o;
                 const double rr = std::hypot(v.x(), v.y()), t = 1 - rr / R;
                 if (t <= 0) return p;
                 const double a = t * t * t * tw * M_PI / 50 * 2, ca = std::cos(a), sa = std::sin(a);
                 return QPointF(o.x() + v.x() * ca - v.y() * sa, o.y() + v.x() * sa + v.y() * ca);
             };
         }), "", false});

    // --------------------------------------------------------------- Noise
    add({"Add Noise", "Noise", "", "", {I("intensity", "Intensity", 64, 0, 100), I("sat", "Color Saturation", 100, 0, 400), D("coverage", "Coverage", 100, 0, 100), Seed()}, nullptr,
         [](const EffectCtx &c, const Dst &d, const QRect &r) {
             const double in = c.i("intensity") * 0.9, sat = c.i("sat") / 100.0, cov = c.d("coverage") / 100;
             const uint seed = uint(c.i("seed")) * 7919;
             auto gauss = [&](int x, int y, uint k) {
                 const double u = qMax(1e-9, rnd(uint(x), uint(y), seed + k)), w = rnd(uint(x), uint(y), seed + k + 1);
                 return std::sqrt(-2 * std::log(u)) * std::cos(2 * M_PI * w);
             };
             for (int y = r.top(); y <= r.bottom() && !c.cancelled(); ++y)
                 for (int x = r.left(); x <= r.right(); ++x) {
                     const QRgb p = line(c.src, y)[x];
                     if (rnd(uint(x), uint(y), seed + 99) >= cov) { d.row(y)[x] = p; continue; }
                     const double nr = gauss(x, y, 1) * in, ng = gauss(x, y, 3) * in, nb = gauss(x, y, 5) * in;
                     const double l = 0.299 * nr + 0.587 * ng + 0.114 * nb;
                     d.row(y)[x] = qRgba(c255(qRed(p) + l + (nr - l) * sat), c255(qGreen(p) + l + (ng - l) * sat),
                                         c255(qBlue(p) + l + (nb - l) * sat), qAlpha(p));
                 }
         }, "", false});
    add({"Reduce Noise", "Noise", "", "", {I("radius", "Radius", 10, 1, 200), D("strength", "Strength", 0.4, 0, 1)}, nullptr,
         [](const EffectCtx &c, const Dst &d, const QRect &r) {
             const double st = c.d("strength");
             localHist(c, d, r, c.i("radius"), [st](QRgb p, const Hist &h) {
                 if (!h.n) return p;
                 auto f = [&](const int *hh, int v0) {
                     const int m = percentile(hh, h.n, 50);
                     const double k = st * qMax(0., 1 - std::abs(m - v0) / 75.0);
                     return c255(v0 + (m - v0) * k);
                 };
                 return qRgba(f(h.r, qRed(p)), f(h.g, qGreen(p)), f(h.b, qBlue(p)), qAlpha(p));
             });
         }, "", false});

    // -------------------------------------------------------------- Object
    {
        Effect e{"Drop Shadow", "Object", "", "",
                 {K("color", "Color", 0xFF000000), I("opacity", "Opacity", 60, 0, 100), D("blur", "Blur Radius", 6, 0, 100, 1),
                  I("spread", "Spread", 0, 0, 50), I("x", "Offset X", 4, -200, 200), I("y", "Offset Y", 4, -200, 200),
                  B("only", "Shadow Only", false)}, nullptr, nullptr, "", false};
        add(fullEffect(e, [](const EffectCtx &c) {
            const QRgb col = c.p.value("color").toUInt() & 0xFFFFFF;
            QImage sh(c.src.size(), QImage::Format_ARGB32);
            sh.fill(col);
            const int ox = c.i("x"), oy = c.i("y"), sp = c.i("spread");
            for (int y = 0; y < sh.height() && !c.cancelled(); ++y) {
                QRgb *d = reinterpret_cast<QRgb *>(sh.scanLine(y));
                for (int x = 0; x < sh.width(); ++x) {
                    int a = 0;
                    if (!sp) { if (sh.rect().contains(x - ox, y - oy)) a = qAlpha(line(c.src, y - oy)[x - ox]); }
                    else for (int j = -sp; j <= sp && a < 255; ++j)
                        for (int i = -sp; i <= sp && a < 255; ++i)
                            if (i * i + j * j <= sp * sp && sh.rect().contains(x - ox + i, y - oy + j))
                                a = qMax(a, qAlpha(line(c.src, y - oy + j)[x - ox + i]));
                    d[x] = withAlpha(col, a);
                }
            }
            sh = gaussianBlur(sh, c.d("blur") / 2.5, c.cancel);
            QImage o = newImage(sh.size(), kTransparent);
            blendImage(o, sh, {}, BlendMode::Normal, c.i("opacity") * 255 / 100);
            if (!c.b("only")) blendImage(o, c.src, {});
            return o;
        }));
    }

    // --------------------------------------------------------------- Photo
    {
        Effect e{"Glow", "Photo", "", "", {I("radius", "Radius", 6, 1, 20), I("brightness", "Brightness", 10, -100, 100), I("contrast", "Contrast", 10, -100, 100)}, nullptr, nullptr, "", false};
        add(fullEffect(e, [](const EffectCtx &c) {
            QImage bl = gaussianBlur(c.src, c.i("radius") / 2.5, c.cancel);
            const double k = std::pow(2, c.i("contrast") / 50.0), br = c.i("brightness");
            QImage o = c.src.copy();
            for (int y = 0; y < o.height() && !c.cancelled(); ++y) {
                QRgb *d = reinterpret_cast<QRgb *>(o.scanLine(y));
                for (int x = 0; x < o.width(); ++x) {
                    const QRgb b = line(bl, y)[x];
                    auto f = [&](int s, int g) { g = c255((g - 127.5) * k + 127.5 + br); return s + g - div255(s * g); };
                    d[x] = qRgba(f(qRed(d[x]), qRed(b)), f(qGreen(d[x]), qGreen(b)), f(qBlue(d[x]), qBlue(b)), qAlpha(d[x]));
                }
            }
            return o;
        }));
    }
    add({"Red Eye Removal", "Photo", "", "", {I("tolerance", "Tolerance", 70, 0, 100), I("sat", "Saturation Percentage", 90, 0, 100)}, nullptr,
         perPixel([](const EffectCtx &c) {
             const double tol = c.i("tolerance"), sat = c.i("sat") / 100.0;
             return [=](QRgb p) -> QRgb {
                 const HSV h = toHsv(p);
                 const double hue = h.h > 180 ? h.h - 360 : h.h;
                 if (std::fabs(hue) > tol * 0.6 || h.s < 0.35 || qRed(p) < 50) return p;
                 const double l = lum(p) * (1 - 0.35 * sat);
                 return qRgba(c255(l + (qRed(p) - l) * (1 - sat)), c255(l + (qGreen(p) - l) * (1 - sat)),
                              c255(l + (qBlue(p) - l) * (1 - sat)), qAlpha(p));
             };
         }), "", false});
    {
        Effect e{"Sharpen", "Photo", "", "", {I("amount", "Amount", 2, 1, 20)}, nullptr, nullptr, "", false};
        add(fullEffect(e, [](const EffectCtx &c) {
            const double am = c.i("amount");
            const QImage bl = gaussianBlur(c.src, 0.8 + am * 0.1, c.cancel);
            QImage o = c.src.copy();
            const double k = 0.35 * am;
            for (int y = 0; y < o.height() && !c.cancelled(); ++y) {
                QRgb *d = reinterpret_cast<QRgb *>(o.scanLine(y));
                for (int x = 0; x < o.width(); ++x) {
                    const QRgb b = line(bl, y)[x];
                    auto f = [&](int s, int g) { return c255(s + (s - g) * k); };
                    d[x] = qRgba(f(qRed(d[x]), qRed(b)), f(qGreen(d[x]), qGreen(b)), f(qBlue(d[x]), qBlue(b)), qAlpha(d[x]));
                }
            }
            return o;
        }));
    }
    {
        Effect e{"Soften Portrait", "Photo", "", "", {I("softness", "Softness", 5, 0, 10), I("lighting", "Lighting", 0, -20, 20), I("warmth", "Warmth", 10, 0, 20)}, nullptr, nullptr, "", false};
        add(fullEffect(e, [](const EffectCtx &c) {
            const QImage bl = gaussianBlur(c.src, c.i("softness") * 1.2, c.cancel);
            QImage o = c.src.copy();
            const double li = c.i("lighting"), wa = c.i("warmth") / 100.0;
            for (int y = 0; y < o.height() && !c.cancelled(); ++y) {
                QRgb *d = reinterpret_cast<QRgb *>(o.scanLine(y));
                for (int x = 0; x < o.width(); ++x) {
                    const double g = lum(d[x]) + li;
                    const QRgb ov = qRgb(c255(g * (1 + wa)), c255(g), c255(g * (1 - wa)));
                    const QRgb m = blendPixel(BlendMode::Overlay, line(bl, y)[x] | 0xFF000000, ov | 0xFF000000);
                    const QRgb f = lerpPixel(d[x] | 0xFF000000, m, 150);
                    d[x] = withAlpha(f, qAlpha(d[x]));
                }
            }
            return o;
        }));
    }
    add({"Straighten", "Photo", "", "", {D("angle", "Angle", 0, -45, 45)}, nullptr,
         warp([](const EffectCtx &c) {
             const double a = c.d("angle") * M_PI / 180, ca = std::cos(a), sa = std::sin(a);
             const double w = c.sel.width(), h = c.sel.height();
             const double ab = std::fabs(a), z = qMax(std::cos(ab) + std::sin(ab) * h / w, std::cos(ab) + std::sin(ab) * w / h);
             const QPointF o = QRectF(c.sel).center();
             return [=](QPointF p) {
                 const double x = (p.x() - o.x()) / z, y = (p.y() - o.y()) / z;
                 return QPointF(o.x() + x * ca - y * sa, o.y() + x * sa + y * ca);
             };
         }), "", false});
    add({"Vignette", "Photo", "", "", {P("center", "Center"), D("radius", "Radius", 0.5, 0.1, 4), D("density", "Density", 1, 0, 1)}, nullptr,
         [](const EffectCtx &c, const Dst &d, const QRect &r) {
             const QPointF o = c.center("center");
             const double R = qMax(c.sel.width(), c.sel.height()) * c.d("radius"), dn = c.d("density");
             for (int y = r.top(); y <= r.bottom(); ++y)
                 for (int x = r.left(); x <= r.right(); ++x) {
                     const QRgb p = line(c.src, y)[x];
                     const double t = qMin(1., std::hypot(x + .5 - o.x(), y + .5 - o.y()) / R);
                     const double f = std::pow(std::cos(t * M_PI / 2), 1.2), k = 1 - dn + dn * f;
                     auto g = [&](int ch) { return c255(255 * std::pow(std::pow(ch / 255.0, 2.2) * k, 1 / 2.2)); };
                     d.row(y)[x] = qRgba(g(qRed(p)), g(qGreen(p)), g(qBlue(p)), qAlpha(p));
                 }
         }, "", false});

    // -------------------------------------------------------------- Render
    add({"Clouds", "Render", "", "", {I("scale", "Scale", 250, 2, 1000), D("roughness", "Roughness", 0.5, 0, 1), C("blend", "Blend Mode", blendNames()), Seed()}, nullptr,
         [](const EffectCtx &c, const Dst &d, const QRect &r) {
             const double sc = c.i("scale"), ro = c.d("roughness");
             const uint seed = uint(c.i("seed")) * 101;
             for (int y = r.top(); y <= r.bottom() && !c.cancelled(); ++y)
                 for (int x = r.left(); x <= r.right(); ++x) {
                     const double n = fbm((x - c.sel.x()) / sc, (y - c.sel.y()) / sc, ro, 12, seed);
                     const QRgb col = lerpPixel(c.primary, c.secondary, c255((n * 0.9 + 0.5) * 255));
                     d.row(y)[x] = blendPixel(BlendMode(c.i("blend")), line(c.src, y)[x], col);
                 }
         }, "", true});
    add(fractal(true));
    add(fractal(false));
    add({"Turbulence", "Render", "", "", {I("scale", "Scale", 100, 2, 1000), I("octaves", "Octaves", 4, 1, 10), B("fractal", "Fractal Sum", false), B("opaque", "Opaque", true), Seed()}, nullptr,
         [](const EffectCtx &c, const Dst &d, const QRect &r) {
             const double sc = c.i("scale");
             const bool frac = c.b("fractal"), op = c.b("opaque");
             const uint seed = uint(c.i("seed")) * 977;
             for (int y = r.top(); y <= r.bottom() && !c.cancelled(); ++y)
                 for (int x = r.left(); x <= r.right(); ++x) {
                     int v4[4];
                     for (uint ch = 0; ch < 4; ++ch) {
                         double t = 0, am = 1, px = x / sc, py = y / sc;
                         for (int o = 0; o < c.i("octaves"); ++o) {
                             const double n = perlin(px, py, seed + ch * 57 + uint(o));
                             t += (frac ? n : std::fabs(n)) * am;
                             px *= 2; py *= 2; am /= 2;
                         }
                         v4[ch] = c255(frac ? (t + 1) * 127.5 : t * 400);
                     }
                     d.row(y)[x] = qRgba(v4[0], v4[1], v4[2], op ? 255 : v4[3]);
                 }
         }, "", true});

    // ------------------------------------------------------------- Stylize
    add({"Edge Detect", "Stylize", "", "", {A("angle", "Angle", 45)}, nullptr, directional(1), "", false});
    add({"Emboss", "Stylize", "", "", {A("angle", "Angle", 0)}, nullptr, directional(0), "", false});
    add({"Outline", "Stylize", "", "", {I("thickness", "Thickness", 3, 1, 200), I("intensity", "Intensity", 50, 0, 100)}, nullptr,
         [](const EffectCtx &c, const Dst &d, const QRect &r) {
             const double pc = c.i("intensity") / 2.0;
             localHist(c, d, r, c.i("thickness"), [pc](QRgb p, const Hist &h) {
                 if (!h.n) return p;
                 auto f = [&](const int *hh) { return 255 - (percentile(hh, h.n, 50 + pc) - percentile(hh, h.n, 50 - pc)); };
                 return qRgba(f(h.r), f(h.g), f(h.b), qAlpha(p));
             });
         }, "", false});
    add({"Relief", "Stylize", "", "", {A("angle", "Angle", 45)}, nullptr, directional(2), "", false});
    return v;
}

const QVector<Effect> &allEffects() {
    static const QVector<Effect> v = buildEffects();
    return v;
}
const Effect *findEffect(const QString &name) {
    for (const Effect &e : allEffects()) if (e.name == name) return &e;
    return nullptr;
}

// ================================================================ execução
struct EffectRunner::Job {
    Effect fx;
    EffectCtx ctx;
    QImage dst;
    Dst d{};
    QVector<QRect> strips;
    std::unique_ptr<std::atomic<char>[]> done; // 0 = pendente, 1 = pronta, 2 = exibida
    std::atomic<bool> cancel{false}, finished{false};
};

static void mergeStrip(QImage &out, const QImage &src, const QImage &fxImg, const Selection &sel, const QRect &r) {
    for (int y = r.top(); y <= r.bottom(); ++y) {
        QRgb *o = reinterpret_cast<QRgb *>(out.scanLine(y));
        const QRgb *s = line(src, y), *f = line(fxImg, y);
        if (sel.isEmpty()) { memcpy(o + r.x(), f + r.x(), size_t(r.width()) * 4); continue; }
        for (int x = r.left(); x <= r.right(); ++x) o[x] = lerpPixel(s[x], f[x], sel.at(x, y));
    }
}

EffectRunner::EffectRunner(QObject *parent) : QObject(parent) {
    pool_.setMaxThreadCount(2);
    timer_.setInterval(40);
    connect(&timer_, &QTimer::timeout, this, &EffectRunner::poll);
}
EffectRunner::~EffectRunner() {
    cancel();
    pool_.waitForDone();
}

void EffectRunner::start(const Effect &fx, const EffectCtx &ctx, const Selection &sel) {
    cancel();
    sel_ = sel;
    auto j = std::make_shared<Job>();
    j->fx = fx;
    j->ctx = ctx;
    j->ctx.cancel = &j->cancel;
    j->dst = QImage(ctx.src.size(), QImage::Format_ARGB32);
    j->d = {j->dst.bits(), j->dst.bytesPerLine()};
    const QRect r = ctx.sel & ctx.src.rect();
    for (int y = r.top(); y <= r.bottom(); y += 16)
        j->strips << QRect(r.x(), y, r.width(), qMin(16, r.bottom() - y + 1));
    j->done.reset(new std::atomic<char>[size_t(j->strips.size())]);
    for (int i = 0; i < j->strips.size(); ++i) j->done[size_t(i)] = 0;
    job_ = j;
    out_ = ctx.src.copy();
    pool_.start([j] {
        if (j->fx.prepare && !j->cancel) j->ctx.data = j->fx.prepare(j->ctx);
        QVector<int> idx(j->strips.size());
        for (int i = 0; i < idx.size(); ++i) idx[i] = i;
        QtConcurrent::blockingMap(idx, [&](int i) {
            if (j->cancel) return;
            j->fx.render(j->ctx, j->d, j->strips[i]);
            j->done[size_t(i)].store(1, std::memory_order_release);
        });
        j->finished.store(true, std::memory_order_release);
    });
    timer_.start();
}

void EffectRunner::cancel() {
    if (job_) job_->cancel = true;
    job_.reset();
    timer_.stop();
}

void EffectRunner::poll() {
    if (!job_) return;
    auto j = job_;
    const bool fin = j->finished.load(std::memory_order_acquire);
    QRect dirty;
    int shown = 0;
    for (int i = 0; i < j->strips.size(); ++i) {
        char st = j->done[size_t(i)].load(std::memory_order_acquire);
        if (st == 1) {
            mergeStrip(out_, j->ctx.src, j->dst, sel_, j->strips[i]);
            dirty |= j->strips[i];
            j->done[size_t(i)] = st = 2;
        }
        if (st == 2) ++shown;
    }
    if (fin) { job_.reset(); timer_.stop(); }
    if (!dirty.isEmpty()) emit progressed(dirty, shown * 100 / qMax(1, int(j->strips.size())));
    if (fin) emit finished();
}

void EffectRunner::waitForFinished() {
    if (!job_) return;
    pool_.waitForDone();
    poll();
}

QImage runEffect(const Effect &fx, EffectCtx ctx, const Selection &sel) {
    if (fx.prepare) ctx.data = fx.prepare(ctx);
    QImage dst(ctx.src.size(), QImage::Format_ARGB32), out = ctx.src.copy();
    const Dst d{dst.bits(), dst.bytesPerLine()};
    const QRect r = ctx.sel & ctx.src.rect();
    parallelRows(r.top(), r.bottom() + 1, [&](int a, int b) { fx.render(ctx, d, QRect(r.x(), a, r.width(), b - a)); });
    mergeStrip(out, ctx.src, dst, sel, r);
    return out;
}
