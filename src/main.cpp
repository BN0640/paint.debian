#include "icons.h"
#include "mainwindow.h"
#include "modal.h"
#include <unistd.h>

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QApplication::setOrganizationName("paint-debian");
    QApplication::setApplicationName("paint-debian");
    QApplication::setApplicationDisplayName("paint.debian");
    QApplication::setApplicationVersion(APP_VERSION);
    QGuiApplication::setDesktopFileName("paint-debian");
    QApplication::setStyle(QStyleFactory::create("Fusion"));
    QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
    QImageReader::setAllocationLimit(2048);

    QCommandLineParser cl;
    cl.setApplicationDescription("Image editor with layers, effects and the paint.net workflow");
    cl.addHelpOption();
    cl.addVersionOption();
    QCommandLineOption newWin("new-instance", "Start a separate process instead of reusing the open window.");
    cl.addOption(newWin);
    cl.addPositionalArgument("files", "Images to open", "[files...]");
    cl.process(app);
    QStringList files;
    for (const QString &f : cl.positionalArguments()) {
        const QUrl u(f);
        files << (u.isLocalFile() ? u.toLocalFile() : QFileInfo(f).absoluteFilePath());
    }

    // Instância única: entrega os arquivos à janela que já está aberta.
    const QString name = QString("paint-debian-%1").arg(getuid());
    QLocalServer server;
    if (!cl.isSet(newWin)) {
        QLocalSocket s;
        s.connectToServer(name);
        if (s.waitForConnected(300)) {
            s.write(files.join('\n').toUtf8() + '\0');
            s.waitForBytesWritten(1000);
            s.disconnectFromServer();
            return 0;
        }
        QLocalServer::removeServer(name);
        server.setSocketOptions(QLocalServer::UserAccessOption);
        server.listen(name);
    }

    App::get()->load();
    App::get()->applyTheme();
    QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, App::get(), [] { if (App::get()->theme == 0) App::get()->applyTheme(); });
    MainWindow w;
    w.newDocument({800, 600});
    w.show();
    if (!files.isEmpty()) QTimer::singleShot(0, &w, [&w, files] { w.openFiles(files); });

    // Com um diálogo aberto, espera ele fechar antes de abrir os arquivos.
    std::function<void(QStringList)> openWhenIdle = [&](QStringList f) {
        if (currentDialog() || QApplication::activeModalWidget() || QApplication::activePopupWidget())
            QTimer::singleShot(300, &w, [&openWhenIdle, f] { openWhenIdle(f); });
        else w.openFiles(f);
    };
    QObject::connect(&server, &QLocalServer::newConnection, &w, [&] {
        while (QLocalSocket *c = server.nextPendingConnection()) {
            auto data = std::make_shared<QByteArray>();
            auto read = [&w, &openWhenIdle, c, data] {
                *data += c->readAll();
                if (!data->endsWith('\0')) return;
                data->chop(1);
                const QStringList f = QString::fromUtf8(*data).split('\n', Qt::SkipEmptyParts);
                data->clear();
                if (w.isMinimized()) w.showNormal();
                w.raise();
                w.activateWindow();
                if (!f.isEmpty()) openWhenIdle(f);
            };
            QObject::connect(c, &QLocalSocket::readyRead, &w, read);
            QObject::connect(c, &QLocalSocket::disconnected, c, &QObject::deleteLater);
            if (c->bytesAvailable()) read();
        }
    });
    return app.exec();
}
