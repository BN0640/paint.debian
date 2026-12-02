// Leitura e gravação de imagens, incluindo OpenRaster (.ora) e GIF.
#pragma once
#include "core.h"

struct FileType {
    QString name;
    QStringList exts;
    QByteArray fmt;
    bool layers = false, options = false;
};
const QVector<FileType> &saveTypes();
const FileType *typeForFormat(const QByteArray &fmt);
const FileType *typeForPath(const QString &path);
QString openFilter();

// Limite de segurança para o tamanho das imagens (em pixels).
constexpr qint64 kMaxPixels = 400LL * 1000 * 1000;
constexpr int kMaxSide = 65535;
bool validSize(QSize s);

bool loadImage(const QString &path, DocState *out, QByteArray *fmt, QString *err);
bool loadOra(const QByteArray &data, DocState *out, QString *err);
QByteArray encodeImage(const QImage &img, const QByteArray &fmt, const QVariantMap &opts, QString *err);
QByteArray encodeOra(const DocState &st, const QImage &merged);
QByteArray encodeGif(const QImage &indexed);
bool saveDocument(Document *d, const QString &path, const QByteArray &fmt, const QVariantMap &opts, QString *err);
QVariantMap defaultSaveOptions(const QByteArray &fmt);

// ZIP mínimo
QByteArray zipStore(const QVector<QPair<QString, QByteArray>> &files);
bool zipRead(const QByteArray &zip, QHash<QString, QByteArray> *out);
bool inflateRaw(const uchar *src, qsizetype n, qsizetype expected, QByteArray *out);
