// Diálogos que bloqueiam a janela principal sem se declararem modais ao
// gerenciador de janelas. O KWin escurece e dessatura a janela atrás de um
// diálogo modal (efeito Dialog Parent), o que alteraria as cores da imagem.
#pragma once
#include "qt.h"

int execDialog(QDialog &d);            // substitui d.exec()
QDialog *currentDialog();              // o diálogo aberto por execDialog, se houver

QMessageBox::StandardButton showMessage(QWidget *parent, QMessageBox::Icon icon, const QString &title,
                                        const QString &text, QMessageBox::StandardButtons buttons = QMessageBox::Ok);
QStringList askOpenFiles(QWidget *parent, const QString &title, const QString &dir, const QString &filter, bool multiple = true);
QString askSaveFile(QWidget *parent, const QString &title, const QString &start, const QString &filter, QString *selected = nullptr);
