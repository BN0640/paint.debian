#include "modal.h"

namespace {
QVector<QPointer<QDialog>> stack;

// Descarta a entrada destinada às janelas que já estavam abertas antes do
// diálogo. As que surgem depois (menus, subdiálogos, o seletor de arquivos do
// KDE) pertencem a ele e funcionam normalmente.
class InputBlocker : public QObject {
public:
    InputBlocker() {
        for (QWidget *w : QApplication::topLevelWidgets())
            if (w->isVisible() && w->windowType() != Qt::Popup && w->windowType() != Qt::ToolTip) blocked_ << w;
        qApp->installEventFilter(this);
    }
    ~InputBlocker() override { qApp->removeEventFilter(this); }

protected:
    bool eventFilter(QObject *o, QEvent *e) override {
        switch (e->type()) {
        case QEvent::MouseButtonPress: case QEvent::MouseButtonRelease: case QEvent::MouseButtonDblClick:
        case QEvent::MouseMove: case QEvent::HoverMove: case QEvent::Wheel: case QEvent::ContextMenu:
        case QEvent::KeyPress: case QEvent::KeyRelease: case QEvent::ShortcutOverride: case QEvent::Shortcut:
        case QEvent::InputMethod: case QEvent::ToolTip:
        case QEvent::TabletPress: case QEvent::TabletMove: case QEvent::TabletRelease:
        case QEvent::TouchBegin: case QEvent::TouchUpdate: case QEvent::TouchEnd: case QEvent::NativeGesture:
        case QEvent::DragEnter: case QEvent::DragMove: case QEvent::Drop:
        case QEvent::Close: case QEvent::WindowActivate: break;
        default: return false;
        }
        QObject *p = o; // um atalho chega ao QAction; a janela é a do seu dono
        while (p && !p->isWidgetType()) p = p->parent();
        if (!p || !blocked_.contains(static_cast<QWidget *>(p)->window())) return false;
        switch (e->type()) {
        case QEvent::WindowActivate: focusDialog(); return false;
        case QEvent::MouseButtonPress: focusDialog(); break;
        case QEvent::Close: case QEvent::DragEnter: case QEvent::DragMove: case QEvent::Drop: e->ignore(); return true;
        default: break;
        }
        e->accept();
        return true;
    }

private:
    // Devolve o foco ao diálogo. O seletor do KDE é outra janela, por isso a
    // busca é pelas janelas visíveis, e não pelo QDialog.
    void focusDialog() {
        QTimer::singleShot(0, this, [this] {
            if (QApplication::activePopupWidget()) return;
            QWindow *target = nullptr;
            for (QWindow *w : QGuiApplication::topLevelWindows()) {
                if (!w->isExposed() || w->type() == Qt::Popup || w->type() == Qt::ToolTip) continue;
                bool isBlocked = false;
                for (const QPointer<QWidget> &b : std::as_const(blocked_)) isBlocked |= b && b->windowHandle() == w;
                if (!isBlocked) target = w;
            }
            if (target) { target->raise(); target->requestActivate(); }
        });
    }
    QVector<QPointer<QWidget>> blocked_;
};
} // namespace

int execDialog(QDialog &d) {
    QPointer<QDialog> guard(&d);
    InputBlocker blocker;
    QEventLoop loop;
    d.setWindowModality(Qt::NonModal);
    d.setResult(QDialog::Rejected);
    QObject::connect(&d, &QDialog::finished, &loop, &QEventLoop::quit);
    QObject::connect(&d, &QObject::destroyed, &loop, &QEventLoop::quit);
    stack.append(guard);
    d.show();
    d.raise();
    d.activateWindow();
    loop.exec(QEventLoop::DialogExec);
    stack.removeAll(guard);
    return guard ? d.result() : int(QDialog::Rejected);
}

QDialog *currentDialog() { return stack.isEmpty() ? nullptr : stack.last().data(); }

QMessageBox::StandardButton showMessage(QWidget *parent, QMessageBox::Icon icon, const QString &title,
                                        const QString &text, QMessageBox::StandardButtons buttons) {
    QMessageBox b(icon, title, text, buttons, parent);
    execDialog(b);
    return b.standardButton(b.clickedButton());
}

QStringList askOpenFiles(QWidget *parent, const QString &title, const QString &dir, const QString &filter, bool multiple) {
    QFileDialog d(parent, title, dir, filter);
    d.setAcceptMode(QFileDialog::AcceptOpen);
    d.setFileMode(multiple ? QFileDialog::ExistingFiles : QFileDialog::ExistingFile);
    return execDialog(d) == QDialog::Accepted ? d.selectedFiles() : QStringList();
}

QString askSaveFile(QWidget *parent, const QString &title, const QString &start, const QString &filter, QString *selected) {
    const QFileInfo fi(start);
    QFileDialog d(parent, title, fi.absolutePath(), filter);
    d.setAcceptMode(QFileDialog::AcceptSave);
    d.setFileMode(QFileDialog::AnyFile);
    if (selected && !selected->isEmpty()) d.selectNameFilter(*selected);
    d.selectFile(fi.fileName());
    if (execDialog(d) != QDialog::Accepted) return {};
    if (selected) *selected = d.selectedNameFilter();
    return d.selectedFiles().value(0);
}
