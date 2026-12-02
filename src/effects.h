// Ajustes e efeitos. Cada efeito declara seus parâmetros; o diálogo é gerado.
#pragma once
#include "core.h"

struct Param {
    enum Kind { Int, Double, Bool, Choice, Angle, Point, Color, Seed } kind = Int;
    QString id, label;
    double def = 0, min = 0, max = 0;
    int decimals = 0;
    QStringList choices;
    QPointF defPt;
    QVariant defaultValue() const;
};

struct EffectCtx {
    QImage src;
    QRect sel;                     // limites da seleção (ou a imagem inteira)
    QVariantMap p;
    QRgb primary = 0xFF000000, secondary = 0xFFFFFFFF;
    std::shared_ptr<void> data;    // resultado do prepare()
    const std::atomic<bool> *cancel = nullptr;
    bool cancelled() const { return cancel && cancel->load(std::memory_order_relaxed); }
    int i(const char *k) const { return p.value(QLatin1String(k)).toInt(); }
    double d(const char *k) const { return p.value(QLatin1String(k)).toDouble(); }
    bool b(const char *k) const { return p.value(QLatin1String(k)).toBool(); }
    QPointF pt(const char *k) const { return p.value(QLatin1String(k)).toPointF(); }
    QPointF center(const char *k) const { // ponto -1..1 relativo à seleção
        const QPointF c = pt(k);
        return QPointF(sel.x() + sel.width() * (c.x() + 1) / 2, sel.y() + sel.height() * (c.y() + 1) / 2);
    }
};

struct Dst {
    uchar *bits;
    qsizetype bpl;
    QRgb *row(int y) const { return reinterpret_cast<QRgb *>(bits + y * bpl); }
};

struct Effect {
    QString name, category, icon, shortcut; // categoria vazia = ajuste
    QVector<Param> params;
    std::function<std::shared_ptr<void>(const EffectCtx &)> prepare;
    std::function<void(const EffectCtx &, const Dst &, const QRect &)> render;
    QString dialog;                         // "curves" ou "levels" usam diálogo próprio
    bool animatedSeed = false;
    QVariantMap defaults() const;
};

const QVector<Effect> &allEffects();
const Effect *findEffect(const QString &name);

// Executa um efeito em segundo plano, em faixas, com cancelamento.
class EffectRunner : public QObject {
    Q_OBJECT
public:
    explicit EffectRunner(QObject *parent = nullptr);
    ~EffectRunner() override;
    void start(const Effect &fx, const EffectCtx &ctx, const Selection &sel);
    void cancel();
    void waitForFinished();          // bloqueia até terminar
    bool running() const { return bool(job_); }
    const QImage &result() const { return out_; }
signals:
    void progressed(const QRect &dirty, int percent);
    void finished();
private:
    struct Job;
    void poll();
    std::shared_ptr<Job> job_;
    QThreadPool pool_;
    QTimer timer_;
    QImage out_;
    Selection sel_;
};

// Aplica de forma síncrona (testes e efeitos sem diálogo).
QImage runEffect(const Effect &fx, EffectCtx ctx, const Selection &sel);

QImage gaussianBlur(const QImage &src, double sigma, const std::atomic<bool> *cancel = nullptr);
// Reduz para no máximo n cores. A transparência usa uma entrada própria.
QImage quantizeImage(const QImage &src, int n, double dither, const std::atomic<bool> *cancel = nullptr);
