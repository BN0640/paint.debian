// Comandos de edição em texto, uma linha por passo. A mesma linguagem é usada
// pela linha de comando (paint-debian -c ...) e pelas macros gravadas no app.
//
//   resize 50%                      crop 10 10 200 100
//   effect "Gaussian Blur" radius=4 flip horizontal
#pragma once
#include "core.h"

struct Effect;

// Cores usadas por fill, canvas-size e efeitos; o comando "colors" muda.
struct CommandCtx {
    QRgb primary = 0xFF000000, secondary = 0xFFFFFFFF;
    // Área de transferência própria dos comandos (copy/cut/paste). Vazia, o
    // paste tenta a do sistema.
    QImage clip;
    QPoint clipPos;
};

// Divide uma linha em palavras. Aspas duplas agrupam; \" e \\ escapam.
QStringList splitCommand(const QString &line);
QString quoteArg(const QString &s);
QString colorArg(QRgb c);

// Executa uma linha sobre o documento. Não registra histórico: quem chama
// envolve os passos em begin()/commit(). Linhas vazias e comentários (#) passam.
bool runCommand(Document *d, const QString &line, CommandCtx &ctx, QString *err);
// Executa várias linhas; em caso de erro, informa a linha.
bool runCommands(Document *d, const QStringList &lines, CommandCtx &ctx, QString *err);
QString commandsHelp();
QString effectsHelp();

// Linha que reproduz um efeito com estes parâmetros.
QString effectCommand(const Effect &fx, const QVariantMap &params);
const Effect *findEffectLoose(const QString &name); // ignora maiúsculas e "..."

// Macros: arquivos de texto em ~/.local/share/paint-debian/macros/<nome>.macro
QString macroDir();
QStringList listMacros();
QString macroPath(const QString &nameOrPath);    // nome salvo ou caminho de arquivo
bool loadMacro(const QString &nameOrPath, QStringList *lines, QString *err);
bool saveMacro(const QString &name, const QStringList &lines, QString *err);

// Operações compartilhadas com os menus (alteram d->s diretamente).
QString anchorName(int anchor);                 // 0..8, linha * 3 + coluna
QString resampleName(Resample r);
void opCrop(Document *d, const Selection &s);
void opResize(Document *d, QSize size, double dpi, Resample r);
void opCanvasSize(Document *d, QSize size, double dpi, int anchor, QRgb background);
void opRotate(Document *d, int degrees, bool onlyLayer);  // 90, 180 ou 270 no sentido horário
void opFlip(Document *d, bool horizontal, bool onlyLayer);
void opFlatten(Document *d);
void opAddLayer(Document *d);
void opDuplicateLayer(Document *d);
void opMergeDown(Document *d);
void opMoveLayer(Document *d, int from, int to);
void opErase(Document *d);
void opFill(Document *d, QRgb color);
void opSelectAll(Document *d);
void opInvertSelection(Document *d);
QImage opCopy(Document *d, bool merged, QRect *from); // pixels da seleção (ou tudo), com a máscara aplicada
QString layerPropsCommand(const Layer &before, const Layer &after, int index, int active);
void opEffect(Document *d, const Effect &fx, const QVariantMap &params, const CommandCtx &ctx);
// Um retângulo cheio, se a seleção for exatamente isso.
bool selectionRect(const Selection &s, QRect *r);
