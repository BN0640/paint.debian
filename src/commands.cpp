#include "commands.h"
#include "dialogs.h"
#include "effects.h"
#include "fileio.h"

// ================================================================ texto
QStringList splitCommand(const QString &line) {
    QStringList out;
    QString cur;
    bool quoted = false, has = false;
    for (int i = 0; i < line.size(); ++i) {
        const QChar c = line[i];
        if (c == '\\' && i + 1 < line.size() && (line[i + 1] == '"' || line[i + 1] == '\\')) { cur += line[++i]; has = true; }
        else if (c == '"') { quoted = !quoted; has = true; }
        else if (c.isSpace() && !quoted) { if (has) out << cur; cur.clear(); has = false; }
        else { cur += c; has = true; }
    }
    if (has) out << cur;
    return out;
}
QString quoteArg(const QString &s) {
    if (!s.isEmpty() && !s.contains(QRegularExpression(R"([\s"\\])"))) return s;
    QString q = s;
    q.replace('\\', "\\\\").replace('"', "\\\"");
    return '"' + q + '"';
}
QString colorArg(QRgb c) {
    return qAlpha(c) == 255 ? QColor::fromRgb(c).name(QColor::HexRgb).toUpper() : QColor::fromRgba(c).name(QColor::HexArgb).toUpper();
}
static bool parseColor(const QString &s, QRgb *out) {
    QColor c;
    if (s.startsWith('#') && s.size() == 9) { // #AARRGGBB
        bool ok;
        const uint v = s.mid(1).toUInt(&ok, 16);
        if (!ok) return false;
        *out = v;
        return true;
    }
    c = QColor::fromString(s);
    if (!c.isValid()) return false;
    *out = c.rgba();
    return true;
}
static bool parseBool(const QString &s, bool *ok) {
    const QString l = s.toLower();
    *ok = true;
    if (l == "true" || l == "yes" || l == "on" || l == "1") return true;
    if (l == "false" || l == "no" || l == "off" || l == "0") return false;
    *ok = false;
    return false;
}
// Separa "chave=valor" das palavras soltas.
static void splitKv(const QStringList &args, QStringList *pos, QMap<QString, QString> *kv) {
    for (const QString &a : args) {
        const int eq = int(a.indexOf('='));
        if (eq > 0) kv->insert(a.left(eq), a.mid(eq + 1));
        else *pos << a;
    }
}

// ================================================================ operações
QString anchorName(int a) {
    static const char *n[9] = {"top-left", "top", "top-right", "left", "center", "right", "bottom-left", "bottom", "bottom-right"};
    return n[qBound(0, a, 8)];
}
static const char *kResample[] = {"nearest", "bilinear", "bicubic", "lanczos", "fant"};
QString resampleName(Resample r) { return kResample[int(r)]; }

void opCrop(Document *d, const Selection &s) {
    for (Layer &l : d->s.layers) {
        l.img = l.img.copy(s.bounds);
        for (int y = 0; y < l.img.height(); ++y) {
            QRgb *p = reinterpret_cast<QRgb *>(l.img.scanLine(y));
            const uchar *m = s.mask.constScanLine(y);
            for (int x = 0; x < l.img.width(); ++x) {
                if (m[x] == 255) continue;
                const int a = div255(qAlpha(p[x]) * m[x]);
                p[x] = a ? (p[x] & 0xFFFFFF) | uint(a) << 24 : kTransparent;
            }
        }
    }
    d->s.size = s.bounds.size();
    d->s.sel = Selection();
}
void opResize(Document *d, QSize size, double dpi, Resample r) {
    if (size != d->s.size) {
        for (Layer &l : d->s.layers) l.img = resampleImage(l.img, size, r);
        d->s.sel = Selection();
    }
    d->s.size = size;
    d->s.dpi = dpi;
}
void opCanvasSize(Document *d, QSize n, double dpi, int anchor, QRgb bg) {
    const QSize o = d->s.size;
    const QPoint at((n.width() - o.width()) * (anchor % 3) / 2, (n.height() - o.height()) * (anchor / 3) / 2);
    for (int i = 0; i < d->s.layers.size(); ++i) {
        // A camada de fundo é completada com a cor secundária.
        QImage img = newImage(n, i == 0 ? bg : kTransparent);
        const QRect r = QRect(at, o) & img.rect();
        for (int y = r.top(); y <= r.bottom(); ++y)
            memcpy(img.scanLine(y) + r.x() * 4, d->s.layers[i].img.constScanLine(y - at.y()) + (r.x() - at.x()) * 4, size_t(r.width()) * 4);
        d->s.layers[i].img = img;
    }
    d->s.size = n;
    d->s.dpi = dpi;
    d->s.sel = Selection();
}
static void mapImages(Document *d, bool only, const std::function<QImage(const QImage &)> &fn) {
    if (only) { d->layer().img = fn(d->layer().img); return; }
    for (Layer &l : d->s.layers) l.img = fn(l.img);
    d->s.size = d->s.layers[0].img.size();
    d->s.sel = Selection();
}
void opRotate(Document *d, int deg, bool only) {
    deg = ((deg % 360) + 360) % 360;
    if (deg == 180) mapImages(d, only, [](const QImage &i) { return i.mirrored(true, true); });
    else if (deg) mapImages(d, only, [deg](const QImage &i) { return toArgb(i.transformed(QTransform().rotate(deg))); });
}
void opFlip(Document *d, bool h, bool only) {
    mapImages(d, only, [h](const QImage &i) { return i.mirrored(h, !h); });
}
void opFlatten(Document *d) {
    Layer l = d->s.layers[0];
    l.img = d->flattened(d->rect());
    l.name = "Background";
    l.visible = true;
    l.opacity = 255;
    l.mode = BlendMode::Normal;
    d->s.layers = {l};
    d->s.active = 0;
}
void opAddLayer(Document *d) {
    Layer l;
    l.id = d->nextLayerId();
    l.name = QString("Layer %1").arg(d->s.layers.size() + 1);
    l.img = newImage(d->s.size, kTransparent);
    d->s.layers.insert(++d->s.active, l);
}
void opDuplicateLayer(Document *d) {
    Layer l = d->layer();
    l.id = d->nextLayerId();
    l.name += " copy";
    d->s.layers.insert(++d->s.active, l);
}
void opMergeDown(Document *d) {
    if (d->s.active < 1) return;
    const Layer up = d->layer();
    if (up.visible) blendImage(d->s.layers[d->s.active - 1].img, up.img, {}, up.mode, up.opacity);
    d->s.layers.removeAt(d->s.active);
    --d->s.active;
}
void opMoveLayer(Document *d, int from, int to) {
    const int activeId = d->layer().id;
    d->s.layers.move(from, to);
    d->s.active = d->indexOfLayer(activeId);
}
void opErase(Document *d) {
    QImage &img = d->layer().img;
    const Selection s = d->s.sel;
    const QRect r = s.isEmpty() ? d->rect() : s.bounds & d->rect();
    for (int y = r.top(); y <= r.bottom(); ++y) {
        QRgb *l = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = r.left(); x <= r.right(); ++x) {
            const int a = s.isEmpty() ? 0 : div255(qAlpha(l[x]) * (255 - s.at(x, y)));
            l[x] = a ? (l[x] & 0xFFFFFF) | uint(a) << 24 : kTransparent;
        }
    }
    if (!s.isEmpty()) d->s.sel = Selection();
}
void opFill(Document *d, QRgb c) {
    QImage &img = d->layer().img;
    const Selection s = d->s.sel;
    const QRect r = s.isEmpty() ? d->rect() : s.bounds & d->rect();
    for (int y = r.top(); y <= r.bottom(); ++y) {
        QRgb *l = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = r.left(); x <= r.right(); ++x) l[x] = lerpPixel(l[x], c, s.isEmpty() ? 255 : s.at(x, y));
    }
}
void opSelectAll(Document *d) {
    QPainterPath p;
    p.addRect(d->rect());
    d->setSelection(Selection::fromPath(p, false));
}
void opInvertSelection(Document *d) {
    QPainterPath p;
    p.addRect(d->rect());
    d->setSelection(Selection::fromPath(p, false).combined(d->s.sel, SelMode::Subtract, d->rect()));
}
void opEffect(Document *d, const Effect &fx, const QVariantMap &params, const CommandCtx &ctx) {
    EffectCtx c;
    c.src = d->layer().img;
    c.sel = d->s.sel.isEmpty() ? d->rect() : d->s.sel.bounds & d->rect();
    c.p = params;
    c.primary = ctx.primary;
    c.secondary = ctx.secondary;
    d->layer().img = runEffect(fx, c, d->s.sel);
}
QImage opCopy(Document *d, bool merged, QRect *from) {
    Selection s = d->s.sel.clipped(d->rect());
    if (s.isEmpty()) {
        QPainterPath p;
        p.addRect(d->rect());
        s = Selection::fromPath(p, false);
    }
    QImage img = merged ? d->flattened(s.bounds) : d->layer().img.copy(s.bounds);
    for (int y = 0; y < img.height(); ++y) {
        QRgb *l = reinterpret_cast<QRgb *>(img.scanLine(y));
        const uchar *m = s.mask.constScanLine(y);
        for (int x = 0; x < img.width(); ++x) {
            const int a = div255(qAlpha(l[x]) * m[x]);
            l[x] = a ? (l[x] & 0xFFFFFF) | uint(a) << 24 : kTransparent;
        }
    }
    if (from) *from = s.bounds;
    return img;
}
static QString pct(int opacity) { return QString::number(qRound(opacity * 1000 / 255.0) / 10.0); }
QString layerPropsCommand(const Layer &b, const Layer &a, int index, int active) {
    QStringList w{"layer-props"};
    if (index != active) w << QString("layer=%1").arg(index + 1);
    if (a.name != b.name) w << "name=" + quoteArg(a.name);
    if (a.visible != b.visible) w << QString("visible=%1").arg(a.visible ? "true" : "false");
    if (a.opacity != b.opacity) w << "opacity=" + pct(a.opacity);
    if (a.mode != b.mode) w << "blend=" + quoteArg(blendModeName(a.mode).toLower());
    return w.size() > 1 ? w.join(' ') : QString();
}

bool selectionRect(const Selection &s, QRect *r) {
    if (s.isEmpty()) return false;
    for (int y = 0; y < s.mask.height(); ++y) {
        const uchar *m = s.mask.constScanLine(y);
        for (int x = 0; x < s.mask.width(); ++x) if (m[x] != 255) return false;
    }
    *r = s.bounds;
    return true;
}

// ================================================================ efeitos
static QString norm(QString s) { return s.remove("...").remove(' ').remove('/').remove('-').remove('_').toLower(); }
const Effect *findEffectLoose(const QString &name) {
    const QString n = norm(name);
    if (norm(rotateZoomEffect().name) == n) return &rotateZoomEffect();
    for (const Effect &e : allEffects()) if (norm(e.name) == n) return &e;
    return nullptr;
}
// Valores de curvas e níveis: listas JSON; pontos viram pares [x, y].
static QJsonValue toJson(const QVariant &v) {
    if (v.typeId() == QMetaType::QPointF || v.typeId() == QMetaType::QPoint) {
        const QPointF p = v.toPointF();
        return QJsonArray{p.x(), p.y()};
    }
    if (v.typeId() == QMetaType::QVariantList) {
        QJsonArray a;
        for (const QVariant &x : v.toList()) a << toJson(x);
        return a;
    }
    return QJsonValue::fromVariant(v);
}
static QVariant fromJson(const QJsonValue &v, bool pairsArePoints) {
    if (!v.isArray()) return v.toVariant();
    const QJsonArray a = v.toArray();
    if (pairsArePoints && a.size() == 2 && a[0].isDouble() && a[1].isDouble()) return QPointF(a[0].toDouble(), a[1].toDouble());
    QVariantList l;
    for (const QJsonValue &x : a) l << fromJson(x, pairsArePoints);
    return l;
}
static QString num(double v) { return QString::number(v, 'g', 10); }

QString effectCommand(const Effect &fx, const QVariantMap &params) {
    QStringList w{"effect", quoteArg(fx.name)};
    if (!fx.dialog.isEmpty()) {
        for (auto it = params.begin(); it != params.end(); ++it) {
            const QVariant &v = it.value();
            QString s;
            if (v.typeId() == QMetaType::Bool) s = v.toBool() ? "true" : "false";
            else if (v.typeId() == QMetaType::QVariantList) s = QString::fromUtf8(QJsonDocument(toJson(v).toArray()).toJson(QJsonDocument::Compact));
            else s = num(v.toDouble());
            w << it.key() + "=" + s;
        }
        return w.join(' ');
    }
    for (const Param &p : fx.params) {
        if (!params.contains(p.id)) continue;
        const QVariant v = params[p.id];
        if (v == p.defaultValue() && p.kind != Param::Seed) continue;
        QString s;
        switch (p.kind) {
        case Param::Bool: s = v.toBool() ? "true" : "false"; break;
        case Param::Choice: s = quoteArg(p.choices.value(v.toInt(), QString::number(v.toInt()))); break;
        case Param::Point: s = num(v.toPointF().x()) + "," + num(v.toPointF().y()); break;
        case Param::Color: s = colorArg(v.toUInt()); break;
        case Param::Int: case Param::Seed: s = QString::number(v.toInt()); break;
        default: s = num(v.toDouble()); break;
        }
        w << p.id + "=" + s;
    }
    return w.join(' ');
}

static bool effectParams(const Effect &fx, const QMap<QString, QString> &kv, QVariantMap *out, QString *err) {
    QVariantMap m = fx.defaults();
    static const QStringList dialogKeys{"rgb", "l", "r", "g", "b", "inLow", "inHigh", "gamma", "outLow", "outHigh"};
    for (auto it0 = kv.begin(); it0 != kv.end(); ++it0) {
        const QString &val = it0.value();
        QString key = it0.key();
        for (const QString &k : dialogKeys) if (k.compare(key, Qt::CaseInsensitive) == 0) key = k;
        if (val.isEmpty()) { *err = QString("Missing value for %1").arg(key); return false; }
        const Param *p = nullptr;
        for (const Param &q : fx.params) if (q.id.compare(key, Qt::CaseInsensitive) == 0) p = &q;
        if (!p) {
            if (fx.dialog.isEmpty()) {
                QStringList ids;
                for (const Param &q : fx.params) ids << q.id;
                *err = QString("%1 has no parameter \"%2\". Parameters: %3").arg(fx.name, key, ids.isEmpty() ? "none" : ids.join(", "));
                return false;
            }
            // Curves e Levels: chaves livres, valores numéricos, booleanos ou listas JSON.
            bool ok;
            if (val.startsWith('[')) {
                QJsonParseError pe;
                const QJsonDocument j = QJsonDocument::fromJson(val.toUtf8(), &pe);
                if (pe.error != QJsonParseError::NoError) { *err = QString("Invalid list for %1: %2").arg(key, val); return false; }
                m[key] = fromJson(j.array(), fx.dialog == "curves");
            } else if (const bool b = parseBool(val, &ok); ok && !val.at(0).isDigit()) m[key] = b;
            else {
                const double d = val.toDouble(&ok);
                if (!ok) { *err = QString("Invalid value for %1: %2").arg(key, val); return false; }
                m[key] = d;
            }
            continue;
        }
        bool ok = true;
        QVariant v;
        switch (p->kind) {
        case Param::Bool: v = parseBool(val, &ok); break;
        case Param::Choice: {
            int idx = -1;
            for (int i = 0; i < p->choices.size(); ++i) if (norm(p->choices[i]) == norm(val)) idx = i;
            if (idx < 0) { idx = val.toInt(&ok); if (ok && (idx < 0 || idx >= p->choices.size())) ok = false; }
            if (!ok) { *err = QString("%1 must be one of: %2").arg(p->id, p->choices.join(", ")); return false; }
            v = idx;
            break;
        }
        case Param::Point: {
            const QStringList xy = val.split(',');
            bool a = false, b = false;
            if (xy.size() == 2) v = QPointF(xy[0].toDouble(&a), xy[1].toDouble(&b));
            ok = a && b;
            break;
        }
        case Param::Color: { QRgb c; ok = parseColor(val, &c); v = uint(c); break; }
        case Param::Int: case Param::Seed: { const double d = val.toDouble(&ok); v = qRound(d); break; }
        default: v = val.toDouble(&ok); break;
        }
        if (!ok) { *err = QString("Invalid value for %1: %2").arg(p->id, val); return false; }
        if (p->kind == Param::Int || p->kind == Param::Double || p->kind == Param::Angle) {
            if (p->max > p->min && (v.toDouble() < p->min || v.toDouble() > p->max)) {
                *err = QString("%1 must be between %2 and %3").arg(p->id, num(p->min), num(p->max));
                return false;
            }
        }
        m[p->id] = v;
    }
    *out = m;
    return true;
}

// ================================================================ execução
static bool parseRect(const QStringList &a, int from, QRect *r, QString *err) {
    if (a.size() < from + 4) { *err = "Expected X Y WIDTH HEIGHT"; return false; }
    int v[4];
    for (int i = 0; i < 4; ++i) {
        bool ok;
        v[i] = a[from + i].toInt(&ok);
        if (!ok) { *err = "Not a whole number: " + a[from + i]; return false; }
    }
    *r = QRect(v[0], v[1], v[2], v[3]);
    if (r->width() <= 0 || r->height() <= 0) { *err = "Width and height must be positive"; return false; }
    return true;
}
// "800", "50%" ou "auto" (mantém a proporção).
static bool parseDim(const QString &s, int cur, int *out, bool *autoDim) {
    *autoDim = s.toLower() == "auto";
    if (*autoDim) return true;
    bool ok;
    if (s.endsWith('%')) {
        const double p = s.chopped(1).toDouble(&ok);
        *out = qMax(1, qRound(cur * p / 100));
        return ok && p > 0;
    }
    *out = s.toInt(&ok);
    return ok && *out > 0;
}
static bool parseSize(const QStringList &pos, QSize cur, QSize *out, QString *err) {
    if (pos.size() < 2) { *err = "Expected a size: 50%, WIDTH HEIGHT or WIDTH auto"; return false; }
    int w = 0, h = 0;
    bool aw = false, ah = false;
    if (pos.size() == 2 && pos[1].endsWith('%')) {
        if (!parseDim(pos[1], cur.width(), &w, &aw) || !parseDim(pos[1], cur.height(), &h, &ah)) { *err = "Invalid percentage: " + pos[1]; return false; }
    } else {
        if (pos.size() < 3) { *err = "Expected WIDTH HEIGHT (use auto to keep the aspect ratio)"; return false; }
        if (!parseDim(pos[1], cur.width(), &w, &aw) || !parseDim(pos[2], cur.height(), &h, &ah) || (aw && ah)) {
            *err = QString("Invalid size: %1 %2").arg(pos[1], pos[2]);
            return false;
        }
        if (aw) w = qMax(1, qRound(double(cur.width()) * h / cur.height()));
        if (ah) h = qMax(1, qRound(double(cur.height()) * w / cur.width()));
    }
    *out = QSize(w, h);
    if (!validSize(*out)) { *err = "The image would be too large"; return false; }
    return true;
}
static bool needLayers(Document *d, int n, QString *err) {
    if (d->s.layers.size() >= n) return true;
    *err = "The image needs more layers for this command";
    return false;
}

// "top", "bottom", "up", "down", um número (1 = de baixo) ou o nome da camada.
static int findLayer(Document *d, const QString &w, QString *err) {
    const int n = int(d->s.layers.size());
    const QString l = w.toLower();
    int i = -2;
    if (l == "top") i = n - 1;
    else if (l == "bottom") i = 0;
    else if (l == "up") i = d->s.active + 1;
    else if (l == "down") i = d->s.active - 1;
    else {
        bool ok;
        const int k = w.toInt(&ok);
        if (ok) i = k - 1;
        else for (int j = n - 1; j >= 0; --j) if (d->s.layers[j].name.compare(w, Qt::CaseInsensitive) == 0) { i = j; break; }
    }
    if (i >= 0 && i < n) return i;
    *err = i == -2 ? QString("No layer named \"%1\"").arg(w) : QString("Layer out of range: %1 (the image has %2)").arg(w).arg(n);
    return -1;
}
// Opacidade em porcentagem (0 a 100, "%" opcional) para 0..255.
static bool parseOpacity(QString s, int *out) {
    if (s.endsWith('%')) s.chop(1);
    bool ok;
    const double v = s.toDouble(&ok);
    if (!ok || v < 0 || v > 100) return false;
    *out = qRound(v * 255 / 100);
    return true;
}
static bool parseInt(const QString &s, int *out) { bool ok; *out = s.toInt(&ok); return ok; }
// Coloca uma imagem numa nova camada, na posição dada.
static void addImageLayer(Document *d, const QImage &img, QPoint at, const QString &name) {
    Layer l;
    l.id = d->nextLayerId();
    l.name = name.isEmpty() ? QString("Layer %1").arg(d->s.layers.size() + 1) : name;
    l.img = newImage(d->s.size, kTransparent);
    blendImage(l.img, toArgb(img), at);
    d->s.layers.insert(++d->s.active, l);
}
static bool pastePos(const QStringList &pos, QPoint def, QPoint *at, QString *err) {
    *at = def;
    if (pos.size() < 2) return true;
    int x, y;
    if (pos.size() < 3 || !parseInt(pos[1], &x) || !parseInt(pos[2], &y)) { *err = "Expected X Y"; return false; }
    *at = QPoint(x, y);
    return true;
}

bool runCommand(Document *d, const QString &line, CommandCtx &ctx, QString *err) {
    const QString t = line.trimmed();
    if (t.isEmpty() || t.startsWith('#')) return true;
    const QStringList all = splitCommand(t);
    QStringList pos;
    QMap<QString, QString> kv;
    splitKv(all, &pos, &kv);
    const QMap<QString, QString> rawKv = kv; // parâmetros de efeito guardam maiúsculas
    kv.clear();
    for (auto it = rawKv.begin(); it != rawKv.end(); ++it) kv.insert(it.key().toLower(), it.value());
    if (pos.isEmpty()) { *err = "Missing command name"; return false; }
    const QString cmd = pos[0].toLower();
    const QString a1 = pos.value(1).toLower();

    if (cmd == "resize") {
        QSize s;
        if (!parseSize(pos, d->s.size, &s, err)) return false;
        Resample r = Resample::Bicubic;
        if (kv.contains("resample")) {
            int i = -1;
            for (int k = 0; k < 5; ++k) if (kv["resample"].toLower() == kResample[k]) i = k;
            if (i < 0) { *err = "resample must be nearest, bilinear, bicubic, lanczos or fant"; return false; }
            r = Resample(i);
        }
        const double dpi = kv.value("dpi", QString::number(d->s.dpi)).toDouble();
        if (dpi <= 0) { *err = "Invalid dpi"; return false; }
        opResize(d, s, dpi, r);
    } else if (cmd == "canvas-size") {
        QSize s;
        if (!parseSize(pos, d->s.size, &s, err)) return false;
        int anchor = 4;
        if (kv.contains("anchor")) {
            anchor = -1;
            for (int i = 0; i < 9; ++i) if (anchorName(i) == kv["anchor"].toLower()) anchor = i;
            if (anchor < 0) { *err = "anchor must be top-left, top, top-right, left, center, right, bottom-left, bottom or bottom-right"; return false; }
        }
        QRgb bg = ctx.secondary;
        if (kv.contains("background") && !parseColor(kv["background"], &bg)) { *err = "Invalid color: " + kv["background"]; return false; }
        const double dpi = kv.value("dpi", QString::number(d->s.dpi)).toDouble();
        opCanvasSize(d, s, dpi > 0 ? dpi : d->s.dpi, anchor, bg);
    } else if (cmd == "crop") {
        QRect r;
        if (pos.size() == 1) { // sem números: recorta na seleção
            if (d->s.sel.clipped(d->rect()).isEmpty()) { *err = "crop without numbers needs a selection"; return false; }
        } else {
            if (!parseRect(pos, 1, &r, err)) return false;
            r &= d->rect();
            if (r.isEmpty()) { *err = "The rectangle is outside the image"; return false; }
            QPainterPath p;
            p.addRect(r);
            d->s.sel = Selection::fromPath(p, false);
        }
        opCrop(d, d->s.sel.clipped(d->rect()));
    } else if (cmd == "rotate" || cmd == "layer-rotate") {
        bool ok;
        const int deg = pos.value(1).toInt(&ok);
        if (!ok || deg % 90) { *err = "rotate takes 90, 180, 270 or -90"; return false; }
        opRotate(d, deg, cmd == "layer-rotate");
    } else if (cmd == "flip" || cmd == "layer-flip") {
        if (a1 != "horizontal" && a1 != "vertical" && a1 != "h" && a1 != "v") { *err = "flip takes horizontal or vertical"; return false; }
        opFlip(d, a1.startsWith('h'), cmd == "layer-flip");
    } else if (cmd == "flatten") {
        opFlatten(d);
    } else if (cmd == "layer-add") {
        opAddLayer(d);
    } else if (cmd == "layer-delete") {
        if (!needLayers(d, 2, err)) return false;
        d->s.layers.removeAt(d->s.active);
        d->s.active = qMax(0, d->s.active - 1);
    } else if (cmd == "layer-duplicate") {
        opDuplicateLayer(d);
    } else if (cmd == "layer-merge-down") {
        if (d->s.active < 1) { *err = "There is no layer below the current one"; return false; }
        opMergeDown(d);
    } else if (cmd == "layer-move") {
        if (pos.size() < 2) { *err = "layer-move takes up, down, top, bottom or a position (1 = bottom)"; return false; }
        const int to = findLayer(d, pos[1], err);
        if (to < 0) return false;
        opMoveLayer(d, d->s.active, to);
    } else if (cmd == "layer-select") {
        if (pos.size() < 2) { *err = "layer-select takes top, bottom, up, down, a number (1 = bottom) or a layer name"; return false; }
        const int i = findLayer(d, pos[1], err);
        if (i < 0) return false;
        d->setActive(i);
    } else if (cmd == "select") {
        QRect r;
        if (!parseRect(pos, 1, &r, err)) return false;
        static const QStringList modes{"replace", "add", "subtract", "intersect", "invert"};
        const int m = int(modes.indexOf(kv.value("mode", "replace").toLower()));
        if (m < 0) { *err = "mode must be replace, add, subtract, intersect or invert"; return false; }
        QPainterPath p;
        p.addRect(r);
        const Selection s = Selection::fromPath(p, false, d->rect());
        d->setSelection(m == 0 ? s : d->s.sel.combined(s, SelMode(m), d->rect()));
    } else if (cmd == "select-all") {
        opSelectAll(d);
    } else if (cmd == "deselect") {
        d->setSelection({});
    } else if (cmd == "invert-selection") {
        opInvertSelection(d);
    } else if (cmd == "fill") {
        QRgb c = ctx.primary;
        if (pos.size() > 1 && !parseColor(pos[1], &c)) { *err = "Invalid color: " + pos[1]; return false; }
        opFill(d, c);
    } else if (cmd == "erase") {
        opErase(d);
    } else if (cmd == "colors") {
        if (pos.size() < 2) { *err = "colors takes PRIMARY [SECONDARY]"; return false; }
        if (!parseColor(pos[1], &ctx.primary)) { *err = "Invalid color: " + pos[1]; return false; }
        if (pos.size() > 2 && !parseColor(pos[2], &ctx.secondary)) { *err = "Invalid color: " + pos[2]; return false; }
    } else if (cmd == "copy" || cmd == "copy-merged" || cmd == "cut") {
        QRect from;
        ctx.clip = opCopy(d, cmd == "copy-merged", &from);
        ctx.clipPos = from.topLeft();
        if (cmd == "cut") opErase(d);
    } else if (cmd == "paste" || cmd == "paste-layer") {
        QImage img = ctx.clip;
        if (img.isNull() && QGuiApplication::clipboard()) img = QGuiApplication::clipboard()->image();
        if (img.isNull()) { *err = "Nothing to paste: use copy or cut first"; return false; }
        QPoint at;
        if (!pastePos(pos, ctx.clipPos, &at, err)) return false;
        if (cmd == "paste-layer") addImageLayer(d, img, at, kv.value("name"));
        else blendImage(d->layer().img, toArgb(img), at);
        // Como no app: o que foi colado fica selecionado.
        QPainterPath p;
        p.addRect(QRect(at, img.size()));
        d->s.sel = Selection::fromPath(p, false, d->rect());
    } else if (cmd == "move-pixels" || cmd == "move-selection") {
        int dx, dy;
        if (pos.size() < 3 || !parseInt(pos[1], &dx) || !parseInt(pos[2], &dy)) { *err = cmd + " takes DX DY, e.g. " + cmd + " 20 -10"; return false; }
        Selection s = d->s.sel;
        if (cmd == "move-selection") {
            if (s.isEmpty()) { *err = "move-selection needs a selection"; return false; }
            d->s.sel = s.translated(QPoint(dx, dy));
        } else {
            bool copy = false, ok = true;
            if (kv.contains("copy")) copy = parseBool(kv["copy"], &ok);
            if (!ok) { *err = "copy must be true or false"; return false; }
            if (s.isEmpty()) { // sem seleção, move a camada inteira
                QPainterPath p;
                p.addRect(d->rect());
                s = Selection::fromPath(p, false);
            }
            // Como a ferramenta Move Selected Pixels: levanta os pixels e deixa um buraco.
            QImage &img = d->layer().img;
            const QRect r = s.bounds & img.rect();
            QImage px = newImage(s.bounds.size(), kTransparent);
            for (int y = r.top(); y <= r.bottom(); ++y) {
                QRgb *h = reinterpret_cast<QRgb *>(img.scanLine(y));
                QRgb *o = reinterpret_cast<QRgb *>(px.scanLine(y - s.bounds.y())) - s.bounds.x();
                for (int x = r.left(); x <= r.right(); ++x) {
                    const int up = div255(qAlpha(h[x]) * s.at(x, y)), rest = qAlpha(h[x]) - up;
                    if (up) o[x] = (h[x] & 0xFFFFFF) | uint(up) << 24;
                    if (!copy) h[x] = rest ? (h[x] & 0xFFFFFF) | uint(rest) << 24 : kTransparent;
                }
            }
            blendImage(img, px, s.bounds.topLeft() + QPoint(dx, dy));
            d->s.sel = s.translated(QPoint(dx, dy));
        }
    } else if (cmd == "layer-import") {
        if (pos.size() < 2) { *err = "layer-import takes a file: layer-import logo.png [X Y]"; return false; }
        DocState st;
        QByteArray f;
        QString e;
        if (!loadImage(pos[1], &st, &f, &e)) { *err = pos[1] + ": " + e; return false; }
        QStringList xy = pos.mid(1);
        QPoint at;
        if (!pastePos(xy, QPoint(), &at, err)) return false;
        addImageLayer(d, Document(st).flattened(QRect(QPoint(), st.size)), at, kv.value("name", QFileInfo(pos[1]).fileName()));
    } else if (cmd == "layer-props" || cmd == "opacity") {
        int i = d->s.active;
        if (kv.contains("layer") && (i = findLayer(d, kv["layer"], err)) < 0) return false;
        Layer &l = d->s.layers[i];
        if (cmd == "opacity") {
            if (pos.size() < 2 || !parseOpacity(pos[1], &l.opacity)) { *err = "opacity takes a percentage from 0 to 100"; return false; }
        } else {
            if (kv.isEmpty() || (kv.size() == 1 && kv.contains("layer"))) { *err = "layer-props takes name=, opacity=, blend= or visible="; return false; }
            for (auto it = kv.begin(); it != kv.end(); ++it) {
                const QString &k = it.key(), &v = it.value();
                if (k == "layer") continue;
                if (k == "name") l.name = v;
                else if (k == "opacity") { if (!parseOpacity(v, &l.opacity)) { *err = "opacity must be a percentage from 0 to 100"; return false; } }
                else if (k == "visible") { bool ok; l.visible = parseBool(v, &ok); if (!ok) { *err = "visible must be true or false"; return false; } }
                else if (k == "blend" || k == "mode") {
                    int m = -1;
                    QStringList names;
                    for (int b = 0; b < int(BlendMode::Count); ++b) {
                        names << blendModeName(BlendMode(b)).toLower();
                        if (norm(blendModeName(BlendMode(b))) == norm(v)) m = b;
                    }
                    if (m < 0) { *err = "blend must be one of: " + names.join(", "); return false; }
                    l.mode = BlendMode(m);
                } else { *err = QString("Unknown layer property \"%1\" (name, opacity, blend, visible)").arg(k); return false; }
            }
        }
    } else if (cmd == "alpha") {
        // Multiplica a transparência dos pixels da seleção (ou da camada toda).
        int a;
        if (pos.size() < 2 || !parseOpacity(pos[1], &a)) { *err = "alpha takes a percentage from 0 to 100"; return false; }
        QImage &img = d->layer().img;
        const Selection s = d->s.sel;
        const QRect r = s.isEmpty() ? d->rect() : s.bounds & d->rect();
        for (int y = r.top(); y <= r.bottom(); ++y) {
            QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
            for (int x = r.left(); x <= r.right(); ++x) {
                const int k = s.isEmpty() ? 255 : s.at(x, y);
                const int f = 255 - div255(k * (255 - a)); // fator ponderado pela máscara
                const int na = div255(qAlpha(row[x]) * f);
                row[x] = na ? (row[x] & 0xFFFFFF) | uint(na) << 24 : kTransparent;
            }
        }
    } else if (cmd == "hue" || cmd == "saturation" || cmd == "lightness" || cmd == "brightness" || cmd == "contrast") {
        // Atalhos para Hue / Saturation e Brightness / Contrast.
        if (pos.size() < 2) { *err = cmd + " takes a value, e.g. " + cmd + (cmd == "saturation" ? " 150 (100 = unchanged)" : " 20"); return false; }
        const bool hs = cmd == "hue" || cmd == "saturation" || cmd == "lightness";
        const Effect *fx = findEffect(hs ? "Hue / Saturation" : "Brightness / Contrast");
        QString v = pos[1];
        if (v.endsWith('%')) v.chop(1);
        QMap<QString, QString> one{{cmd, v}};
        QVariantMap params;
        if (!effectParams(*fx, one, &params, err)) return false;
        opEffect(d, *fx, params, ctx);
    } else if (cmd == "effect" || cmd == "adjust") {
        if (pos.size() < 2) { *err = "effect takes a name, e.g. effect \"Gaussian Blur\" radius=4"; return false; }
        const Effect *fx = findEffectLoose(pos[1]);
        if (!fx) { *err = QString("Unknown effect \"%1\". See --list-effects").arg(pos[1]); return false; }
        if (pos.size() > 2) { *err = QString("Unexpected \"%1\". Effect parameters are written as name=value").arg(pos[2]); return false; }
        QVariantMap params;
        if (!effectParams(*fx, rawKv, &params, err)) return false;
        opEffect(d, *fx, params, ctx);
    } else if (const Effect *fx = findEffectLoose(pos[0])) {
        // Qualquer efeito também vale como comando: gaussian-blur radius=4
        if (pos.size() > 1) { *err = QString("Unexpected \"%1\". Effect parameters are written as name=value").arg(pos[1]); return false; }
        QVariantMap params;
        if (!effectParams(*fx, rawKv, &params, err)) return false;
        opEffect(d, *fx, params, ctx);
    } else {
        *err = QString("Unknown command \"%1\". See --list-commands").arg(pos[0]);
        return false;
    }
    d->s.active = qBound(0, d->s.active, int(d->s.layers.size()) - 1);
    return true;
}

bool runCommands(Document *d, const QStringList &lines, CommandCtx &ctx, QString *err) {
    for (int i = 0; i < lines.size(); ++i) {
        QString e;
        if (!runCommand(d, lines[i], ctx, &e)) {
            *err = QString("Line %1: %2\n  %3").arg(i + 1).arg(lines[i].trimmed(), e);
            return false;
        }
    }
    return true;
}

QString commandsHelp() {
    return
        "Commands (one per -c option or per line in a macro file; # starts a comment):\n"
        "  resize 50% | resize W H | resize W auto | resize auto H   [resample=nearest|bilinear|bicubic|lanczos|fant] [dpi=N]\n"
        "  canvas-size W H | canvas-size 120%   [anchor=center|top-left|top|...|bottom-right] [background=#RRGGBB] [dpi=N]\n"
        "  crop X Y W H              crop to a rectangle\n"
        "  crop                      crop to the current selection\n"
        "  move-pixels DX DY [copy=true]   move the selected pixels (or the whole layer), leaving a hole unless copy=true\n"
        "  move-selection DX DY      move only the selection outline\n"
        "  rotate 90|180|270|-90     rotate the image clockwise\n"
        "  flip horizontal|vertical\n"
        "  flatten\n"
        "  select X Y W H [mode=replace|add|subtract|intersect|invert]\n"
        "  select-all | deselect | invert-selection\n"
        "  fill [COLOR]              fill the selection (or everything) with COLOR or the primary color\n"
        "  erase                     erase the selection (or the whole layer)\n"
        "  colors PRIMARY [SECONDARY]  e.g. colors #FF0000 white\n"
        "  effect \"NAME\" [param=value ...]   adjustments and effects, see --list-effects\n"
        "  NAME [param=value ...]    any effect also works as a command: gaussian-blur radius=4, sepia, invert-colors\n"
        "\n"
        "Colors and transparency:\n"
        "  hue -180..180 | saturation 0..200 (100 = unchanged) | lightness -100..100\n"
        "  brightness -100..100 | contrast -100..100\n"
        "  alpha PERCENT             multiply the pixels' opacity in the selection (alpha 50 = half as opaque)\n"
        "  opacity PERCENT           opacity of the current layer (same as layer-props opacity=)\n"
        "\n"
        "Clipboard (inside the same run or macro; paste also takes an image from the system clipboard):\n"
        "  copy | copy-merged | cut  copy the selection (or everything)\n"
        "  paste [X Y]               paste onto the current layer, where it was copied from or at X Y\n"
        "  paste-layer [X Y] [name=NAME]   paste into a new layer\n"
        "\n"
        "Layers (LAYER = top, bottom, up, down, a number with 1 = bottom, or the layer name):\n"
        "  layer-add | layer-delete | layer-duplicate | layer-merge-down\n"
        "  layer-import FILE [X Y] [name=NAME]   add an image file as a new layer\n"
        "  layer-select LAYER\n"
        "  layer-move LAYER          move the current layer to that position\n"
        "  layer-props [layer=LAYER] [name=NAME] [opacity=PERCENT] [blend=MODE] [visible=true|false]\n"
        "      blend modes: normal, multiply, additive, color burn, color dodge, reflect, glow, overlay,\n"
        "                   difference, negation, lighten, darken, screen, xor\n"
        "  layer-flip horizontal|vertical | layer-rotate 180\n";
}

QString effectsHelp() {
    QString s;
    auto one = [&](const Effect &e) {
        s += "  " + quoteArg(e.name) + (e.category.isEmpty() ? "  (adjustment)" : "  (" + e.category + ")") + "\n";
        if (e.dialog == "curves") s += "      rgb=false l=[[0,0],[255,255]] r=... g=... b=...   (points as [input,output])\n";
        if (e.dialog == "levels") s += "      inLow=[0,0,0] inHigh=[255,255,255] gamma=[1,1,1] outLow=[0,0,0] outHigh=[255,255,255]   (R,G,B)\n";
        for (const Param &p : e.params) {
            QString r;
            switch (p.kind) {
            case Param::Bool: r = "true|false"; break;
            case Param::Choice: r = p.choices.join("|"); break;
            case Param::Point: r = "x,y from -1 to 1"; break;
            case Param::Color: r = "#RRGGBB"; break;
            case Param::Seed: r = "number"; break;
            default: r = QString("%1 to %2").arg(num(p.min), num(p.max)); break;
            }
            QString def;
            const QVariant v = p.defaultValue();
            if (p.kind == Param::Choice) def = p.choices.value(v.toInt());
            else if (p.kind == Param::Bool) def = v.toBool() ? "true" : "false";
            else if (p.kind == Param::Point) def = num(p.defPt.x()) + "," + num(p.defPt.y());
            else if (p.kind == Param::Color) def = colorArg(v.toUInt());
            else def = num(v.toDouble());
            s += QString("      %1=%2   (%3; %4)\n").arg(p.id, def, p.label, r);
        }
    };
    for (const Effect &e : allEffects()) one(e);
    one(rotateZoomEffect());
    return s;
}

// ================================================================ macros
QString macroDir() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/paint-debian/macros";
}
QStringList listMacros() {
    QStringList out;
    QCollator col;
    col.setNumericMode(true);
    col.setCaseSensitivity(Qt::CaseInsensitive);
    for (const QFileInfo &f : QDir(macroDir()).entryInfoList({"*.macro"}, QDir::Files)) out << f.completeBaseName();
    std::sort(out.begin(), out.end(), [&](const QString &a, const QString &b) { return col.compare(a, b) < 0; });
    return out;
}
QString macroPath(const QString &n) {
    if (n.contains('/') || QFileInfo::exists(n)) return QFileInfo(n).absoluteFilePath();
    return macroDir() + "/" + n + ".macro";
}
bool loadMacro(const QString &n, QStringList *lines, QString *err) {
    QFile f(macroPath(n));
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        *err = QString("Macro \"%1\" not found (%2)").arg(n, f.fileName());
        return false;
    }
    *lines = QString::fromUtf8(f.readAll()).split('\n');
    return true;
}
bool saveMacro(const QString &name, const QStringList &lines, QString *err) {
    if (name.trimmed().isEmpty() || name.contains('/') || name.startsWith('.')) { *err = "Invalid macro name"; return false; }
    QDir().mkpath(macroDir());
    QSaveFile f(macroPath(name.trimmed()));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) { *err = f.errorString(); return false; }
    QByteArray data = "# paint.debian macro: " + name.trimmed().toUtf8() + "\n";
    for (const QString &l : lines) data += l.toUtf8() + '\n';
    f.write(data);
    if (!f.commit()) { *err = f.errorString(); return false; }
    return true;
}
