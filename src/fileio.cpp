#include "fileio.h"
#include "effects.h"

// ================================================================ tipos
const QVector<FileType> &saveTypes() {
    static const QVector<FileType> v = [] {
        const QList<QByteArray> w = QImageWriter::supportedImageFormats();
        const QVector<FileType> all = {
            {"OpenRaster (with layers)", {"ora"}, "ora", true, false},
            {"PNG", {"png"}, "png", false, true},
            {"JPEG", {"jpg", "jpeg", "jpe", "jfif"}, "jpeg", false, true},
            {"BMP", {"bmp", "dib"}, "bmp", false, true},
            {"GIF", {"gif"}, "gif", false, true},
            {"TIFF", {"tif", "tiff"}, "tiff", false, true},
            {"WebP", {"webp"}, "webp", false, true},
            {"AVIF", {"avif"}, "avif", false, true},
            {"JPEG XL", {"jxl"}, "jxl", false, true},
            {"HEIC", {"heic", "heif"}, "heif", false, true},
            {"TGA", {"tga"}, "tga", false, false},
            {"DDS", {"dds"}, "dds", false, false},
            {"Icon", {"ico"}, "ico", false, false},
            {"QOI", {"qoi"}, "qoi", false, false},
            {"PPM", {"ppm"}, "ppm", false, false},
        };
        QVector<FileType> r;
        for (const FileType &t : all)
            if (t.fmt == "ora" || t.fmt == "gif" || w.contains(t.fmt)) r << t;
        return r;
    }();
    return v;
}
const FileType *typeForFormat(const QByteArray &f) {
    for (const FileType &t : saveTypes()) if (t.fmt == f) return &t;
    return nullptr;
}
const FileType *typeForPath(const QString &p) {
    const QString e = QFileInfo(p).suffix().toLower();
    for (const FileType &t : saveTypes()) if (t.exts.contains(e)) return &t;
    return nullptr;
}
QString openFilter() {
    QSet<QString> set{"ora"};
    for (const QByteArray &f : QImageReader::supportedImageFormats()) set << QString::fromLatin1(f).toLower();
    for (const FileType &t : saveTypes()) for (const QString &e : t.exts) set << e;
    QStringList exts;
    for (const QString &e : set) exts << "*." + e << "*." + e.toUpper();
    exts.sort();
    QString f = "All image types (" + exts.join(' ') + ")";
    for (const FileType &t : saveTypes()) f += ";;" + t.name + " (*." + t.exts.join(" *.") + ")";
    return f + ";;All files (*)";
}
bool validSize(QSize s) {
    return s.width() > 0 && s.height() > 0 && s.width() <= kMaxSide && s.height() <= kMaxSide &&
           qint64(s.width()) * s.height() <= kMaxPixels;
}

// ================================================================ ZIP
static quint32 crc32(const QByteArray &d) {
    static const auto table = [] {
        std::array<quint32, 256> t{};
        for (quint32 i = 0; i < 256; ++i) {
            quint32 c = i;
            for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    quint32 c = 0xFFFFFFFFu;
    for (char ch : d) c = table[(c ^ uchar(ch)) & 255] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}
static void le16(QByteArray &b, quint32 v) { b += char(v); b += char(v >> 8); }
static void le32(QByteArray &b, quint32 v) { le16(b, v & 0xFFFF); le16(b, v >> 16); }

QByteArray zipStore(const QVector<QPair<QString, QByteArray>> &files) {
    QByteArray out, cd;
    for (const auto &[name, data] : files) {
        const QByteArray n = name.toUtf8();
        const quint32 crc = crc32(data), off = quint32(out.size()), sz = quint32(data.size());
        QByteArray common;
        le16(common, 20); le16(common, 0x0800); le16(common, 0); // versão, UTF-8, sem compressão
        le16(common, 0); le16(common, 0x5A21);                   // hora e data fixas (2025-01-01)
        le32(common, crc); le32(common, sz); le32(common, sz);
        le16(common, quint32(n.size())); le16(common, 0);
        le32(out, 0x04034b50);
        out += common + n + data;
        le32(cd, 0x02014b50);
        le16(cd, 20);
        cd += common;
        le16(cd, 0); le16(cd, 0); le16(cd, 0); le32(cd, 0);
        le32(cd, off);
        cd += n;
    }
    const quint32 cdOff = quint32(out.size());
    out += cd;
    le32(out, 0x06054b50);
    le16(out, 0); le16(out, 0);
    le16(out, quint32(files.size())); le16(out, quint32(files.size()));
    le32(out, quint32(cd.size()));
    le32(out, cdOff);
    le16(out, 0);
    return out;
}

// Descompressor DEFLATE (RFC 1951)
namespace {
struct Bits {
    const uchar *p;
    qsizetype n, pos = 0;
    quint32 buf = 0;
    int cnt = 0;
    bool bad = false;
    int get(int k) {
        while (cnt < k) {
            if (pos >= n) { bad = true; return 0; }
            buf |= quint32(p[pos++]) << cnt;
            cnt += 8;
        }
        const int v = int(buf & ((1u << k) - 1));
        buf >>= k;
        cnt -= k;
        return v;
    }
};
struct Huff {
    short count[16] = {}, sym[320] = {};
    bool build(const uchar *len, int n) {
        memset(count, 0, sizeof count);
        for (int i = 0; i < n; ++i) ++count[len[i]];
        count[0] = 0;
        int left = 1;
        for (int i = 1; i < 16; ++i) { left = left * 2 - count[i]; if (left < 0) return false; }
        short off[16] = {};
        for (int i = 1; i < 15; ++i) off[i + 1] = short(off[i] + count[i]);
        for (int i = 0; i < n; ++i) if (len[i]) sym[off[len[i]]++] = short(i);
        return true;
    }
    int decode(Bits &b) const {
        int code = 0, first = 0, idx = 0;
        for (int l = 1; l < 16; ++l) {
            code |= b.get(1);
            if (b.bad) return -1;
            const int c = count[l];
            if (code - c < first) return sym[idx + code - first];
            idx += c;
            first = (first + c) << 1;
            code <<= 1;
        }
        return -1;
    }
};
} // namespace

bool inflateRaw(const uchar *src, qsizetype n, qsizetype expected, QByteArray *out) {
    static const short lb[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const short le[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const short db[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const short de[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    Bits b{src, n};
    out->clear();
    bool last = false;
    while (!last) {
        last = b.get(1);
        const int type = b.get(2);
        if (b.bad) return false;
        if (type == 0) {
            b.buf = 0;
            b.cnt = 0;
            if (b.pos + 4 > n) return false;
            const int len = src[b.pos] | src[b.pos + 1] << 8, nlen = src[b.pos + 2] | src[b.pos + 3] << 8;
            b.pos += 4;
            if (len != (~nlen & 0xFFFF) || b.pos + len > n || out->size() + len > expected) return false;
            out->append(reinterpret_cast<const char *>(src + b.pos), len);
            b.pos += len;
            continue;
        }
        if (type == 3) return false;
        Huff hl, hd;
        uchar lens[320] = {};
        if (type == 1) {
            for (int i = 0; i < 288; ++i) lens[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            hl.build(lens, 288);
            for (int i = 0; i < 30; ++i) lens[i] = 5;
            hd.build(lens, 30);
        } else {
            const int nl = b.get(5) + 257, nd = b.get(5) + 1, nc = b.get(4) + 4;
            if (b.bad || nl > 286 || nd > 30) return false;
            static const uchar ord[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
            uchar cl[19] = {};
            for (int i = 0; i < nc; ++i) cl[ord[i]] = uchar(b.get(3));
            Huff hc;
            if (b.bad || !hc.build(cl, 19)) return false;
            for (int i = 0; i < nl + nd;) {
                const int s = hc.decode(b);
                if (s < 0) return false;
                if (s < 16) { lens[i++] = uchar(s); continue; }
                uchar prev = 0;
                int rep;
                if (s == 16) { if (!i) return false; prev = lens[i - 1]; rep = 3 + b.get(2); }
                else rep = s == 17 ? 3 + b.get(3) : 11 + b.get(7);
                if (b.bad || i + rep > nl + nd) return false;
                while (rep--) lens[i++] = prev;
            }
            if (!hl.build(lens, nl) || !hd.build(lens + nl, nd)) return false;
        }
        for (;;) {
            int s = hl.decode(b);
            if (s < 0) return false;
            if (s == 256) break;
            if (s < 256) { if (out->size() >= expected) return false; out->append(char(s)); continue; }
            s -= 257;
            if (s >= 29) return false;
            const int len = lb[s] + b.get(le[s]);
            const int ds = hd.decode(b);
            if (ds < 0 || ds >= 30) return false;
            const int dist = db[ds] + b.get(de[ds]);
            if (b.bad || dist > out->size() || out->size() + len > expected) return false;
            for (int i = 0; i < len; ++i) out->append(out->at(out->size() - dist));
        }
    }
    return out->size() == expected;
}

bool zipRead(const QByteArray &z, QHash<QString, QByteArray> *out) {
    const auto *d = reinterpret_cast<const uchar *>(z.constData());
    const qsizetype n = z.size();
    auto u16 = [&](qsizetype o) -> quint32 { return d[o] | d[o + 1] << 8; };
    auto u32 = [&](qsizetype o) -> quint32 { return u16(o) | u16(o + 2) << 16; };
    qsizetype eocd = -1;
    for (qsizetype i = n - 22; i >= 0 && i > n - 22 - 65536; --i) if (u32(i) == 0x06054b50) { eocd = i; break; }
    if (eocd < 0) return false;
    const int count = int(u16(eocd + 10));
    qsizetype p = u32(eocd + 16), total = 0;
    for (int i = 0; i < count; ++i) {
        if (p + 46 > n || u32(p) != 0x02014b50) return false;
        const quint32 method = u16(p + 10), crc = u32(p + 16);
        const qsizetype cs = u32(p + 20), us = u32(p + 24), nl = u16(p + 28), xl = u16(p + 30), cl = u16(p + 32), lo = u32(p + 42);
        if (p + 46 + nl > n || lo + 30 > n || u32(lo) != 0x04034b50) return false;
        const QString name = QString::fromUtf8(z.mid(p + 46, nl));
        const qsizetype data = lo + 30 + u16(lo + 26) + u16(lo + 28);
        total += us;
        if (data + cs > n || us > (qsizetype(1) << 30) || total > (qsizetype(1) << 32)) return false;
        QByteArray content;
        if (method == 0) content = z.mid(data, cs);
        else if (method != 8 || !inflateRaw(d + data, cs, us, &content)) return false;
        if (crc32(content) != crc) return false;
        out->insert(name, content);
        p += 46 + nl + xl + cl;
    }
    return true;
}

// ================================================================ OpenRaster
static const struct { BlendMode m; const char *op; } kOps[] = {
    {BlendMode::Normal, "svg:src-over"}, {BlendMode::Multiply, "svg:multiply"}, {BlendMode::Additive, "svg:plus"},
    {BlendMode::ColorBurn, "svg:color-burn"}, {BlendMode::ColorDodge, "svg:color-dodge"}, {BlendMode::Overlay, "svg:overlay"},
    {BlendMode::Difference, "svg:difference"}, {BlendMode::Lighten, "svg:lighten"}, {BlendMode::Darken, "svg:darken"},
    {BlendMode::Screen, "svg:screen"}, {BlendMode::Reflect, "paint-debian:reflect"}, {BlendMode::Glow, "paint-debian:glow"},
    {BlendMode::Negation, "paint-debian:negation"}, {BlendMode::Xor, "paint-debian:xor"}};

static QByteArray toPng(const QImage &img) {
    QByteArray b;
    QBuffer buf(&b);
    buf.open(QIODevice::WriteOnly);
    img.save(&buf, "PNG");
    return b;
}

QByteArray encodeOra(const DocState &st, const QImage &merged) {
    QByteArray xml;
    QXmlStreamWriter w(&xml);
    w.setAutoFormatting(true);
    w.writeStartDocument();
    w.writeStartElement("image");
    w.writeAttribute("version", "0.0.3");
    w.writeAttribute("w", QString::number(st.size.width()));
    w.writeAttribute("h", QString::number(st.size.height()));
    w.writeAttribute("xres", QString::number(qRound(st.dpi)));
    w.writeAttribute("yres", QString::number(qRound(st.dpi)));
    w.writeStartElement("stack");
    QVector<QPair<QString, QByteArray>> files{{"mimetype", "image/openraster"}};
    QVector<int> idx;
    for (int i = int(st.layers.size()) - 1; i >= 0; --i) idx << i; // de cima para baixo
    const QList<QByteArray> pngs = QtConcurrent::blockingMapped<QList<QByteArray>>(idx, [&st](int i) { return toPng(st.layers[i].img); });
    for (int k = 0; k < idx.size(); ++k) {
        const Layer &l = st.layers[idx[k]];
        const QString src = QString("data/layer%1.png").arg(idx[k]);
        w.writeStartElement("layer");
        w.writeAttribute("name", l.name);
        w.writeAttribute("src", src);
        w.writeAttribute("x", "0");
        w.writeAttribute("y", "0");
        w.writeAttribute("opacity", QString::number(l.opacity / 255.0, 'f', 5));
        w.writeAttribute("visibility", l.visible ? "visible" : "hidden");
        for (const auto &o : kOps) if (o.m == l.mode) w.writeAttribute("composite-op", o.op);
        if (idx[k] == st.active) w.writeAttribute("selected", "true");
        w.writeEndElement();
        files.append({src, pngs[k]});
    }
    w.writeEndElement();
    w.writeEndElement();
    w.writeEndDocument();
    files.append({"stack.xml", xml});
    files.append({"mergedimage.png", toPng(merged)});
    files.append({"Thumbnails/thumbnail.png", toPng(merged.scaled(merged.size().boundedTo(QSize(256, 256)), Qt::KeepAspectRatio, Qt::SmoothTransformation))});
    return zipStore(files);
}

bool loadOra(const QByteArray &data, DocState *st, QString *err) {
    QHash<QString, QByteArray> files;
    if (!zipRead(data, &files) || !files.contains("stack.xml")) { *err = "The file is not a valid OpenRaster image."; return false; }
    QXmlStreamReader x(files["stack.xml"]);
    QVector<QPoint> offs{{0, 0}};
    QVector<Layer> layers;
    int sel = -1;
    while (!x.atEnd()) {
        x.readNext();
        if (x.isEndElement() && x.name() == u"stack" && offs.size() > 1) offs.removeLast();
        if (!x.isStartElement()) continue;
        const auto a = x.attributes();
        if (x.name() == u"image") {
            st->size = QSize(a.value("w").toInt(), a.value("h").toInt());
            if (!validSize(st->size)) { *err = "The image size is not supported."; return false; }
            const double dpi = a.value("xres").toDouble();
            if (dpi >= 1) st->dpi = dpi;
        } else if (x.name() == u"stack") {
            offs << offs.last() + QPoint(a.value("x").toInt(), a.value("y").toInt());
        } else if (x.name() == u"layer") {
            if (!validSize(st->size)) break;
            Layer l;
            l.name = a.value("name").toString();
            if (l.name.isEmpty()) l.name = "Layer";
            l.visible = a.value("visibility") != u"hidden";
            l.opacity = a.hasAttribute("opacity") ? qBound(0, qRound(a.value("opacity").toDouble() * 255), 255) : 255;
            const QString op = a.value("composite-op").toString();
            for (const auto &o : kOps) if (op == QLatin1String(o.op)) l.mode = o.m;
            const QImage img = QImage::fromData(files.value(a.value("src").toString()));
            if (img.isNull()) { *err = QString("Layer \"%1\" could not be read.").arg(l.name); return false; }
            const QPoint at = offs.last() + QPoint(a.value("x").toInt(), a.value("y").toInt());
            if (at.isNull() && img.size() == st->size) l.img = toArgb(img);
            else { l.img = newImage(st->size, kTransparent); blendImage(l.img, toArgb(img), at); }
            if (a.value("selected") == u"true") sel = int(layers.size());
            layers << l;
        }
    }
    if (x.hasError() || layers.isEmpty()) { *err = "The OpenRaster layer list is damaged or empty."; return false; }
    std::reverse(layers.begin(), layers.end());
    st->layers = layers;
    st->active = sel >= 0 ? int(layers.size()) - 1 - sel : int(layers.size()) - 1;
    return true;
}

// ================================================================ GIF
QByteArray encodeGif(const QImage &img) {
    const QList<QRgb> pal = img.colorTable();
    int bits = 1;
    while ((1 << bits) < pal.size() && bits < 8) ++bits;
    int transp = -1;
    QByteArray o("GIF89a");
    le16(o, quint32(img.width()));
    le16(o, quint32(img.height()));
    o += char(0x80 | 0x70 | (bits - 1));
    o += char(0);
    o += char(0);
    for (int i = 0; i < (1 << bits); ++i) {
        const QRgb c = i < pal.size() ? pal[i] : 0xFF000000;
        if (i < pal.size() && qAlpha(c) < 128) transp = i;
        o += char(qRed(c));
        o += char(qGreen(c));
        o += char(qBlue(c));
    }
    if (transp >= 0) { o += QByteArray("\x21\xF9\x04\x01\x00\x00", 6); o += char(transp); o += char(0); }
    o += char(0x2C);
    le32(o, 0);
    le16(o, quint32(img.width()));
    le16(o, quint32(img.height()));
    o += char(0);
    const int minCode = qMax(2, bits);
    o += char(minCode);
    // LZW com código de tamanho variável
    QByteArray block;
    quint32 acc = 0;
    int nb = 0;
    auto flush = [&](bool all) {
        while (block.size() >= 255 || (all && !block.isEmpty())) {
            const int k = int(qMin<qsizetype>(255, block.size()));
            o += char(k);
            o += block.left(k);
            block.remove(0, k);
        }
    };
    const int clear = 1 << minCode, end = clear + 1;
    int size = minCode + 1, next = end + 1;
    auto emitCode = [&](int c) {
        acc |= quint32(c) << nb;
        nb += size;
        while (nb >= 8) { block += char(acc & 255); acc >>= 8; nb -= 8; }
        if (block.size() >= 255) flush(false);
    };
    std::vector<short> table(size_t(4096) * 256, -1);
    emitCode(clear);
    int prefix = -1;
    for (int y = 0; y < img.height(); ++y) {
        const uchar *l = img.constScanLine(y);
        for (int x = 0; x < img.width(); ++x) {
            const int c = l[x];
            if (prefix < 0) { prefix = c; continue; }
            short &slot = table[size_t(prefix) * 256 + size_t(c)];
            if (slot >= 0) { prefix = slot; continue; }
            emitCode(prefix);
            if (next < 4096) {
                if (next == (1 << size)) ++size;
                slot = short(next++);
            } else {
                emitCode(clear);
                std::fill(table.begin(), table.end(), short(-1));
                size = minCode + 1;
                next = end + 1;
            }
            prefix = c;
        }
    }
    if (prefix >= 0) {
        emitCode(prefix);
        if (next < 4096 && next == (1 << size)) ++size;
    }
    emitCode(end);
    if (nb > 0) block += char(acc & 255);
    flush(true);
    o += char(0);
    o += char(0x3B);
    return o;
}

// ================================================================ abrir/salvar
QVariantMap defaultSaveOptions(const QByteArray &f) {
    QVariantMap m;
    if (f == "jpeg") m = {{"quality", 95}, {"progressive", false}};
    else if (f == "webp") m = {{"quality", 95}, {"lossless", false}};
    else if (f == "avif" || f == "jxl" || f == "heif") m = {{"quality", 85}};
    else if (f == "png") m = {{"depth", 0}, {"dither", 100}};
    else if (f == "bmp") m = {{"depth", 0}, {"dither", 100}};
    else if (f == "gif") m = {{"colors", 256}, {"dither", 100}};
    else if (f == "tiff") m = {{"compress", true}};
    return m;
}

static bool opaque(const QImage &img) {
    std::atomic<bool> ok{true};
    parallelRows(0, img.height(), [&](int a, int b) {
        for (int y = a; y < b && ok; ++y) {
            const QRgb *l = reinterpret_cast<const QRgb *>(img.constScanLine(y));
            for (int x = 0; x < img.width(); ++x) if (qAlpha(l[x]) != 255) { ok = false; return; }
        }
    });
    return ok;
}
static QImage onWhite(const QImage &img) {
    QImage o = newImage(img.size(), 0xFFFFFFFF);
    blendImage(o, img, {});
    const int dx = img.dotsPerMeterX();
    QImage r = o.convertToFormat(QImage::Format_RGB32);
    r.setDotsPerMeterX(dx);
    r.setDotsPerMeterY(dx);
    return r;
}

QByteArray encodeImage(const QImage &src, const QByteArray &fmt, const QVariantMap &opts, QString *err) {
    QImage img = src;
    const int dpm = src.dotsPerMeterX();
    const double dither = opts.value("dither", 100).toInt() / 100.0;
    if (fmt == "gif") {
        if (img.width() > 65535 || img.height() > 65535) { *err = "The image is too large for GIF."; return {}; }
        return encodeGif(quantizeImage(img, qBound(2, opts.value("colors", 256).toInt(), 256), dither));
    }
    QByteArray out;
    QBuffer buf(&out);
    buf.open(QIODevice::WriteOnly);
    QImageWriter w(&buf, fmt);
    if (fmt == "png" || fmt == "bmp") {
        const int depth = opts.value("depth").toInt(); // 0 auto, 1 = 32, 2 = 24, 3 = 8
        if (depth == 3) img = quantizeImage(fmt == "bmp" ? onWhite(img) : img, 256, dither);
        else if (depth == 2 || (depth == 0 && opaque(img)) || (fmt == "bmp" && depth == 0)) img = onWhite(img).convertToFormat(QImage::Format_RGB888);
    } else if (fmt == "jpeg" || fmt == "ppm") img = onWhite(img);
    else if (fmt == "ico" && (img.width() > 256 || img.height() > 256)) img = img.scaled(256, 256, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    if (dpm > 0) { img.setDotsPerMeterX(dpm); img.setDotsPerMeterY(dpm); }
    if (opts.contains("quality")) w.setQuality(opts.value("lossless").toBool() ? 100 : qBound(0, opts["quality"].toInt(), fmt == "webp" ? 99 : 100));
    if (fmt == "jpeg") { w.setOptimizedWrite(true); w.setProgressiveScanWrite(opts.value("progressive").toBool()); }
    if (fmt == "tiff") w.setCompression(opts.value("compress", true).toBool() ? 1 : 0);
    if (!w.write(img)) { *err = w.errorString(); return {}; }
    buf.close();
    return out;
}

bool loadImage(const QString &path, DocState *st, QByteArray *fmt, QString *err) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) { *err = f.errorString(); return false; }
    const QByteArray head = f.peek(64);
    if (head.startsWith("PK") && (path.endsWith(".ora", Qt::CaseInsensitive) || head.contains("image/openraster"))) {
        *fmt = "ora";
        return loadOra(f.readAll(), st, err);
    }
    if (head.startsWith("PDN3")) {
        *err = "Files in the .pdn format are not supported. In paint.net, save a copy as PNG (or another common format) and open that file here.";
        return false;
    }
    QImageReader r(&f, QFileInfo(path).suffix().toLower().toLatin1());
    r.setDecideFormatFromContent(true);
    r.setAutoTransform(true);
    const QSize sz = r.size();
    if (sz.isValid() && !validSize(sz)) { *err = "The image is too large."; return false; }
    QImageReader::setAllocationLimit(2048);
    const QImage img = r.read();
    if (img.isNull()) { *err = r.errorString(); return false; }
    if (!validSize(img.size())) { *err = "The image is too large."; return false; }
    *fmt = r.format();
    if (*fmt == "jpg") *fmt = "jpeg";
    if (*fmt == "tif") *fmt = "tiff";
    const double dpi = img.dotsPerMeterX() * 0.0254;
    st->dpi = dpi >= 1 && dpi < 10000 ? std::round(dpi * 100) / 100 : 96;
    st->size = img.size();
    Layer l;
    l.name = "Background";
    QImage conv = img;
    if (conv.colorSpace().isValid() && conv.colorSpace() != QColorSpace(QColorSpace::SRgb))
        conv.convertToColorSpace(QColorSpace(QColorSpace::SRgb));
    conv.setColorSpace(QColorSpace());
    l.img = toArgb(conv);
    st->layers = {l};
    st->active = 0;
    return true;
}

bool saveDocument(Document *d, const QString &path, const QByteArray &fmt, const QVariantMap &opts, QString *err) {
    QImage merged = d->flattened(d->rect());
    const int dpm = qRound(d->s.dpi / 0.0254);
    merged.setDotsPerMeterX(dpm);
    merged.setDotsPerMeterY(dpm);
    const QByteArray data = fmt == "ora" ? encodeOra(d->s, merged) : encodeImage(merged, fmt, opts, err);
    if (data.isEmpty()) { if (err->isEmpty()) *err = "The image could not be encoded."; return false; }
    QSaveFile out(path); // grava ao lado e só então substitui o original
    if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size() || !out.commit()) {
        *err = out.errorString();
        return false;
    }
    return true;
}
