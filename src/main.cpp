#include "commands.h"
#include "fileio.h"
#include "icons.h"
#include "mainwindow.h"
#include "modal.h"
#include <unistd.h>

// Modo linha de comando: edita arquivos sem abrir janela.
static int runBatch(const QCommandLineParser &cl, const QStringList &files) {
    QTextStream out(stdout), err(stderr);
    if (cl.isSet("list-commands")) { out << commandsHelp(); return 0; }
    if (cl.isSet("list-effects")) { out << effectsHelp(); return 0; }
    if (cl.isSet("list-macros")) {
        for (const QString &m : listMacros()) out << m << "\n";
        out << "(folder: " << macroDir() << ")\n";
        return 0;
    }
    // Passos na ordem em que aparecem: -c e -m podem se misturar.
    QStringList steps;
    const QStringList args = QCoreApplication::arguments();
    for (int i = 1; i < args.size(); ++i) {
        const QString a = args[i];
        auto value = [&](const QString &shortName, const QString &longName, QString *v) {
            if (a == "-" + shortName || a == "--" + longName) { if (i + 1 < args.size()) { *v = args[++i]; return true; } return false; }
            if (a.startsWith("--" + longName + "=")) { *v = a.mid(longName.size() + 3); return true; }
            return false;
        };
        QString v;
        if (value("c", "command", &v)) {
            // Vários comandos numa só opção, separados por ";"
            for (const QString &part : v.split(';')) if (!part.trimmed().isEmpty()) steps << part.trimmed();
        } else if (value("m", "macro", &v)) {
            QStringList lines;
            QString e;
            if (!loadMacro(v, &lines, &e)) { err << e << "\n"; return 2; }
            steps += lines;
        } else if (value("o", "output", &v)) { // pula o valor, que pode parecer uma opção
        }
    }
    if (files.isEmpty()) { err << "No input files. Example: paint-debian -c \"resize 50%\" -o small.png photo.jpg\n"; return 2; }
    const QString output = cl.value("output");
    const bool inPlace = cl.isSet("in-place");
    if (output.isEmpty() && !inPlace) { err << "Say where to save: -o FILE, -o FOLDER/ or --in-place\n"; return 2; }
    const bool toDir = !output.isEmpty() && (output.endsWith('/') || QFileInfo(output).isDir() || files.size() > 1);
    if (toDir) QDir().mkpath(output);
    QVariantMap extra;
    for (const QString &o : cl.values("save-option")) {
        const int eq = int(o.indexOf('='));
        if (eq <= 0) { err << "--save-option takes name=value, e.g. quality=90\n"; return 2; }
        const QString v = o.mid(eq + 1);
        bool isNum;
        const double n = v.toDouble(&isNum);
        extra[o.left(eq)] = isNum ? QVariant(n) : QVariant(v == "true" ? true : v == "false" ? false : QVariant(v));
    }
    int failed = 0;
    for (const QString &in : files) {
        DocState st;
        QByteArray fmt;
        QString e;
        if (!loadImage(in, &st, &fmt, &e)) { err << in << ": " << e << "\n"; ++failed; continue; }
        Document d(st);
        CommandCtx ctx;
        if (!runCommands(&d, steps, ctx, &e)) { err << in << ": " << e << "\n"; ++failed; continue; }
        const QString dest = inPlace ? in : toDir ? QDir(output).filePath(QFileInfo(in).fileName()) : output;
        const FileType *t = typeForPath(dest);
        if (!t) { err << dest << ": unknown or unsupported file type\n"; ++failed; continue; }
        QVariantMap opts = defaultSaveOptions(t->fmt);
        const QVariantMap last = QSettings().value("save/" + t->fmt).toMap(); // as mesmas do app
        for (auto it = opts.begin(); it != opts.end(); ++it) if (last.contains(it.key())) *it = last[it.key()];
        for (auto it = extra.begin(); it != extra.end(); ++it) opts[it.key()] = it.value();
        if (!saveDocument(&d, dest, t->fmt, opts, &e)) { err << dest << ": " << e << "\n"; ++failed; continue; }
        if (!cl.isSet("quiet")) out << in << " -> " << dest << "\n";
        out.flush();
    }
    return failed ? 1 : 0;
}

int main(int argc, char **argv) {
    // Sem janela quando a chamada é só para editar arquivos.
    static const char *batchFlags[] = {"-c", "--command", "-m", "--macro", "--list-commands", "--list-effects", "--list-macros"};
    bool batch = false;
    for (int i = 1; i < argc; ++i)
        for (const char *f : batchFlags)
            if (!strcmp(argv[i], f) || (strncmp(argv[i], f, strlen(f)) == 0 && argv[i][strlen(f)] == '=' && f[1] == '-')) batch = true;
    if (batch && qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
    // Na linha de comando, só os nossos erros aparecem: avisos internos do Qt
    // (por exemplo, sobre o locale não ser UTF-8) ficam de fora.
    if (batch) qInstallMessageHandler([](QtMsgType t, const QMessageLogContext &, const QString &m) {
        if (t == QtCriticalMsg || t == QtFatalMsg) fprintf(stderr, "%s\n", qPrintable(m));
    });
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
    cl.setApplicationDescription("Image editor with layers, effects and the paint.net workflow.\n\n"
        "Without -c or -m it opens the editor. With them it edits the files and saves, without a window:\n"
        "  paint-debian -c \"resize 50%\" -c \"effect Sharpen amount=20\" -o out/ *.jpg\n"
        "  paint-debian -m \"My macro\" --in-place photo.png\n"
        "  paint-debian -c \"rotate 90; flip horizontal\" -o turned.png photo.png");
    cl.addHelpOption();
    cl.addVersionOption();
    QCommandLineOption newWin("new-instance", "Start a separate process instead of reusing the open window.");
    cl.addOption(newWin);
    cl.addOptions({
        {{"c", "command"}, "Edit command, e.g. \"resize 50%\". Repeat it, or separate commands with \";\".", "command"},
        {{"m", "macro"}, "Run a saved macro (name) or a macro file. Mixes with -c in order.", "macro"},
        {{"o", "output"}, "Output file, or a folder (ends with / or several inputs).", "path"},
        {"in-place", "Overwrite the input files."},
        {"save-option", "File option, e.g. quality=90 (JPEG, WebP, AVIF) or colors=64 (GIF). Repeatable.", "name=value"},
        {{"q", "quiet"}, "Print only errors."},
        {"list-commands", "List the edit commands."},
        {"list-effects", "List adjustments and effects with their parameters."},
        {"list-macros", "List saved macros."},
    });
    cl.addPositionalArgument("files", "Images to open (or to edit, with -c or -m)", "[files...]");
    cl.process(app);
    QStringList files;
    for (const QString &f : cl.positionalArguments()) {
        const QUrl u(f);
        files << (u.isLocalFile() ? u.toLocalFile() : QFileInfo(f).absoluteFilePath());
    }
    if (batch) { const int rc = runBatch(cl, files); fflush(stdout); fflush(stderr); _exit(rc); } // sem esperar as threads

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
