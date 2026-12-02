// Ícones próprios, desenhados em SVG e coloridos conforme o tema.
#pragma once
#include "qt.h"
QIcon icon(const QString &name);
QPixmap iconPixmap(const QString &name, int size, qreal dpr = 1);
QByteArray appIconSvg();
QStringList iconNames();                 // usados pelos testes
QByteArray iconBody(const QString &name);
