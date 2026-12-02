#include "optionsbar.h"
#include "icons.h"

static QPixmap shapeIcon(int s) {
    QPixmap pm(40, 40);
    pm.setDevicePixelRatio(2);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor(35, 105, 171), 1));
    p.setBrush(QColor(125, 185, 238));
    p.drawPath(shapePath(s, QRectF(2, 3, 16, 14), 4));
    return pm;
}
static QPixmap dashIcon(int d) {
    QPixmap pm(48, 16);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    static const Qt::PenStyle s[] = {Qt::SolidLine, Qt::DashLine, Qt::DotLine, Qt::DashDotLine, Qt::DashDotDotLine};
    p.setPen(QPen(QApplication::palette().color(QPalette::Text), 2, s[d], Qt::FlatCap));
    p.drawLine(2, 8, 46, 8);
    return pm;
}

void OptionsBar::group(uint flag, const QList<QWidget *> &ws) {
    auto *box = new QWidget(this);
    auto *h = new QHBoxLayout(box);
    h->setContentsMargins(3, 0, 3, 0);
    h->setSpacing(2);
    box->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    for (QWidget *w : ws) { w->setParent(box); h->addWidget(w); }
    items_.append({flag, addWidget(box)});
}

OptionsBar::OptionsBar(QWidget *parent) : QToolBar(parent) {
    setMovable(false);
    setIconSize({16, 16});
    setFixedHeight(36);
    setStyleSheet("QToolBar{border:0;spacing:0;padding:1px}");
    ToolOptions &o = App::get()->opt;
    auto changed = [this] { if (!busy_) { App::get()->notifyOptions(); } };

    addWidget(new QLabel(" Tool: ", this));
    toolButton_ = new QToolButton(this);
    toolButton_->setPopupMode(QToolButton::InstantPopup);
    toolButton_->setIconSize({20, 20});
    toolButton_->setToolTip("Choose tool");
    auto *tm = new QMenu(toolButton_);
    for (const ToolInfo &t : toolInfos())
        tm->addAction(icon(t.icon), QString("%1: %2").arg(QChar(t.key)).arg(t.name), this, [this, t] { emit toolChosen(t.id); emit done(); });
    toolButton_->setMenu(tm);
    addWidget(toolButton_);
    addSeparator();

    auto combo = [&, this](const QStringList &names, int *target, const QString &tip, std::function<QIcon(int)> ic = nullptr, QSize is = {16, 16}) {
        auto *c = new QComboBox(this);
        for (int i = 0; i < names.size(); ++i) { if (ic) c->addItem(ic(i), names[i]); else c->addItem(names[i]); }
        c->setIconSize(is);
        c->setToolTip(tip);
        c->setMaxVisibleItems(20);
        c->setFocusPolicy(Qt::ClickFocus);
        connect(c, &QComboBox::currentIndexChanged, this, [=, this](int i) {
            if (busy_) return;
            *target = i;
            updateVisible();
            changed();
        });
        connect(c, &QComboBox::activated, this, &OptionsBar::done);
        syncers_ << [c, target] { c->setCurrentIndex(*target); };
        return c;
    };
    auto toggle = [&, this](const QString &on, const QString &off, bool *target, const QString &tip) {
        auto *b = new QToolButton(this);
        b->setCheckable(true);
        b->setFocusPolicy(Qt::NoFocus);
        b->setToolTip(tip);
        connect(b, &QToolButton::toggled, this, [=, this](bool v) {
            b->setIcon(icon(v ? on : off));
            if (busy_) return;
            *target = v;
            changed();
        });
        syncers_ << [=] { b->setChecked(*target); b->setIcon(icon(*target ? on : off)); };
        return b;
    };
    auto exclusive = [&, this](const QStringList &icons, const QStringList &tips, std::function<int()> get, std::function<void(int)> set) {
        auto *w = new QWidget(this);
        auto *h = new QHBoxLayout(w);
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(0);
        auto *g = new QButtonGroup(w);
        for (int i = 0; i < icons.size(); ++i) {
            auto *b = new QToolButton(w);
            b->setIcon(icon(icons[i]));
            b->setCheckable(true);
            b->setToolTip(tips[i]);
            b->setFocusPolicy(Qt::NoFocus);
            g->addButton(b, i);
            h->addWidget(b);
        }
        connect(g, &QButtonGroup::idClicked, this, [=](int i) { set(i); changed(); });
        syncers_ << [=] { g->button(get())->setChecked(true); };
        return w;
    };
    auto slider = [&, this](int *target, const QString &tip, int mn = 0) {
        auto *w = new QWidget(this);
        auto *h = new QHBoxLayout(w);
        h->setContentsMargins(0, 0, 0, 0);
        auto *s = new QSlider(Qt::Horizontal, w);
        s->setRange(mn, 100);
        s->setFixedWidth(90);
        s->setFocusPolicy(Qt::NoFocus);
        auto *l = new QLabel(w);
        l->setFixedWidth(36);
        h->addWidget(s);
        h->addWidget(l);
        w->setToolTip(tip);
        connect(s, &QSlider::valueChanged, this, [=, this](int v) {
            l->setText(QString::number(v) + "%");
            if (busy_) return;
            *target = v;
            changed();
        });
        syncers_ << [=] { s->setValue(*target); l->setText(QString::number(*target) + "%"); };
        return w;
    };
    auto label = [this](const QString &t) { return new QLabel(t, this); };

    group(OptSelMode, {exclusive({"sel-replace", "sel-add", "sel-subtract", "sel-intersect", "sel-invert"},
                                 {"Replace", "Add (union) — hold Ctrl", "Subtract — hold Alt", "Intersect — hold Alt and use the right button", "Invert (\"xor\") — hold Ctrl and use the right button"},
                                 [&o] { return int(o.selMode); }, [&o](int i) { o.selMode = SelMode(i); })});
    group(OptRect, {combo({"Normal", "Fixed Ratio", "Fixed Size"}, &o.rectMode, "Selection draw mode")});
    {
        auto mk = [&, this](double *t) {
            auto *s = new QDoubleSpinBox(this);
            s->setRange(0.01, 65535);
            s->setDecimals(2);
            s->setKeyboardTracking(false);
            s->setFixedWidth(80);
            connect(s, &QDoubleSpinBox::valueChanged, this, [=, this](double v) { if (!busy_) { *t = v; changed(); } });
            connect(s, &QDoubleSpinBox::editingFinished, this, &OptionsBar::done);
            syncers_ << [=] { s->setValue(*t); };
            return s;
        };
        group(OptRect, {label("Width:"), mk(&o.rectW), label("Height:"), mk(&o.rectH)});
        rectSizeAct_ = items_.last().second;
    }
    group(OptFlood, {label("Flood Mode:"), combo({"Contiguous", "Global"}, &o.flood, "Hold Shift to use the other mode")});
    group(OptShape, {label("Shape:"), combo(shapeNames(), &o.shape, "Shape", [](int i) { return QIcon(shapeIcon(i)); }, {20, 20}),
                     exclusive({"draw-outline", "draw-fill", "draw-both"}, {"Draw Shape Outline", "Draw Filled Shape", "Draw Filled Shape With Outline"},
                               [&o] { return o.drawType; }, [&o](int i) { o.drawType = i; })});
    {
        auto *s = new QSpinBox(this);
        s->setRange(0, 2000);
        s->setKeyboardTracking(false);
        connect(s, &QSpinBox::valueChanged, this, [=, this, &o](int v) { if (!busy_) { o.corner = v; changed(); } });
        connect(s, &QSpinBox::editingFinished, this, &OptionsBar::done);
        syncers_ << [s, &o] { s->setValue(o.corner); };
        group(OptShape, {label("Corner size:"), s});
        cornerAct_ = items_.last().second;
    }
    group(OptGradient, {combo({"Linear", "Linear (Reflected)", "Diamond", "Radial", "Conical", "Spiral (Clockwise)", "Spiral (Counter-clockwise)"}, &o.gradType, "Gradient type", [](int) { return icon("tool-gradient"); }),
                        combo({"No Repeat", "Repeat Wrapped", "Repeat Reflected"}, &o.gradRepeat, "Repeat mode")});
    {
        auto *c = new QComboBox(this);
        c->addItems({"Color Mode", "Transparency Mode"});
        c->setFocusPolicy(Qt::ClickFocus);
        connect(c, &QComboBox::currentIndexChanged, this, [=, this, &o](int i) { if (!busy_) { o.gradAlpha = i == 1; changed(); } });
        connect(c, &QComboBox::activated, this, &OptionsBar::done);
        syncers_ << [c, &o] { c->setCurrentIndex(o.gradAlpha ? 1 : 0); };
        group(OptGradient, {c});
    }
    group(OptLine, {combo({"Spline", "Bézier"}, &o.curve, "Curve type")});
    { // espessura
        auto *minus = new QToolButton(this), *plus = new QToolButton(this);
        minus->setIcon(icon("minus"));
        plus->setIcon(icon("plus"));
        auto *c = new QComboBox(this);
        c->setEditable(true);
        c->setInsertPolicy(QComboBox::NoInsert);
        c->setValidator(new QIntValidator(1, 2000, c));
        c->setFixedWidth(66);
        for (int v : {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 20, 25, 30, 35, 40, 45, 50, 60, 70, 80, 90, 100, 125, 150, 175, 200, 250, 300, 400, 500, 750, 1000, 1500, 2000})
            c->addItem(QString::number(v));
        c->setMaxVisibleItems(20);
        auto set = [=, this, &o](int v) {
            o.brushSize = qBound(1, v, 2000);
            changed();
        };
        connect(c, &QComboBox::activated, this, [=, this] { set(c->currentText().toInt()); emit done(); });
        connect(c->lineEdit(), &QLineEdit::editingFinished, this, [=, this] { if (!busy_ && !c->currentText().isEmpty()) set(c->currentText().toInt()); });
        connect(c->lineEdit(), &QLineEdit::returnPressed, this, &OptionsBar::done);
        for (auto [b, dir, tip] : {std::tuple{minus, -1, "Decrease brush width ([)"}, std::tuple{plus, 1, "Increase brush width (])"}}) {
            b->setFocusPolicy(Qt::NoFocus);
            b->setAutoRepeat(true);
            b->setToolTip(tip);
            connect(b, &QToolButton::clicked, this, [=, &o] { set(o.brushSize + dir); });
        }
        syncers_ << [c, &o] { c->setCurrentText(QString::number(o.brushSize)); };
        group(OptBrush, {label("Brush width:"), minus, c, plus});
    }
    group(OptHardness, {label("Hardness:"), slider(&o.hardness, "Brush hardness")});
    {
        auto *s = new QSpinBox(this);
        s->setRange(1, 1000);
        s->setSuffix("%");
        s->setKeyboardTracking(false);
        s->setToolTip("Distance between brush stamps (soft brushes)");
        connect(s, &QSpinBox::valueChanged, this, [=, this, &o](int v) { if (!busy_) { o.spacing = v; changed(); } });
        connect(s, &QSpinBox::editingFinished, this, &OptionsBar::done);
        syncers_ << [s, &o] { s->setValue(o.spacing); };
        group(OptHardness, {label("Spacing:"), s});
    }
    group(OptDash, {label("Style:")});
    auto capIc = [](int) { return QIcon(); };
    group(OptLine, {combo(capNames(), &o.startCap, "Start cap", capIc)});
    group(OptDash, {combo(dashNames(), &o.dash, "Dash style", [](int i) { return QIcon(dashIcon(i)); }, {48, 16})});
    group(OptLine, {combo(capNames(), &o.endCap, "End cap", capIc)});
    { // texto
        auto *f = new QFontComboBox(this);
        f->setFixedWidth(180);
        connect(f, &QFontComboBox::currentFontChanged, this, [=, this, &o](const QFont &q) { if (!busy_) { o.font = q.family(); changed(); } });
        connect(f, &QComboBox::activated, this, &OptionsBar::done);
        syncers_ << [f, &o] { f->setCurrentFont(QFont(o.font)); };
        auto *s = new QComboBox(this);
        s->setEditable(true);
        s->setInsertPolicy(QComboBox::NoInsert);
        s->setFixedWidth(64);
        for (int v : {8, 9, 10, 11, 12, 14, 16, 18, 20, 22, 24, 26, 28, 36, 48, 72, 84, 96, 108, 144, 192, 216, 288}) s->addItem(QString::number(v));
        auto setS = [=, this, &o] {
            const double v = s->currentText().replace(',', '.').toDouble();
            if (!busy_ && v >= 1) { o.fontSize = qMin(v, 2000.0); changed(); }
        };
        connect(s, &QComboBox::activated, this, [=, this] { setS(); emit done(); });
        connect(s->lineEdit(), &QLineEdit::editingFinished, this, setS);
        connect(s->lineEdit(), &QLineEdit::returnPressed, this, &OptionsBar::done);
        syncers_ << [s, &o] { s->setCurrentText(QString::number(o.fontSize)); };
        group(OptFont, {label("Font:"), f, s});
        group(OptFont, {toggle("bold", "bold", &o.bold, "Bold (Ctrl+B)"), toggle("italic", "italic", &o.italic, "Italic (Ctrl+I)"),
                        toggle("underline", "underline", &o.underline, "Underline (Ctrl+U)"), toggle("strike", "strike", &o.strike, "Strikethrough"),
                        exclusive({"align-left", "align-center", "align-right"}, {"Align left", "Align center", "Align right"},
                                  [&o] { return o.align; }, [&o](int i) { o.align = i; }),
                        combo({"Smooth", "Sharp", "Aliased"}, &o.textAA, "Text rendering mode")});
    }
    group(OptFill, {label("Fill:"), combo(hatchNames(), &o.fill, "Fill style", [](int i) { return QIcon(hatchPixmap(i, QColor(40, 40, 40), Qt::white)); }, {32, 16})});
    group(OptTolerance, {label("Tolerance:"), slider(&o.tolerance, "How similar the colors must be")});
    group(OptSampling, {label("Sampling:"), combo({"Image", "Layer"}, &o.sampling, "Where the colors are read from")});
    group(OptRecolor, {combo({"Sample Secondary Color", "Sample Once"}, &o.recolor, "Color that will be replaced")});
    group(OptPicker, {label("Sample size:"), combo({"1 x 1", "3 x 3", "5 x 5", "11 x 11", "31 x 31", "51 x 51"}, &o.pickSize, "Sample size"),
                      label("After click:"), combo({"Do not switch tool", "Switch to previous tool", "Switch to Pencil tool"}, &o.pickAfter, "After click")});
    group(OptResample, {label("Sampling:"), combo({"Nearest Neighbor", "Bilinear"}, &o.resample, "Quality used when scaling and rotating")});
    group(OptAA, {toggle("aa-on", "aa-off", &o.aa, "Antialiasing")});
    group(OptSelAA, {toggle("aa-on", "aa-off", &o.selAA, "Antialiased selection edges")});
    {
        QStringList n;
        for (int i = 0; i < int(BlendMode::Count); ++i) n << blendModeName(BlendMode(i));
        n << "Overwrite";
        group(OptBlend, {combo(n, &o.blend, "Blending mode used by the tool")});
    }
    finish_ = new QToolButton(this);
    finish_->setIcon(icon("check"));
    finish_->setText("Finish");
    finish_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    finish_->setFocusPolicy(Qt::NoFocus);
    finish_->setToolTip("Finish the current edit (Enter; Esc in the Text tool)");
    connect(finish_, &QToolButton::clicked, this, &OptionsBar::finishRequested);
    items_.append({OptFinish, addWidget(finish_)});
    connect(App::get(), &App::optionsChanged, this, &OptionsBar::sync);
    sync();
}

void OptionsBar::setTool(Tool *t) {
    if (tool_) tool_->disconnect(this);
    tool_ = t;
    toolButton_->setIcon(icon(t->info().icon));
    connect(t, &Tool::pendingChanged, this, &OptionsBar::updateVisible);
    updateVisible();
}
void OptionsBar::updateVisible() {
    if (!tool_) return;
    const uint f = tool_->info().opts;
    for (auto &[flag, act] : items_) {
        bool v = f & flag;
        if (act == cornerAct_) v = v && App::get()->opt.shape == 1;
        if (act == rectSizeAct_) v = v && App::get()->opt.rectMode != 0;
        if (act->isVisible() != v) act->setVisible(v);
    }
    finish_->setEnabled(tool_->pending());
}
void OptionsBar::sync() {
    busy_ = true;
    for (auto &f : syncers_) f();
    busy_ = false;
    updateVisible();
}
