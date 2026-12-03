#pragma once
#include "canvas.h"
#include "commands.h"
#include "dialogs.h"
#include "optionsbar.h"
#include "panels.h"

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();
    void openFiles(const QStringList &paths);
    void newDocument(QSize size, double dpi = 96);
    const QVector<Document *> &documents() const { return docs_; }
    Document *doc() const { return cur_ >= 0 && cur_ < docs_.size() ? docs_[cur_] : nullptr; }
    Canvas *canvas() const { return view_->canvas; }
    Tool *tool(ToolId id) const { return tools_[int(id)]; }
    void selectTool(ToolId id);
    bool triggerAction(const QString &name);   // usado pelos testes
    QStringList actionNames() const { return acts_.keys(); }
    void applyEffect(const Effect &fx, const QVariantMap &params);
    void saveWindowState();
    // Macros
    bool isRecording() const { return recording_; }
    void startRecording();
    bool stopRecording(const QString &name = QString());   // nome vazio = pergunta
    QStringList recordedLines() const;
    bool runMacro(const QString &name, Document *d = nullptr, bool quiet = false);
    void refreshMacros();

protected:
    void closeEvent(QCloseEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void dragEnterEvent(QDragEnterEvent *) override;
    void dropEvent(QDropEvent *) override;
    void showEvent(QShowEvent *) override;

private:
    void buildUi();
    void buildMenus();
    QAction *act(QMenu *m, const QString &text, const QString &ic, const QString &key, std::function<void()> fn, bool needsDoc = true);
    void updateUi();
    void updateStatus();
    void addDocument(Document *d);
    void setCurrent(int i);
    void moveDocument(int from, int to);
    void sortDocuments();          // aplica App::stripSort (0 = manual, não mexe)
    bool closeDocument(int i);
    bool confirmClose(Document *d);
    bool save(Document *d);
    bool saveAs(Document *d);
    bool writeDocument(Document *d, QString path, const FileType &t, bool ask);
    void openDialog();
    void printDoc();
    void finish();
    void edit(const QString &name, const QString &ic, const std::function<void(Document *)> &fn);
    void mapLayers(const QString &name, const QString &ic, const std::function<QImage(const QImage &)> &fn, bool onlyActive = false);
    void undo();
    void redo();
    void jump(int pos);
    // Editar
    void copy(bool merged);
    void paste(int where); // 0 = camada atual, 1 = nova camada, 2 = nova imagem
    void eraseSelection(const QString &name, const QString &ic);
    void fillSelection();
    void copySelection();
    void pasteSelection(SelMode m);
    // Imagem e camadas
    void cropToSelection();
    void resizeImage();
    void canvasSize();
    void addLayer();
    void deleteLayer();
    void duplicateLayer();
    void mergeDown();
    void moveLayer(int from, int to);
    void importLayers(QStringList files);
    void layerProps(int index);
    void toggleLayer(int index);
    void effect(const Effect &fx);
    void record(const QString &line, bool usesColors = false);
    void recordSelection(Document *d);
    bool recordToolLine(Document *d);
    void dropUndoneSteps(Document *d);

    QVector<Document *> docs_;
    int cur_ = -1, untitled_ = 0;
    CanvasView *view_;
    QVector<Tool *> tools_;
    ToolId toolId_ = ToolId::Paintbrush, prevTool_ = ToolId::Paintbrush;
    OptionsBar *options_;
    ImageStrip *strip_;
    QMenuBar *menu_;
    QToolBar *bar_;
    ToolsPanel *toolsP_;
    HistoryPanel *historyP_;
    LayersPanel *layersP_;
    ColorsPanel *colorsP_;
    FloatWindow *win_[4];
    QToolButton *winBtn_[4];
    QMap<QString, QAction *> acts_;
    QVector<QAction *> needDoc_;
    QAction *repeat_ = nullptr;
    QString lastFx_;
    QVariantMap lastParams_;
    QLabel *stIcon_, *stHelp_, *stSel_, *stSize_, *stPos_;
    QComboBox *stUnits_, *stZoom_;
    QSlider *stSlider_;
    QTimer thumbTimer_;
    int anchor_ = 4;
    bool shownOnce_ = false;
    // Gravação de macro: cada passo guarda a posição do histórico depois dele,
    // para que desfazer durante a gravação também tire o passo da macro.
    struct RecStep { QString line; Document *doc; int pos; };
    QVector<RecStep> rec_;
    bool recording_ = false, inCommand_ = false;
    QRgb recPrimary_ = 0, recSecondary_ = 0;
    bool recColors_ = false;
    QLabel *stRec_;
    QMenu *macroMenu_ = nullptr;
    QVector<QAction *> macroActs_;
};
