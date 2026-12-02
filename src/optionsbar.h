// Barra com as opções da ferramenta atual.
#pragma once
#include "tools.h"
#include <QToolBar>

class OptionsBar : public QToolBar {
    Q_OBJECT
public:
    explicit OptionsBar(QWidget *parent = nullptr);
    void setTool(Tool *t);
signals:
    void toolChosen(ToolId id);
    void finishRequested();
    void done();              // devolve o foco ao canvas
private:
    void sync();
    void updateVisible();
    void group(uint flag, const QList<QWidget *> &ws);
    QToolButton *toolButton_;
    QVector<QPair<uint, QAction *>> items_;
    QPointer<Tool> tool_;
    bool busy_ = false;
    QVector<std::function<void()>> syncers_;
    QAction *cornerAct_ = nullptr, *rectSizeAct_ = nullptr;
    QToolButton *finish_;
};
