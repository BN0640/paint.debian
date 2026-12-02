#include "mainwindow.h"
#include "icons.h"
#include "modal.h"

static const char *kSelMime = "application/x-paint-debian-selection";

MainWindow::MainWindow() {
    setWindowIcon(QIcon(icon("app")));
    setAcceptDrops(true);
    buildUi();
    buildMenus();
    tools_ = createTools(canvas());
    for (Tool *t : std::as_const(tools_)) {
        connect(t, &Tool::requestTool, this, [this](int id) { selectTool(id < 0 ? prevTool_ : ToolId(id)); });
        connect(t, &Tool::pendingChanged, this, &MainWindow::updateUi);
    }
    selectTool(ToolId::Paintbrush);
    QSettings s;
    if (!restoreGeometry(s.value("geometry").toByteArray())) resize(1280, 800);
    updateUi();
}

// ================================================================ interface
void MainWindow::buildUi() {
    auto *central = new QWidget(this);
    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto *top = new QWidget(central);
    auto *g = new QGridLayout(top);
    g->setContentsMargins(4, 2, 4, 0);
    g->setSpacing(0);
    menu_ = new QMenuBar(top);
    menu_->setNativeMenuBar(false);
    menu_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    bar_ = new QToolBar(top);
    bar_->setIconSize({16, 16});
    bar_->setMovable(false);
    bar_->setStyleSheet("QToolBar{border:0;spacing:1px;padding:0}");
    bar_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    strip_ = new ImageStrip(top);
    g->addWidget(menu_, 0, 0);
    g->addWidget(bar_, 1, 0);
    g->addWidget(strip_, 0, 1, 2, 1);
    auto *wb = new QHBoxLayout;
    wb->setSpacing(1);
    static const struct { const char *ic, *tip; } wins[4] = {{"win-tools", "Tools (F5)"}, {"win-history", "History (F6)"}, {"win-layers", "Layers (F7)"}, {"win-colors", "Colors (F8)"}};
    for (int i = 0; i < 4; ++i) {
        winBtn_[i] = new QToolButton(top);
        winBtn_[i]->setIcon(icon(wins[i].ic));
        winBtn_[i]->setIconSize({20, 20});
        winBtn_[i]->setToolTip(wins[i].tip);
        winBtn_[i]->setCheckable(true);
        winBtn_[i]->setFocusPolicy(Qt::NoFocus);
        wb->addWidget(winBtn_[i]);
        connect(winBtn_[i], &QToolButton::clicked, this, [this, i](bool on) { win_[i]->setVisible(on); if (on) win_[i]->raise(); });
    }
    for (auto [ic, tip, name] : {std::tuple{"settings", "Settings", "Settings..."}, std::tuple{"help", "Help (F1)", "Keyboard Shortcuts"}}) {
        auto *b = new QToolButton(top);
        b->setIcon(icon(ic));
        b->setIconSize({20, 20});
        b->setToolTip(tip);
        b->setFocusPolicy(Qt::NoFocus);
        wb->addWidget(b);
        const QString n = name;
        connect(b, &QToolButton::clicked, this, [this, n] { triggerAction(n); });
    }
    g->addLayout(wb, 0, 2, 2, 1, Qt::AlignVCenter);
    g->setColumnStretch(1, 1);
    root->addWidget(top);

    options_ = new OptionsBar(central);
    root->addWidget(options_);
    view_ = new CanvasView(central);
    root->addWidget(view_, 1);
    setCentralWidget(central);

    // Janelas flutuantes sobre a área de desenho
    toolsP_ = new ToolsPanel;
    historyP_ = new HistoryPanel;
    layersP_ = new LayersPanel;
    colorsP_ = new ColorsPanel;
    Canvas *c = canvas();
    win_[0] = new FloatWindow("tools", "Tools", toolsP_, c);
    win_[1] = new FloatWindow("history", "History", historyP_, c, true);
    win_[2] = new FloatWindow("layers", "Layers", layersP_, c, true);
    win_[3] = new FloatWindow("colors", "Colors", colorsP_, c);
    win_[0]->setHome(FloatWindow::TopLeft);
    win_[1]->setHome(FloatWindow::TopRight, {200, 210});
    win_[2]->setHome(FloatWindow::BottomRight, {200, 240});
    win_[3]->setHome(FloatWindow::BottomLeft);
    for (int i = 0; i < 4; ++i)
        connect(win_[i], &FloatWindow::visibilityChanged, winBtn_[i], &QToolButton::setChecked);
    connect(colorsP_, &ColorsPanel::sizeMayChange, win_[3], [this] { QTimer::singleShot(0, win_[3], &FloatWindow::fitContent); });

    // Barra de status
    QStatusBar *sb = statusBar();
    sb->setSizeGripEnabled(false);
    auto lbl = [&](const QString &ic, int w, const QString &tip) {
        if (!ic.isEmpty()) {
            auto *i = new QLabel(sb);
            i->setPixmap(icon(ic).pixmap(14, 14));
            connect(App::get(), &App::themeChanged, i, [i, ic] { i->setPixmap(icon(ic).pixmap(14, 14)); });
            sb->addPermanentWidget(i);
        }
        auto *l = new QLabel(sb);
        l->setMinimumWidth(w);
        l->setToolTip(tip);
        sb->addPermanentWidget(l);
        return l;
    };
    stIcon_ = new QLabel(sb);
    stHelp_ = new QLabel(sb);
    stHelp_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    sb->addWidget(stIcon_);
    sb->addWidget(stHelp_, 1);
    stSel_ = lbl("", 10, "Selection position and size");
    stSize_ = lbl("size", 80, "Image size");
    stPos_ = lbl("position", 80, "Cursor position");
    stUnits_ = new QComboBox(sb);
    stUnits_->addItems({"px", "in", "cm"});
    stUnits_->setFocusPolicy(Qt::NoFocus);
    sb->addPermanentWidget(stUnits_);
    stZoom_ = new QComboBox(sb);
    stZoom_->setEditable(true);
    stZoom_->setInsertPolicy(QComboBox::NoInsert);
    stZoom_->setFixedWidth(84);
    for (const char *z : {"6400%", "3200%", "1600%", "800%", "400%", "300%", "200%", "150%", "100%", "66%", "50%", "33%", "25%", "12%", "5%", "1%"}) stZoom_->addItem(z);
    sb->addPermanentWidget(stZoom_);
    auto btn = [&](const QString &ic, const QString &tip, std::function<void()> fn) {
        auto *b = new QToolButton(sb);
        b->setIcon(icon(ic));
        b->setToolTip(tip);
        b->setFocusPolicy(Qt::NoFocus);
        connect(b, &QToolButton::clicked, this, fn);
        sb->addPermanentWidget(b);
    };
    btn("fit", "Zoom to Window (Ctrl+B)", [this] { canvas()->fitWindow(true); });
    btn("zoomout", "Zoom Out", [this] { canvas()->zoomOut(); });
    stSlider_ = new QSlider(Qt::Horizontal, sb);
    stSlider_->setRange(-200, 181); // log10(zoom) * 100
    stSlider_->setFixedWidth(110);
    stSlider_->setFocusPolicy(Qt::NoFocus);
    sb->addPermanentWidget(stSlider_);
    btn("zoomin", "Zoom In", [this] { canvas()->zoomIn(); });

    connect(stUnits_, &QComboBox::activated, this, [](int i) { App::get()->units = i; App::get()->notifyView(); });
    auto setZ = [this] {
        const double z = stZoom_->currentText().remove('%').replace(',', '.').toDouble() / 100;
        if (z > 0 && qAbs(z - canvas()->zoom()) > 0.004) canvas()->setZoom(z);
        canvas()->setFocus();
    };
    connect(stZoom_, &QComboBox::activated, this, setZ);
    connect(stZoom_->lineEdit(), &QLineEdit::returnPressed, this, setZ);
    connect(stSlider_, &QSlider::valueChanged, this, [this](int v) {
        if (stSlider_->isSliderDown()) canvas()->setZoom(std::pow(10, v / 100.0));
    });

    connect(options_, &OptionsBar::toolChosen, this, &MainWindow::selectTool);
    connect(options_, &OptionsBar::finishRequested, this, &MainWindow::finish);
    connect(options_, &OptionsBar::done, this, [this] { canvas()->setFocus(); });
    connect(toolsP_, &ToolsPanel::chosen, this, [this](ToolId id) { selectTool(id); canvas()->setFocus(); });
    connect(historyP_, &HistoryPanel::undo, this, &MainWindow::undo);
    connect(historyP_, &HistoryPanel::redo, this, &MainWindow::redo);
    connect(historyP_, &HistoryPanel::jump, this, &MainWindow::jump);
    connect(layersP_, &LayersPanel::activate, this, [this](int i) { finish(); doc()->setActive(i); canvas()->setFocus(); });
    connect(layersP_, &LayersPanel::toggleVisible, this, &MainWindow::toggleLayer);
    connect(layersP_, &LayersPanel::moveLayer, this, &MainWindow::moveLayer);
    connect(layersP_, &LayersPanel::properties, this, &MainWindow::layerProps);
    connect(layersP_->add, &QToolButton::clicked, this, &MainWindow::addLayer);
    connect(layersP_->del, &QToolButton::clicked, this, &MainWindow::deleteLayer);
    connect(layersP_->dup, &QToolButton::clicked, this, &MainWindow::duplicateLayer);
    connect(layersP_->merge, &QToolButton::clicked, this, &MainWindow::mergeDown);
    connect(layersP_->up, &QToolButton::clicked, this, [this] { moveLayer(doc()->s.active, doc()->s.active + 1); });
    connect(layersP_->down, &QToolButton::clicked, this, [this] { moveLayer(doc()->s.active, doc()->s.active - 1); });
    connect(layersP_->props, &QToolButton::clicked, this, [this] { layerProps(doc()->s.active); });
    connect(strip_, &ImageStrip::chosen, this, &MainWindow::setCurrent);
    connect(strip_, &ImageStrip::closeRequested, this, [this](int i) { closeDocument(i); });
    connect(canvas(), &Canvas::viewChanged, this, &MainWindow::updateStatus);
    connect(canvas(), &Canvas::mouseMoved, this, [this](const QPointF &p, bool in) {
        const int u = App::get()->units;
        if (!in || !doc()) { stPos_->clear(); return; }
        stPos_->setText(QString("%1, %2").arg(formatUnits(std::floor(p.x()), u, doc()->s.dpi), formatUnits(std::floor(p.y()), u, doc()->s.dpi)));
    });
    connect(App::get(), &App::viewChanged, this, [this] { updateStatus(); updateUi(); });
    connect(App::get(), &App::themeChanged, this, [this] { stIcon_->setPixmap(icon(toolInfo(toolId_).icon).pixmap(16, 16)); update(); });
    thumbTimer_.setSingleShot(true);
    thumbTimer_.setInterval(400);
    connect(&thumbTimer_, &QTimer::timeout, this, [this] { if (doc()) strip_->invalidate(doc()); });
}

QAction *MainWindow::act(QMenu *m, const QString &text, const QString &ic, const QString &key, std::function<void()> fn, bool needsDoc) {
    auto *a = new QAction(text, this);
    if (!ic.isEmpty()) a->setIcon(icon(ic));
    if (!key.isEmpty()) {
        QList<QKeySequence> ks;
        for (const QString &k : key.split('|')) ks << QKeySequence(k);
        a->setShortcuts(ks);
    }
    connect(a, &QAction::triggered, this, fn);
    if (m) m->addAction(a);
    addAction(a);
    if (needsDoc) needDoc_ << a;
    acts_[text] = a;
    return a;
}
bool MainWindow::triggerAction(const QString &n) {
    QAction *a = acts_.value(n);
    if (!a || !a->isEnabled()) return false;
    a->trigger();
    return true;
}

void MainWindow::buildMenus() {
    // ------------------------------------------------------------ File
    QMenu *m = menu_->addMenu("File");
    QAction *aNew = act(m, "New...", "new", "Ctrl+N", [this] {
        QSize sz(800, 600);
        const QImage clip = QApplication::clipboard()->image();
        if (!clip.isNull() && validSize(clip.size())) sz = clip.size();
        else if (doc()) sz = doc()->s.size;
        NewImageDialog d(sz, 96, this);
        if (execDialog(d)) newDocument(d.size(), d.dpi());
    }, false);
    QAction *aOpen = act(m, "Open...", "open", "Ctrl+O", [this] { openDialog(); }, false);
    QMenu *rec = m->addMenu(icon("recent"), "Open Recent");
    connect(rec, &QMenu::aboutToShow, this, [this, rec] {
        rec->clear();
        int i = 1;
        for (const QString &p : App::get()->recent)
            rec->addAction(QString("&%1 %2").arg(i++ % 10).arg(QFileInfo(p).fileName().replace('&', "&&")), this, [this, p] { openFiles({p}); })->setToolTip(p);
        if (rec->isEmpty()) rec->addAction("(none)")->setEnabled(false);
        else { rec->addSeparator(); rec->addAction("Clear List", this, [] { App::get()->recent.clear(); }); }
    });
    m->addSeparator();
    QAction *aSave = act(m, "Save", "save", "Ctrl+S", [this] { save(doc()); });
    act(m, "Save As...", "saveas", "Ctrl+Shift+S", [this] { saveAs(doc()); });
    act(m, "Save All", "", "Ctrl+Alt+S", [this] {
        for (int i = 0; i < docs_.size(); ++i)
            if (docs_[i]->isDirty()) { setCurrent(i); if (!save(docs_[i])) break; }
    });
    m->addSeparator();
    QAction *aPrint = act(m, "Print...", "print", "Ctrl+P", [this] { printDoc(); });
    m->addSeparator();
    act(m, "Close", "close", "Ctrl+W", [this] { closeDocument(cur_); });
    act(m, "Exit", "exit", "Ctrl+Q", [this] { close(); }, false);

    // ------------------------------------------------------------ Edit
    m = menu_->addMenu("Edit");
    QAction *aUndo = act(m, "Undo", "undo", "Ctrl+Z", [this] { undo(); });
    QAction *aRedo = act(m, "Redo", "redo", "Ctrl+Y|Ctrl+Shift+Z", [this] { redo(); });
    m->addSeparator();
    QAction *aCut = act(m, "Cut", "cut", "Ctrl+X", [this] { finish(); copy(false); eraseSelection("Cut", "cut"); });
    QAction *aCopy = act(m, "Copy", "copy", "Ctrl+C", [this] { copy(false); });
    act(m, "Copy Merged", "", "Ctrl+Shift+C", [this] { copy(true); });
    QAction *aPaste = act(m, "Paste", "paste", "Ctrl+V", [this] { paste(0); }, false);
    act(m, "Paste into New Layer", "", "Ctrl+Shift+V", [this] { paste(1); });
    act(m, "Paste into New Image", "", "Ctrl+Alt+V", [this] { paste(2); }, false);
    m->addSeparator();
    act(m, "Copy Selection", "", "", [this] { copySelection(); });
    QMenu *ps = m->addMenu("Paste Selection");
    const struct { const char *n, *ic; SelMode md; } pm[] = {{"Replace", "sel-replace", SelMode::Replace}, {"Add (union)", "sel-add", SelMode::Add},
        {"Subtract", "sel-subtract", SelMode::Subtract}, {"Intersect", "sel-intersect", SelMode::Intersect}, {"Invert (\"xor\")", "sel-invert", SelMode::Invert}};
    for (const auto &e : pm) { const SelMode md = e.md; act(ps, e.n, e.ic, "", [this, md] { pasteSelection(md); }); }
    m->addSeparator();
    act(m, "Erase Selection", "erase-sel", "Del", [this] { eraseSelection("Erase Selection", "erase-sel"); });
    act(m, "Fill Selection", "fill-sel", "Backspace", [this] { fillSelection(); });
    act(m, "Invert Selection", "invertsel", "Ctrl+I", [this] {
        edit("Invert Selection", "invertsel", [](Document *d) {
            QPainterPath p;
            p.addRect(d->rect());
            d->setSelection(Selection::fromPath(p, false).combined(d->s.sel, SelMode::Subtract, d->rect()));
        });
    });
    act(m, "Select All", "selectall", "Ctrl+A", [this] {
        edit("Select All", "selectall", [](Document *d) {
            QPainterPath p;
            p.addRect(d->rect());
            d->setSelection(Selection::fromPath(p, false));
        });
    });
    QAction *aDesel = act(m, "Deselect", "deselect", "Ctrl+D", [this] {
        edit("Deselect", "deselect", [](Document *d) { d->setSelection({}); });
    });

    // ------------------------------------------------------------ View
    m = menu_->addMenu("View");
    act(m, "Zoom In", "zoomin", "Ctrl++|Ctrl+=", [this] { canvas()->zoomIn(); });
    act(m, "Zoom Out", "zoomout", "Ctrl+-", [this] { canvas()->zoomOut(); });
    act(m, "Zoom to Window", "fit", "Ctrl+B", [this] { canvas()->fitWindow(true); });
    act(m, "Zoom to Selection", "", "Ctrl+Shift+B", [this] { if (!doc()->s.sel.isEmpty()) canvas()->zoomToRect(doc()->s.sel.bounds); });
    act(m, "Actual Size", "actual", "Ctrl+0|Ctrl+Shift+A", [this] { canvas()->setZoom(1); });
    m->addSeparator();
    QAction *aGrid = act(m, "Pixel Grid", "grid", "", [this] { App::get()->pixelGrid = acts_["Pixel Grid"]->isChecked(); App::get()->notifyView(); }, false);
    QAction *aRul = act(m, "Rulers", "ruler", "", [this] { App::get()->rulers = acts_["Rulers"]->isChecked(); App::get()->notifyView(); }, false);
    aGrid->setCheckable(true);
    aRul->setCheckable(true);
    m->addSeparator();
    auto *ug = new QActionGroup(this);
    int ui = 0;
    for (const char *n : {"Pixels", "Inches", "Centimeters"}) {
        const int k = ui++;
        QAction *a = act(m, n, "", "", [k] { App::get()->units = k; App::get()->notifyView(); }, false);
        a->setCheckable(true);
        ug->addAction(a);
    }
    m->addSeparator();
    QMenu *wm = m->addMenu("Windows");
    const char *wn[4] = {"Tools", "History", "Layers", "Colors"};
    for (int i = 0; i < 4; ++i) {
        act(wm, QString("%1 Window").arg(wn[i]), QString("win-%1").arg(QString(wn[i]).toLower()), QString("F%1").arg(5 + i),
            [this, i] { win_[i]->setVisible(win_[i]->isHidden()); win_[i]->raise(); }, false);
        act(nullptr, QString("Reset %1 Window").arg(wn[i]), "", QString("Ctrl+Shift+F%1").arg(5 + i), [this, i] { win_[i]->resetPlace(); }, false);
    }
    act(wm, "Reset Window Locations", "", "", [this] { for (auto *w : win_) w->resetPlace(); }, false);

    // ------------------------------------------------------------ Image
    m = menu_->addMenu("Image");
    QAction *aCrop = act(m, "Crop to Selection", "crop", "Ctrl+Shift+X", [this] { cropToSelection(); });
    act(m, "Resize...", "resize", "Ctrl+R", [this] { resizeImage(); });
    act(m, "Canvas Size...", "canvassize", "Ctrl+Shift+R", [this] { canvasSize(); });
    m->addSeparator();
    auto rot = [](int deg) { return [deg](const QImage &i) { return toArgb(i.transformed(QTransform().rotate(deg))); }; };
    auto flip = [](bool h) { return [h](const QImage &i) { return i.mirrored(h, !h); }; };
    act(m, "Flip Horizontal", "fliph", "", [=, this] { mapLayers("Flip Image Horizontal", "fliph", flip(true)); });
    act(m, "Flip Vertical", "flipv", "", [=, this] { mapLayers("Flip Image Vertical", "flipv", flip(false)); });
    m->addSeparator();
    act(m, "Rotate 90° Clockwise", "rot-cw", "Ctrl+H", [=, this] { mapLayers("Rotate 90° Clockwise", "rot-cw", rot(90)); });
    act(m, "Rotate 90° Counter-clockwise", "rot-ccw", "Ctrl+G", [=, this] { mapLayers("Rotate 90° Counter-clockwise", "rot-ccw", rot(270)); });
    act(m, "Rotate 180°", "rot-180", "Ctrl+J", [=, this] { mapLayers("Rotate 180°", "rot-180", [](const QImage &i) { return i.mirrored(true, true); }); });
    m->addSeparator();
    act(m, "Flatten", "flatten", "Ctrl+Shift+F", [this] {
        edit("Flatten", "flatten", [](Document *d) {
            Layer l = d->s.layers[0];
            l.img = d->flattened(d->rect());
            l.name = "Background";
            l.visible = true;
            l.opacity = 255;
            l.mode = BlendMode::Normal;
            d->s.layers = {l};
            d->s.active = 0;
        });
    });

    // ------------------------------------------------------------ Layers
    m = menu_->addMenu("Layers");
    act(m, "Add New Layer", "layer-add", "Ctrl+Shift+N", [this] { addLayer(); });
    act(m, "Delete Layer", "layer-del", "Ctrl+Shift+Del", [this] { deleteLayer(); });
    act(m, "Duplicate Layer", "layer-dup", "Ctrl+Shift+D", [this] { duplicateLayer(); });
    act(m, "Merge Layer Down", "layer-merge", "Ctrl+M", [this] { mergeDown(); });
    act(m, "Import From File...", "layer-import", "", [this] {
        const QStringList f = askOpenFiles(this, "Import From File", QSettings().value("lastDir").toString(), openFilter());
        if (!f.isEmpty()) importLayers(f);
    });
    m->addSeparator();
    act(m, "Flip Layer Horizontal", "fliph", "", [=, this] { mapLayers("Flip Layer Horizontal", "fliph", flip(true), true); });
    act(m, "Flip Layer Vertical", "flipv", "", [=, this] { mapLayers("Flip Layer Vertical", "flipv", flip(false), true); });
    act(m, "Rotate Layer 180°", "rot-180", "", [=, this] { mapLayers("Rotate Layer 180°", "rot-180", [](const QImage &i) { return i.mirrored(true, true); }, true); });
    act(m, "Rotate / Zoom...", "rotozoom", "Ctrl+Shift+Z", [this] { effect(rotateZoomEffect()); });
    acts_["Redo"]->setShortcuts({QKeySequence("Ctrl+Y")}); // Ctrl+Shift+Z é do Rotate / Zoom
    m->addSeparator();
    act(m, "Go to Top Layer", "", "Ctrl+Alt+PgUp", [this] { finish(); doc()->setActive(int(doc()->s.layers.size()) - 1); });
    act(m, "Go to Layer Above", "", "Alt+PgUp", [this] { finish(); doc()->setActive(doc()->s.active + 1); });
    act(m, "Go to Layer Below", "", "Alt+PgDown", [this] { finish(); doc()->setActive(doc()->s.active - 1); });
    act(m, "Go to Bottom Layer", "", "Ctrl+Alt+PgDown", [this] { finish(); doc()->setActive(0); });
    act(m, "Move Layer Up", "layer-up", "", [this] { moveLayer(doc()->s.active, doc()->s.active + 1); });
    act(m, "Move Layer Down", "layer-down", "", [this] { moveLayer(doc()->s.active, doc()->s.active - 1); });
    m->addSeparator();
    act(m, "Layer Properties...", "layer-props", "F4", [this] { layerProps(doc()->s.active); });

    // ------------------------------------------- Adjustments e Effects
    QMenu *adj = menu_->addMenu("Adjustments");
    QMenu *fx = menu_->addMenu("Effects");
    repeat_ = act(fx, "Repeat Last Effect", "", "Ctrl+F", [this] {
        const Effect *e = findEffect(lastFx_);
        if (e) applyEffect(*e, lastParams_);
    });
    fx->addSeparator();
    QMap<QString, QMenu *> cats;
    for (const Effect &e : allEffects()) {
        QMenu *t = adj;
        if (!e.category.isEmpty()) {
            if (!cats.contains(e.category)) cats[e.category] = fx->addMenu(e.category);
            t = cats[e.category];
        }
        const Effect *ep = &e;
        act(t, e.name + (e.params.isEmpty() && e.dialog.isEmpty() ? "" : "..."), e.icon.isEmpty() ? "effect" : e.icon, e.shortcut, [this, ep] { effect(*ep); });
    }

    // ------------------------------------------------------------ extras
    act(nullptr, "Settings...", "settings", "", [this] { SettingsDialog d(this); execDialog(d); }, false);
    act(nullptr, "Keyboard Shortcuts", "help", "F1", [this] {
        QString t = "<table cellspacing='0' cellpadding='3'>";
        auto row = [&](const QString &a, const QString &b) { t += "<tr><td><b>" + a.toHtmlEscaped() + "</b></td><td>" + b.toHtmlEscaped() + "</td></tr>"; };
        QMap<QString, QStringList> keys;
        for (const ToolInfo &ti : toolInfos()) keys[QString(QChar(ti.key))] << ti.name;
        for (auto it = keys.begin(); it != keys.end(); ++it) row(it.key(), it.value().join(" / "));
        row("X / C / D", "Swap colors / toggle active color / reset to black and white");
        row("[ and ]", "Brush width (Ctrl = 5 at a time)");
        row("Space or middle button", "Pan");
        row("Ctrl + wheel", "Zoom");
        row("Ctrl+Tab", "Next image");
        row("Enter / Esc", "Finish the current edit");
        for (auto it = acts_.begin(); it != acts_.end(); ++it)
            if (!it.value()->shortcut().isEmpty()) row(it.value()->shortcut().toString(QKeySequence::NativeText), QString(it.key()).remove("..."));
        t += "</table>";
        QDialog d(this);
        d.setWindowTitle("Help");
        auto *l = new QVBoxLayout(&d);
        auto *about = new QLabel("<h3>paint.debian " APP_VERSION "</h3>An independent image editor for Debian with the workflow of paint.net.<br>"
                                 "Not affiliated with paint.net, dotPDN LLC or the Debian Project.<h4>Keyboard shortcuts</h4>", &d);
        auto *sc = new QScrollArea(&d);
        sc->setWidget(new QLabel(t, sc));
        sc->setMinimumSize(480, 420);
        auto *bb = new QDialogButtonBox(QDialogButtonBox::Close, &d);
        connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
        l->addWidget(about);
        l->addWidget(sc);
        l->addWidget(bb);
        execDialog(d);
    }, false);
    act(nullptr, "Next Image", "", "Ctrl+Tab", [this] { if (docs_.size() > 1) setCurrent((cur_ + 1) % int(docs_.size())); });
    act(nullptr, "Previous Image", "", "Ctrl+Shift+Tab", [this] { if (docs_.size() > 1) setCurrent((cur_ + int(docs_.size()) - 1) % int(docs_.size())); });

    const QList<QList<QAction *>> groups{{aNew, aOpen, aSave}, {aPrint}, {aCut, aCopy, aPaste}, {aCrop, aDesel}, {aUndo, aRedo}, {aGrid, aRul}};
    for (const auto &gr : groups) {
        if (!bar_->actions().isEmpty()) bar_->addSeparator();
        for (QAction *a : gr) bar_->addAction(a);
    }
    for (QAction *a : bar_->actions()) {
        if (a->isSeparator()) continue;
        bar_->widgetForAction(a)->setFocusPolicy(Qt::NoFocus);
        if (!a->shortcut().isEmpty()) a->setToolTip(QString(a->text()).remove("...") + " (" + a->shortcut().toString(QKeySequence::NativeText) + ")");
    }
}

void MainWindow::showEvent(QShowEvent *) {
    if (shownOnce_) return;
    shownOnce_ = true;
    QTimer::singleShot(0, this, [this] {
        for (auto *w : win_) w->restorePlace();
        canvas()->setFocus();
        if (canvas()->isFit()) canvas()->fitWindow();
    });
}

// ================================================================ estado
void MainWindow::finish() { if (toolId_ < ToolId::Count && !tools_.isEmpty()) tools_[int(toolId_)]->finish(); }

void MainWindow::selectTool(ToolId id) {
    if (id != toolId_) { finish(); prevTool_ = toolId_; }
    toolId_ = id;
    Tool *t = tools_[int(id)];
    t->activate();
    canvas()->setTool(t);
    options_->setTool(t);
    historyP_->setTool(t);
    toolsP_->setCurrent(id);
    stIcon_->setPixmap(icon(t->info().icon).pixmap(16, 16));
    stHelp_->setText(t->info().help);
    stHelp_->setToolTip(t->info().help);
    updateUi();
}

void MainWindow::updateUi() {
    if (acts_.isEmpty() || tools_.isEmpty()) return;
    Document *d = doc();
    for (QAction *a : std::as_const(needDoc_)) a->setEnabled(d);
    Tool *t = tools_[int(toolId_)];
    const bool pend = t->pending();
    acts_["Undo"]->setEnabled(d && (pend || d->canUndo()));
    acts_["Redo"]->setEnabled(d && (pend ? t->canRedoStep() : d->canRedo()));
    const bool sel = d && !d->s.sel.isEmpty();
    for (const char *n : {"Crop to Selection", "Deselect", "Invert Selection", "Copy Selection", "Zoom to Selection"}) acts_[n]->setEnabled(sel);
    const int n = d ? int(d->s.layers.size()) : 0, a = d ? d->s.active : 0;
    acts_["Delete Layer"]->setEnabled(n > 1);
    acts_["Merge Layer Down"]->setEnabled(a > 0);
    for (const char *k : {"Move Layer Up", "Go to Layer Above", "Go to Top Layer"}) acts_[k]->setEnabled(a < n - 1);
    for (const char *k : {"Move Layer Down", "Go to Layer Below", "Go to Bottom Layer"}) acts_[k]->setEnabled(a > 0);
    acts_["Flatten"]->setEnabled(n > 1 || (n == 1 && (!d->s.layers[0].visible || d->s.layers[0].opacity < 255)));
    repeat_->setEnabled(d && !lastFx_.isEmpty());
    if (!lastFx_.isEmpty()) repeat_->setText("Repeat " + lastFx_);
    acts_["Pixel Grid"]->setChecked(App::get()->pixelGrid);
    acts_["Rulers"]->setChecked(App::get()->rulers);
    acts_[QStringList{"Pixels", "Inches", "Centimeters"}[App::get()->units]]->setChecked(true);
    stUnits_->setCurrentIndex(App::get()->units);
    setWindowModified(false);
    setWindowTitle(d ? QString("%1%2 - paint.debian").arg(d->isDirty() ? "* " : "", d->title()) : QString("paint.debian"));
    strip_->setDocuments(docs_, cur_);
    updateStatus();
}

void MainWindow::updateStatus() {
    Document *d = doc();
    const int u = App::get()->units;
    if (!d) { for (QLabel *l : {stSel_, stSize_, stPos_}) l->clear(); return; }
    const double dpi = d->s.dpi;
    stSize_->setText(QString("%1 × %2").arg(formatUnits(d->s.size.width(), u, dpi), formatUnits(d->s.size.height(), u, dpi)));
    const QRect b = d->s.sel.bounds;
    stSel_->setText(d->s.sel.isEmpty() ? QString()
        : QString("Selection: %1, %2  ·  %3 × %4 %5   ").arg(formatUnits(b.x(), u, dpi), formatUnits(b.y(), u, dpi),
              formatUnits(b.width(), u, dpi), formatUnits(b.height(), u, dpi), unitSuffix(u)));
    const double z = canvas()->zoom();
    if (!stZoom_->lineEdit()->hasFocus()) stZoom_->setCurrentText(QString::number(z * 100, 'f', z < 0.1 ? 1 : 0) + "%");
    if (!stSlider_->isSliderDown()) stSlider_->setValue(qRound(std::log10(z) * 100));
}

void MainWindow::addDocument(Document *d) {
    d->setParent(this);
    connect(d, &Document::historyChanged, this, [this, d] {
        if (d != doc()) return;
        for (Tool *t : std::as_const(tools_)) t->documentReset();
        updateUi();
    });
    connect(d, &Document::structureChanged, this, [this, d] { if (d == doc()) updateUi(); });
    connect(d, &Document::sizeChanged, this, [this, d] { if (d == doc()) updateUi(); });
    connect(d, &Document::selectionChanged, this, [this, d] { if (d == doc()) { updateStatus(); for (const char *n : {"Crop to Selection", "Deselect", "Invert Selection", "Copy Selection", "Zoom to Selection"}) acts_[n]->setEnabled(!d->s.sel.isEmpty()); } });
    connect(d, &Document::pixelsChanged, this, [this, d] { if (d == doc() && !thumbTimer_.isActive()) thumbTimer_.start(); });
    docs_ << d;
    setCurrent(int(docs_.size()) - 1);
}

void MainWindow::setCurrent(int i) {
    finish();
    if (doc() && thumbTimer_.isActive()) { thumbTimer_.stop(); strip_->invalidate(doc()); }
    cur_ = docs_.isEmpty() ? -1 : qBound(0, i, int(docs_.size()) - 1);
    Document *d = doc();
    canvas()->setDocument(d);
    historyP_->setDocument(d);
    layersP_->setDocument(d);
    for (Tool *t : std::as_const(tools_)) t->documentReset();
    if (!tools_.isEmpty()) tools_[int(toolId_)]->activate();
    canvas()->setFocus();
    updateUi();
}

void MainWindow::newDocument(QSize size, double dpi) {
    auto *d = new Document(size);
    d->s.dpi = dpi;
    d->untitledNumber = ++untitled_;
    addDocument(d);
}

void MainWindow::openFiles(const QStringList &paths) {
    for (const QString &p0 : paths) {
        const QString p = QFileInfo(p0).absoluteFilePath();
        int existing = -1;
        for (int i = 0; i < docs_.size(); ++i) if (docs_[i]->path == p) existing = i;
        if (existing >= 0) { setCurrent(existing); continue; }
        DocState st;
        QByteArray fmt;
        QString err;
        QApplication::setOverrideCursor(Qt::WaitCursor);
        const bool ok = loadImage(p, &st, &fmt, &err);
        QApplication::restoreOverrideCursor();
        if (!ok) {
            App::get()->recent.removeAll(p);
            showMessage(this, QMessageBox::Warning, "Open", QString("The file could not be opened:\n%1\n\n%2").arg(p, err));
            continue;
        }
        // Substitui a imagem vazia inicial, se ela não foi usada.
        Document *blank = nullptr;
        if (docs_.size() == 1 && docs_[0]->path.isEmpty() && docs_[0]->history().empty() && !docs_[0]->isDirty() && !tools_[int(toolId_)]->pending()) blank = docs_[0];
        auto *d = new Document(st);
        d->path = p;
        d->format = fmt;
        addDocument(d);
        if (blank) {
            docs_.removeAll(blank);
            cur_ = int(docs_.indexOf(d)); // o índice muda com a remoção
            blank->deleteLater();
        }
        App::get()->addRecent(p);
        QSettings().setValue("lastDir", QFileInfo(p).absolutePath());
    }
    updateUi();
}

void MainWindow::openDialog() {
    const QStringList f = askOpenFiles(this, "Open", QSettings().value("lastDir", QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)).toString(), openFilter());
    if (!f.isEmpty()) openFiles(f);
}

bool MainWindow::confirmClose(Document *d) {
    if (!d->isDirty()) return true;
    QMessageBox b(QMessageBox::Question, "Unsaved Changes", QString("Save changes to \"%1\"?").arg(d->title()), QMessageBox::NoButton, this);
    auto *s = b.addButton("Save", QMessageBox::AcceptRole);
    auto *n = b.addButton("Don't Save", QMessageBox::DestructiveRole);
    b.addButton("Cancel", QMessageBox::RejectRole);
    b.setDefaultButton(s);
    b.setIconPixmap(QPixmap::fromImage(thumbnail(d->composite(), {160, 120})));
    execDialog(b);
    if (b.clickedButton() == s) return save(d);
    return b.clickedButton() == n;
}

bool MainWindow::closeDocument(int i) {
    if (i < 0 || i >= docs_.size()) return true;
    finish();
    Document *d = docs_[i];
    if (d->isDirty()) setCurrent(i);
    if (!confirmClose(d)) return false;
    Document *keep = doc() == d ? nullptr : doc();
    docs_.removeAt(i);
    if (keep) { cur_ = int(docs_.indexOf(keep)); updateUi(); }
    else { cur_ = -1; setCurrent(qMin(i, int(docs_.size()) - 1)); }
    d->deleteLater();
    return true;
}

void MainWindow::saveWindowState() {
    QSettings().setValue("geometry", saveGeometry());
    for (auto *w : win_) w->savePlace();
    App::get()->save();
}
void MainWindow::closeEvent(QCloseEvent *e) {
    finish();
    for (int i = 0; i < docs_.size(); ++i) {
        if (!docs_[i]->isDirty()) continue;
        setCurrent(i);
        if (!confirmClose(docs_[i])) { e->ignore(); return; }
    }
    saveWindowState();
    e->accept();
}

// ================================================================ salvar
bool MainWindow::save(Document *d) {
    finish();
    const FileType *t = typeForFormat(d->format);
    const FileType *tp = typeForPath(d->path);
    // Nunca grava num formato diferente do indicado pela extensão.
    if (d->path.isEmpty() || !t || !tp || tp->fmt != t->fmt) return saveAs(d);
    return writeDocument(d, d->path, *t);
}

bool MainWindow::saveAs(Document *d) {
    finish();
    QStringList filters;
    for (const FileType &t : saveTypes()) filters << t.name + " (*." + t.exts.join(" *.") + ")";
    const FileType *cur = typeForFormat(d->format);
    int sel = 0;
    const QByteArray want = cur ? cur->fmt : d->s.layers.size() > 1 ? QByteArray("ora") : QByteArray("png");
    for (int i = 0; i < saveTypes().size(); ++i) if (saveTypes()[i].fmt == want) sel = i;
    QString filter = filters[sel];
    QString start = d->path;
    if (start.isEmpty())
        start = QSettings().value("lastDir", QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)).toString() + "/" + d->title() + "." + saveTypes()[sel].exts[0];
    QString path = askSaveFile(this, "Save As", start, filters.join(";;"), &filter);
    if (path.isEmpty()) return false;
    const FileType *t = typeForPath(path);
    const FileType *chosen = &saveTypes()[qMax(0, int(filters.indexOf(filter)))];
    if (!t) {
        t = chosen;
        path += "." + t->exts[0];
        if (QFileInfo::exists(path) &&
            showMessage(this, QMessageBox::Question, "Save As", QString("\"%1\" already exists. Replace it?").arg(QFileInfo(path).fileName()), QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes)
            return false;
    }
    return writeDocument(d, path, *t);
}

bool MainWindow::writeDocument(Document *d, QString path, const FileType &t) {
    QVariantMap opts = t.options ? defaultSaveOptions(t.fmt) : QVariantMap();
    if (t.options) {
        const QVariantMap last = QSettings().value("save/" + t.fmt).toMap();
        for (auto it = opts.begin(); it != opts.end(); ++it) if (last.contains(it.key())) *it = last[it.key()];
        if (d->format == t.fmt && !d->saveOptions.isEmpty()) opts = d->saveOptions;
        QImage merged = d->flattened(d->rect());
        for (;;) {
            SaveConfigDialog dlg(merged, t, opts, this);
            const int r = execDialog(dlg);
            opts = dlg.opts;
            if (r == 2) continue; // "Defaults": reabre com os valores padrão
            if (r != QDialog::Accepted) return false;
            break;
        }
    }
    if (!t.layers && d->s.layers.size() > 1) {
        QMessageBox b(QMessageBox::Information, "Save", "This file type does not support layers, so the image must be flattened.\n\nTo keep the layers, save it as OpenRaster (.ora).", QMessageBox::NoButton, this);
        auto *f = b.addButton("Flatten", QMessageBox::AcceptRole);
        b.addButton("Cancel", QMessageBox::RejectRole);
        execDialog(b);
        if (b.clickedButton() != f) return false;
        if (doc() != d) setCurrent(int(docs_.indexOf(d)));
        triggerAction("Flatten");
    }
    QString err;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const bool ok = saveDocument(d, path, t.fmt, opts, &err);
    QApplication::restoreOverrideCursor();
    if (!ok) {
        showMessage(this, QMessageBox::Critical, "Save", QString("The image could not be saved:\n%1\n\n%2").arg(path, err));
        return false;
    }
    d->path = path;
    d->format = t.fmt;
    d->saveOptions = opts;
    if (t.options) QSettings().setValue("save/" + t.fmt, opts);
    QSettings().setValue("lastDir", QFileInfo(path).absolutePath());
    App::get()->addRecent(path);
    d->markSaved();
    updateUi();
    return true;
}

void MainWindow::printDoc() {
    finish();
    QPrinter pr(QPrinter::HighResolution);
    pr.setDocName(doc()->title());
    if (doc()->s.size.width() > doc()->s.size.height()) pr.setPageOrientation(QPageLayout::Landscape);
    QPrintDialog dlg(&pr, this);
    if (execDialog(dlg) != QDialog::Accepted) return;
    const QImage img = doc()->flattened(doc()->rect());
    QPainter p;
    if (!p.begin(&pr)) { showMessage(this, QMessageBox::Warning, "Print", "The printer could not be started."); return; }
    const QRectF page = pr.pageLayout().paintRectPixels(pr.resolution());
    QSizeF s = QSizeF(img.size()) * (pr.resolution() / doc()->s.dpi);
    if (s.width() > page.width() || s.height() > page.height()) s.scale(page.size(), Qt::KeepAspectRatio);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(QRectF(QPointF(0, 0), s), img);
}

// ================================================================ edição
void MainWindow::edit(const QString &name, const QString &ic, const std::function<void(Document *)> &fn) {
    Document *d = doc();
    if (!d) return;
    finish();
    const QSize old = d->s.size;
    d->begin();
    fn(d);
    d->commit(name, ic);
    if (d->s.size != old) emit d->sizeChanged();
    d->structure();
    emit d->selectionChanged();
}

void MainWindow::mapLayers(const QString &name, const QString &ic, const std::function<QImage(const QImage &)> &fn, bool only) {
    edit(name, ic, [&](Document *d) {
        if (only) { d->layer().img = fn(d->layer().img); return; }
        for (Layer &l : d->s.layers) l.img = fn(l.img);
        d->s.size = d->s.layers[0].img.size();
        d->s.sel = Selection();
    });
}

void MainWindow::undo() {
    if (!doc()) return;
    if (!tools_[int(toolId_)]->undoStep()) doc()->undo();
    updateUi();
}
void MainWindow::redo() {
    if (!doc()) return;
    Tool *t = tools_[int(toolId_)];
    if (t->pending()) t->redoStep(); else doc()->redo();
    updateUi();
}
void MainWindow::jump(int pos) {
    Document *d = doc();
    if (!d) return;
    Tool *t = tools_[int(toolId_)];
    if (t->pending()) {
        if (pos > d->historyPos()) return;
        t->cancel();
    }
    d->jumpTo(pos);
    updateUi();
}

static QByteArray packSelection(const Selection &s) {
    QByteArray b;
    QDataStream ds(&b, QIODevice::WriteOnly);
    ds << s.bounds << s.mask;
    return b;
}
static Selection unpackSelection(const QByteArray &b) {
    QDataStream ds(b);
    QRect r;
    QImage m;
    ds >> r >> m;
    if (ds.status() != QDataStream::Ok || m.isNull() || m.size() != r.size() || m.format() != QImage::Format_Grayscale8) return {};
    return Selection::fromMask(m, r.topLeft());
}

void MainWindow::copy(bool merged) {
    finish();
    Document *d = doc();
    Selection s = d->s.sel.clipped(d->rect());
    if (s.isEmpty()) {
        QPainterPath p;
        p.addRect(d->rect());
        s = Selection::fromPath(p, false);
    }
    QImage img = merged ? d->flattened(s.bounds) : d->layer().img.copy(s.bounds);
    for (int y = 0; y < img.height(); ++y) {
        QRgb *l = reinterpret_cast<QRgb *>(img.scanLine(y));
        const uchar *m = s.mask.constScanLine(y);
        for (int x = 0; x < img.width(); ++x) {
            const int a = div255(qAlpha(l[x]) * m[x]);
            l[x] = a ? (l[x] & 0xFFFFFF) | uint(a) << 24 : kTransparent;
        }
    }
    auto *md = new QMimeData;
    md->setImageData(img);
    md->setData(kSelMime, packSelection(s));
    QApplication::clipboard()->setMimeData(md);
}

void MainWindow::paste(int where) {
    finish();
    const QMimeData *md = QApplication::clipboard()->mimeData();
    QImage img;
    Selection sel;
    if (md && md->hasImage()) {
        img = qvariant_cast<QImage>(md->imageData());
        if (md->hasFormat(kSelMime)) sel = unpackSelection(md->data(kSelMime));
    } else if (md && md->hasUrls()) {
        for (const QUrl &u : md->urls()) {
            if (!u.isLocalFile()) continue;
            DocState st;
            QByteArray f;
            QString e;
            if (!loadImage(u.toLocalFile(), &st, &f, &e)) continue;
            img = Document(st).flattened(QRect(QPoint(), st.size));
            break;
        }
    }
    if (img.isNull() || !validSize(img.size())) {
        showMessage(this, QMessageBox::Information, "Paste", "The clipboard does not contain an image.");
        return;
    }
    img = toArgb(img);
    if (sel.bounds.size() != img.size()) sel = Selection();
    if (where == 2 || !doc()) {
        DocState st;
        st.size = img.size();
        Layer l;
        l.name = "Background";
        l.img = img;
        st.layers = {l};
        auto *d = new Document(st);
        d->baseName = "Paste into New Image";
        d->baseIcon = "paste";
        d->untitledNumber = ++untitled_;
        addDocument(d);
        d->markUnsaved();
        return;
    }
    Document *d = doc();
    QSize grow = d->s.size;
    if (img.width() > grow.width() || img.height() > grow.height()) {
        QMessageBox b(QMessageBox::Question, "Paste", "The image being pasted is larger than the canvas. What would you like to do?", QMessageBox::NoButton, this);
        auto *ex = b.addButton("Expand canvas", QMessageBox::AcceptRole);
        auto *keep = b.addButton("Keep canvas size", QMessageBox::DestructiveRole);
        b.addButton("Cancel", QMessageBox::RejectRole);
        execDialog(b);
        if (b.clickedButton() == ex) grow = grow.expandedTo(img.size());
        else if (b.clickedButton() != keep) return;
    }
    if (!validSize(grow)) return;
    // Cola no lugar de origem; se ele não estiver visível, no canto da área visível.
    Canvas *c = canvas();
    const QRect visible = QRectF(c->toDoc(QPointF(0, 0)), c->toDoc(QPointF(c->width(), c->height()))).toAlignedRect() & QRect(QPoint(), grow);
    QPoint at = sel.isEmpty() ? visible.topLeft() : sel.bounds.topLeft();
    if (sel.isEmpty() || !QRect(at, img.size()).intersects(visible))
        at = QPoint(qBound(0, visible.x(), qMax(0, grow.width() - img.width())), qBound(0, visible.y(), qMax(0, grow.height() - img.height())));
    selectTool(ToolId::MovePixels);
    const QSize old = d->s.size;
    beginPaste(tools_[int(ToolId::MovePixels)], img, sel, at, where == 1 ? "Paste into New Layer" : "Paste", [=] {
        if (grow != d->s.size) {
            for (Layer &l : d->s.layers) {
                QImage n = newImage(grow, &l == &d->s.layers[0] ? App::get()->secondary : kTransparent);
                for (int y = 0; y < l.img.height(); ++y) memcpy(n.scanLine(y), l.img.constScanLine(y), size_t(l.img.width()) * 4);
                l.img = n;
            }
            d->s.size = grow;
        }
        if (where == 1) {
            Layer l;
            l.id = d->nextLayerId();
            l.name = QString("Layer %1").arg(d->s.layers.size() + 1);
            l.img = newImage(d->s.size, kTransparent);
            d->s.layers.insert(++d->s.active, l);
        }
    });
    if (old != d->s.size) emit d->sizeChanged();
    d->structure();
    c->setFocus();
    updateUi();
}

void MainWindow::eraseSelection(const QString &name, const QString &ic) {
    edit(name, ic, [](Document *d) {
        QImage &img = d->layer().img;
        const Selection s = d->s.sel;
        const QRect r = s.isEmpty() ? d->rect() : s.bounds & d->rect();
        for (int y = r.top(); y <= r.bottom(); ++y) {
            QRgb *l = reinterpret_cast<QRgb *>(img.scanLine(y));
            for (int x = r.left(); x <= r.right(); ++x) {
                const int a = s.isEmpty() ? 0 : div255(qAlpha(l[x]) * (255 - s.at(x, y)));
                l[x] = a ? (l[x] & 0xFFFFFF) | uint(a) << 24 : kTransparent;
            }
        }
        if (!s.isEmpty()) d->s.sel = Selection();
    });
}
void MainWindow::fillSelection() {
    edit("Fill Selection", "fill-sel", [](Document *d) {
        QImage &img = d->layer().img;
        const Selection s = d->s.sel;
        const QRect r = s.isEmpty() ? d->rect() : s.bounds & d->rect();
        const QRgb c = App::get()->primary;
        for (int y = r.top(); y <= r.bottom(); ++y) {
            QRgb *l = reinterpret_cast<QRgb *>(img.scanLine(y));
            for (int x = r.left(); x <= r.right(); ++x) l[x] = lerpPixel(l[x], c, s.isEmpty() ? 255 : s.at(x, y));
        }
    });
}
void MainWindow::copySelection() {
    finish();
    auto *md = new QMimeData;
    md->setData(kSelMime, packSelection(doc()->s.sel));
    QApplication::clipboard()->setMimeData(md);
}
void MainWindow::pasteSelection(SelMode m) {
    const QMimeData *md = QApplication::clipboard()->mimeData();
    const Selection s = md && md->hasFormat(kSelMime) ? unpackSelection(md->data(kSelMime)) : Selection();
    if (s.isEmpty()) { showMessage(this, QMessageBox::Information, "Paste Selection", "The clipboard does not contain a selection."); return; }
    edit("Paste Selection", "paste", [&](Document *d) { d->s.sel = d->s.sel.combined(s, m, d->rect()); });
}

// ================================================================ imagem
void MainWindow::cropToSelection() {
    const Selection s = doc()->s.sel.clipped(doc()->rect());
    if (s.isEmpty()) return;
    edit("Crop to Selection", "crop", [&](Document *d) {
        for (Layer &l : d->s.layers) {
            l.img = l.img.copy(s.bounds);
            for (int y = 0; y < l.img.height(); ++y) {
                QRgb *p = reinterpret_cast<QRgb *>(l.img.scanLine(y));
                const uchar *m = s.mask.constScanLine(y);
                for (int x = 0; x < l.img.width(); ++x) {
                    if (m[x] == 255) continue;
                    const int a = div255(qAlpha(p[x]) * m[x]);
                    p[x] = a ? (p[x] & 0xFFFFFF) | uint(a) << 24 : kTransparent;
                }
            }
        }
        d->s.size = s.bounds.size();
        d->s.sel = Selection();
    });
}
void MainWindow::resizeImage() {
    finish();
    ResizeDialog dlg(doc()->s.size, doc()->s.dpi, false, 0, this);
    if (!execDialog(dlg) || (dlg.size() == doc()->s.size && dlg.dpi() == doc()->s.dpi)) return;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    edit("Resize", "resize", [&](Document *d) {
        if (dlg.size() != d->s.size) {
            for (Layer &l : d->s.layers) l.img = resampleImage(l.img, dlg.size(), dlg.resample());
            d->s.sel = Selection();
        }
        d->s.size = dlg.size();
        d->s.dpi = dlg.dpi();
    });
    QApplication::restoreOverrideCursor();
}
void MainWindow::canvasSize() {
    finish();
    ResizeDialog dlg(doc()->s.size, doc()->s.dpi, true, anchor_, this);
    if (!execDialog(dlg)) return;
    anchor_ = dlg.anchor();
    const QSize n = dlg.size(), o = doc()->s.size;
    if (n == o && dlg.dpi() == doc()->s.dpi) return;
    const QPoint at((n.width() - o.width()) * (anchor_ % 3) / 2, (n.height() - o.height()) * (anchor_ / 3) / 2);
    edit("Canvas Size", "canvassize", [&](Document *d) {
        for (int i = 0; i < d->s.layers.size(); ++i) {
            // A camada de fundo é completada com a cor secundária.
            QImage img = newImage(n, i == 0 ? App::get()->secondary : kTransparent);
            const QRect r = QRect(at, o) & img.rect();
            for (int y = r.top(); y <= r.bottom(); ++y)
                memcpy(img.scanLine(y) + r.x() * 4, d->s.layers[i].img.constScanLine(y - at.y()) + (r.x() - at.x()) * 4, size_t(r.width()) * 4);
            d->s.layers[i].img = img;
        }
        d->s.size = n;
        d->s.dpi = dlg.dpi();
        d->s.sel = Selection();
    });
}

// ================================================================ camadas
void MainWindow::addLayer() {
    edit("Add New Layer", "layer-add", [](Document *d) {
        Layer l;
        l.id = d->nextLayerId();
        l.name = QString("Layer %1").arg(d->s.layers.size() + 1);
        l.img = newImage(d->s.size, kTransparent);
        d->s.layers.insert(++d->s.active, l);
    });
}
void MainWindow::deleteLayer() {
    if (!doc() || doc()->s.layers.size() < 2) return;
    edit("Delete Layer", "layer-del", [](Document *d) {
        d->s.layers.removeAt(d->s.active);
        d->s.active = qMax(0, d->s.active - 1);
    });
}
void MainWindow::duplicateLayer() {
    edit("Duplicate Layer", "layer-dup", [](Document *d) {
        Layer l = d->layer();
        l.id = d->nextLayerId();
        l.name += " copy";
        d->s.layers.insert(++d->s.active, l);
    });
}
void MainWindow::mergeDown() {
    if (!doc() || doc()->s.active < 1) return;
    edit("Merge Layer Down", "layer-merge", [](Document *d) {
        const Layer up = d->layer();
        if (up.visible) blendImage(d->s.layers[d->s.active - 1].img, up.img, {}, up.mode, up.opacity);
        d->s.layers.removeAt(d->s.active);
        --d->s.active;
    });
}
void MainWindow::moveLayer(int from, int to) {
    Document *d = doc();
    if (!d || from == to || qMin(from, to) < 0 || qMax(from, to) >= d->s.layers.size()) return;
    edit(to > from ? "Move Layer Up" : "Move Layer Down", to > from ? "layer-up" : "layer-down", [=](Document *q) {
        const int activeId = q->layer().id;
        q->s.layers.move(from, to);
        q->s.active = q->indexOfLayer(activeId);
    });
}
void MainWindow::importLayers(QStringList files) {
    if (!doc()) { openFiles(files); return; }
    QVector<Layer> add;
    QSize size = doc()->s.size;
    for (const QString &f : files) {
        DocState st;
        QByteArray fmt;
        QString err;
        if (!loadImage(f, &st, &fmt, &err)) { showMessage(this, QMessageBox::Warning, "Import From File", f + "\n\n" + err); continue; }
        size = size.expandedTo(st.size);
        for (Layer &l : st.layers) { if (st.layers.size() == 1) l.name = QFileInfo(f).fileName(); add << l; }
    }
    if (add.isEmpty() || !validSize(size)) return;
    edit("Import From File", "layer-import", [&](Document *d) {
        for (Layer &l : add) { l.id = d->nextLayerId(); d->s.layers.insert(++d->s.active, l); }
        for (Layer &l : d->s.layers) {
            if (l.img.size() == size) continue;
            QImage n = newImage(size, kTransparent);
            for (int y = 0; y < l.img.height(); ++y) memcpy(n.scanLine(y), l.img.constScanLine(y), size_t(l.img.width()) * 4);
            l.img = n;
        }
        d->s.size = size;
    });
}
void MainWindow::toggleLayer(int i) {
    edit("Layer Visibility", "layer", [i](Document *d) { d->s.layers[i].visible = !d->s.layers[i].visible; });
}
void MainWindow::layerProps(int i) {
    finish();
    Document *d = doc();
    d->begin();
    LayerDialog dlg(d, i, this);
    if (execDialog(dlg)) { d->commit("Layer Properties", "layer-props"); updateUi(); }
    else d->cancelEdit();
}

// ================================================================ efeitos
void MainWindow::effect(const Effect &fx) {
    Document *d = doc();
    if (!d) return;
    finish();
    if (fx.params.isEmpty() && fx.dialog.isEmpty()) { applyEffect(fx, {}); return; }
    QVariantMap params;
    QImage res;
    {
        EffectDialog dlg(fx, d, this);
        if (!execDialog(dlg)) return;
        params = dlg.params;
        res = dlg.result();
    }
    edit(fx.name, fx.icon.isEmpty() ? "effect" : fx.icon, [&](Document *q) { q->layer().img = res; });
    if (!fx.category.isEmpty()) { lastFx_ = fx.name; lastParams_ = params; }
    updateUi();
}
void MainWindow::applyEffect(const Effect &fx, const QVariantMap &params) {
    Document *d = doc();
    if (!d) return;
    finish();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    EffectCtx c;
    c.src = d->layer().img;
    c.sel = d->s.sel.isEmpty() ? d->rect() : d->s.sel.bounds & d->rect();
    c.p = params;
    c.primary = App::get()->primary;
    c.secondary = App::get()->secondary;
    const QImage res = runEffect(fx, c, d->s.sel);
    edit(fx.name, fx.icon.isEmpty() ? "effect" : fx.icon, [&](Document *q) { q->layer().img = res; });
    QApplication::restoreOverrideCursor();
    if (!fx.category.isEmpty()) { lastFx_ = fx.name; lastParams_ = params; updateUi(); }
}

// ================================================================ entrada
void MainWindow::keyPressEvent(QKeyEvent *e) {
    const auto mods = e->modifiers() & ~Qt::KeypadModifier;
    App *a = App::get();
    if (e->key() == Qt::Key_Escape && mods == Qt::NoModifier) { triggerAction("Deselect"); return; }
    if (e->key() == Qt::Key_BracketLeft || e->key() == Qt::Key_BracketRight) {
        const int step = (mods & Qt::ControlModifier) ? 5 : 1;
        a->opt.brushSize = qBound(1, a->opt.brushSize + (e->key() == Qt::Key_BracketRight ? step : -step), 2000);
        a->notifyOptions();
        canvas()->update();
        return;
    }
    if (mods == Qt::NoModifier || mods == Qt::ShiftModifier) {
        if (mods == Qt::NoModifier) {
            if (e->key() == Qt::Key_X) { a->swapColors(); return; }
            if (e->key() == Qt::Key_C) { a->setEditPrimary(!a->editPrimary); return; }
            if (e->key() == Qt::Key_D) { a->resetColors(); return; }
        }
        // A mesma tecla alterna entre as ferramentas que a compartilham.
        QVector<ToolId> same;
        for (const ToolInfo &t : toolInfos()) if (int(t.key) == e->key()) same << t.id;
        if (!same.isEmpty()) {
            const int i = int(same.indexOf(toolId_)), n = int(same.size());
            selectTool(same[i < 0 ? 0 : (i + (mods == Qt::ShiftModifier ? n - 1 : 1)) % n]);
            return;
        }
    }
    QMainWindow::keyPressEvent(e);
}

void MainWindow::dragEnterEvent(QDragEnterEvent *e) {
    if (e->mimeData()->hasUrls()) e->acceptProposedAction();
}
void MainWindow::dropEvent(QDropEvent *e) {
    QStringList files;
    for (const QUrl &u : e->mimeData()->urls()) if (u.isLocalFile()) files << u.toLocalFile();
    if (files.isEmpty()) return;
    e->acceptProposedAction();
    const QPoint gp = mapToGlobal(e->position().toPoint());
    QTimer::singleShot(0, this, [=, this] {
        if (!doc()) { openFiles(files); return; }
        QMenu m;
        QAction *open = m.addAction(icon("open"), "Open");
        QAction *layers = m.addAction(icon("layer-import"), "Add Layers");
        m.addSeparator();
        m.addAction("Cancel");
        QAction *r = m.exec(gp);
        if (r == open) openFiles(files);
        else if (r == layers) importLayers(files);
    });
}
