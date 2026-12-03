#include "MainWindow.h"
#include "SeriesBrowser.h"
#include "TagDialog.h"
#include "Viewport.h"
#include "core/DicomIndexer.h"
#include "core/WindowPresets.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDockWidget>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QProgressDialog>
#include <QSettings>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QtConcurrent/QtConcurrentRun>

static const int kMaxViewports = 9;

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("LaudoViewer"));
    setAcceptDrops(true);
    buildUi();
    buildActions();
    setLayoutGrid(1, 1);
    QSettings s;
    if (!restoreGeometry(s.value(QStringLiteral("geometry")).toByteArray()))
        resize(1400, 900);
    restoreState(s.value(QStringLiteral("windowState")).toByteArray());
}

MainWindow::~MainWindow() = default;

void MainWindow::buildUi()
{
    m_gridHost = new QWidget;
    m_gridHost->setStyleSheet(QStringLiteral("background:#000;"));
    m_grid = new QGridLayout(m_gridHost);
    m_grid->setContentsMargins(0, 0, 0, 0);
    m_grid->setSpacing(2);
    setCentralWidget(m_gridHost);

    for (int i = 0; i < kMaxViewports; ++i) {
        auto* v = new Viewport(m_gridHost);
        v->hide();
        connect(v, &Viewport::activated, this, &MainWindow::setActive);
        connect(v, &Viewport::imageChanged, this, &MainWindow::onImageChanged);
        connect(v, &Viewport::maximizeRequested, this, &MainWindow::toggleMaximize);
        connect(v, &Viewport::cursorInfo, this, [this](const QString& t) { m_cursorLabel->setText(t); });
        connect(v, &Viewport::seriesDropped, this, [this](Viewport* vp, const QString& uid) {
            StudyPtr st;
            SeriesPtr se;
            if (findSeries(uid, st, se))
                vp->setSeries(st, se);
        });
        m_viewports << v;
    }
    for (Viewport* v : m_viewports)
        v->setPeers(QList<Viewport*>(m_viewports.begin(), m_viewports.end()));

    m_browser = new SeriesBrowser;
    connect(m_browser, &SeriesBrowser::seriesActivated, this, [this](const QString& uid) {
        StudyPtr st;
        SeriesPtr se;
        if (findSeries(uid, st, se) && m_active)
            m_active->setSeries(st, se);
    });
    auto* dock = new QDockWidget(QStringLiteral("Estudos e séries"), this);
    dock->setObjectName(QStringLiteral("seriesDock"));
    dock->setWidget(m_browser);
    dock->setMinimumWidth(240);
    addDockWidget(Qt::LeftDockWidgetArea, dock);

    m_cursorLabel = new QLabel;
    statusBar()->addPermanentWidget(m_cursorLabel);
}

void MainWindow::buildActions()
{
    auto* tb = addToolBar(QStringLiteral("Ferramentas"));
    tb->setObjectName(QStringLiteral("mainToolbar"));
    tb->setToolButtonStyle(Qt::ToolButtonTextOnly);
    tb->setMovable(false);

    // Arquivo
    QMenu* file = menuBar()->addMenu(QStringLiteral("&Arquivo"));
    QAction* aOpen = file->addAction(QStringLiteral("Abrir pasta / CD..."), this, &MainWindow::openFolder);
    aOpen->setShortcut(QKeySequence(QStringLiteral("Ctrl+O")));
    file->addAction(QStringLiteral("Abrir arquivos..."), QKeySequence(QStringLiteral("Ctrl+Shift+O")), this, &MainWindow::openFiles);
    file->addSeparator();
    file->addAction(QStringLiteral("Exportar imagem..."), QKeySequence(QStringLiteral("Ctrl+E")), this, &MainWindow::exportImage);
    file->addAction(QStringLiteral("Copiar imagem"), QKeySequence(QStringLiteral("Ctrl+C")), this, &MainWindow::copyImage);
    file->addSeparator();
    file->addAction(QStringLiteral("Sair"), QKeySequence(QStringLiteral("Ctrl+Q")), this, &QWidget::close);
    tb->addAction(aOpen);
    aOpen->setText(QStringLiteral("Abrir"));
    tb->addSeparator();

    // Ferramentas (exclusivas)
    QMenu* tools = menuBar()->addMenu(QStringLiteral("&Ferramentas"));
    m_toolGroup = new QActionGroup(this);
    struct ToolDef { Tool t; const char* label; const char* key; };
    const ToolDef defs[] = {
        {Tool::WindowLevel, "W/L", "W"}, {Tool::Pan, "Mover", "P"}, {Tool::Zoom, "Zoom", "Z"},
        {Tool::Length, "Distância", "D"}, {Tool::Angle, "Ângulo", "A"}, {Tool::Cobb, "Cobb", "C"},
        {Tool::Ellipse, "Elipse", "E"}, {Tool::Rectangle, "Retângulo", "B"}, {Tool::Probe, "Sonda", "X"},
        {Tool::Arrow, "Seta", "S"},
    };
    for (const ToolDef& d : defs) {
        QAction* a = tools->addAction(QString::fromUtf8(d.label));
        a->setCheckable(true);
        a->setShortcut(QKeySequence(QString::fromLatin1(d.key)));
        a->setToolTip(toolName(d.t) + QStringLiteral(" (") + QString::fromLatin1(d.key) + QLatin1Char(')'));
        a->setChecked(d.t == m_tool);
        m_toolGroup->addAction(a);
        const Tool t = d.t;
        connect(a, &QAction::triggered, this, [this, t]() { setTool(t); });
        tb->addAction(a);
    }
    tb->addSeparator();

    // Visualizar
    QMenu* view = menuBar()->addMenu(QStringLiteral("&Visualizar"));
    QMenu* layouts = view->addMenu(QStringLiteral("Layout"));
    auto* layoutBtn = new QToolButton;
    layoutBtn->setText(QStringLiteral("Layout"));
    layoutBtn->setPopupMode(QToolButton::InstantPopup);
    layoutBtn->setMenu(layouts);
    const QPair<int, int> grids[] = {{1, 1}, {1, 2}, {2, 1}, {2, 2}, {1, 3}, {2, 3}, {3, 3}};
    for (const auto& g : grids) {
        const int r = g.first, c = g.second;
        layouts->addAction(QStringLiteral("%1 × %2").arg(r).arg(c), this, [this, r, c]() {
            m_maximized = false;
            setLayoutGrid(r, c);
        });
    }
    tb->addWidget(layoutBtn);

    auto onActive = [this](auto fn) { return [this, fn]() { if (m_active) fn(m_active); }; };
    view->addAction(QStringLiteral("Inverter (I)"), this, onActive([](Viewport* v) { v->toggleInvert(); }));
    view->addAction(QStringLiteral("Restaurar visualização (R)"), this, onActive([](Viewport* v) { v->resetView(); v->resetWindow(); }));
    view->addAction(QStringLiteral("Girar 90° horário (.)"), this, onActive([](Viewport* v) { v->rotate(90); }));
    view->addAction(QStringLiteral("Girar 90° anti-horário (,)"), this, onActive([](Viewport* v) { v->rotate(-90); }));
    view->addAction(QStringLiteral("Espelhar horizontal (H)"), this, onActive([](Viewport* v) { v->flipHorizontal(); }));
    view->addAction(QStringLiteral("Espelhar vertical (V)"), this, onActive([](Viewport* v) { v->flipVertical(); }));
    view->addAction(QStringLiteral("Cine play/pausa (Espaço)"), this, onActive([](Viewport* v) { v->toggleCine(); }));
    view->addSeparator();
    QAction* aSync = view->addAction(QStringLiteral("Sincronizar rolagem"));
    aSync->setCheckable(true);
    aSync->setChecked(m_sync);
    aSync->setShortcut(QKeySequence(QStringLiteral("Ctrl+L")));
    connect(aSync, &QAction::toggled, this, [this](bool on) { m_sync = on; });
    QAction* aRef = view->addAction(QStringLiteral("Linhas de referência"));
    aRef->setCheckable(true);
    aRef->setChecked(true);
    connect(aRef, &QAction::toggled, this, [this](bool on) {
        for (Viewport* v : m_viewports)
            v->setShowReferenceLines(on);
    });
    view->addSeparator();
    QAction* aTags = view->addAction(QStringLiteral("Tags DICOM..."), this, &MainWindow::showTags);
    aTags->setShortcut(QKeySequence(QStringLiteral("T")));
    QAction* aFull = view->addAction(QStringLiteral("Tela cheia"));
    aFull->setShortcut(QKeySequence(Qt::Key_F11));
    connect(aFull, &QAction::triggered, this, [this]() { isFullScreen() ? showNormal() : showFullScreen(); });
    QAction* aMax = view->addAction(QStringLiteral("Maximizar viewport"));
    aMax->setShortcut(QKeySequence(QStringLiteral("F")));
    connect(aMax, &QAction::triggered, this, [this]() { toggleMaximize(m_active); });
    tb->addAction(aSync);
    aSync->setText(QStringLiteral("Sinc."));
    tb->addAction(aTags);
    aTags->setText(QStringLiteral("Tags"));

    // Janela (presets de TC)
    QMenu* win = menuBar()->addMenu(QStringLiteral("&Janela"));
    win->addAction(QStringLiteral("Original do DICOM (0)"), this, [this]() { applyPreset(-1); });
    const auto& presets = ctPresets();
    for (int i = 0; i < int(presets.size()); ++i) {
        const auto& p = presets[i];
        win->addAction(QStringLiteral("%1  (W %2 / L %3)  [%4]").arg(p.name).arg(p.width).arg(p.center).arg(p.shortcut),
                       this, [this, i]() { applyPreset(i); });
    }
    auto* presetBtn = new QToolButton;
    presetBtn->setText(QStringLiteral("Janelas TC"));
    presetBtn->setPopupMode(QToolButton::InstantPopup);
    presetBtn->setMenu(win);
    tb->addWidget(presetBtn);

    QMenu* help = menuBar()->addMenu(QStringLiteral("Aj&uda"));
    help->addAction(QStringLiteral("Atalhos e mouse"), QKeySequence(Qt::Key_F1), this, &MainWindow::showShortcuts);
}

// ---------------------------------------------------------------- layout e viewports

void MainWindow::setLayoutGrid(int rows, int cols)
{
    rows = std::clamp(rows, 1, 3);
    cols = std::clamp(cols, 1, 3);
    m_rows = rows;
    m_cols = cols;
    for (Viewport* v : m_viewports) {
        m_grid->removeWidget(v);
        v->hide();
    }
    for (int i = 0; i < rows * cols; ++i) {
        m_grid->addWidget(m_viewports[i], i / cols, i % cols);
        m_viewports[i]->show();
    }
    for (int r = 0; r < 3; ++r)
        m_grid->setRowStretch(r, r < rows ? 1 : 0);
    for (int c = 0; c < 3; ++c)
        m_grid->setColumnStretch(c, c < cols ? 1 : 0);
    if (!m_active || !m_active->isVisible())
        setActive(m_viewports[0]);
}

QVector<Viewport*> MainWindow::visibleViewports() const
{
    QVector<Viewport*> out;
    for (Viewport* v : m_viewports)
        if (!v->isHidden())
            out << v;
    return out;
}

void MainWindow::setActive(Viewport* v)
{
    if (m_active == v)
        return;
    m_active = v;
    for (Viewport* x : m_viewports)
        x->setActive(x == v);
    for (Viewport* x : m_viewports)
        x->update(); // cor da linha de referência muda
}

void MainWindow::toggleMaximize(Viewport* v)
{
    if (!v)
        return;
    if (m_maximized) {
        m_maximized = false;
        setLayoutGrid(m_savedRows, m_savedCols);
        return;
    }
    if (m_rows * m_cols == 1)
        return;
    m_savedRows = m_rows;
    m_savedCols = m_cols;
    m_maximized = true;
    for (Viewport* x : m_viewports) {
        m_grid->removeWidget(x);
        x->hide();
    }
    m_grid->addWidget(v, 0, 0);
    v->show();
    setActive(v);
}

void MainWindow::setTool(Tool t)
{
    m_tool = t;
    for (Viewport* v : m_viewports)
        v->setTool(t);
    const auto acts = m_toolGroup->actions();
    const int idx = static_cast<int>(t);
    if (idx < acts.size())
        acts[idx]->setChecked(true);
    statusBar()->showMessage(QStringLiteral("Ferramenta: ") + toolName(t), 2000);
}

void MainWindow::onImageChanged(Viewport* v)
{
    if (m_syncing)
        return;
    m_syncing = true;
    Vec3 origin, normal;
    if (m_sync && v->planeInfo(origin, normal) && v->series()) {
        for (Viewport* o : visibleViewports()) {
            if (o == v || !o->series() || !o->series()->hasOrientation)
                continue;
            if (o->series()->frameOfReferenceUid.isEmpty()
                || o->series()->frameOfReferenceUid != v->series()->frameOfReferenceUid)
                continue;
            if (std::abs(o->series()->normal.dot(normal)) < 0.99)
                continue; // planos diferentes: só linhas de referência
            o->scrollToPosition(origin);
        }
    }
    m_syncing = false;
    for (Viewport* o : m_viewports)
        if (o != v)
            o->update();
}

void MainWindow::applyPreset(int i)
{
    if (!m_active)
        return;
    if (i < 0)
        m_active->resetWindow();
    else
        m_active->setWindow(ctPresets()[i].center, ctPresets()[i].width);
}

bool MainWindow::findSeries(const QString& uid, StudyPtr& study, SeriesPtr& series) const
{
    for (const StudyPtr& st : m_studies)
        for (const SeriesPtr& s : st->series)
            if (s->seriesUid == uid) {
                study = st;
                series = s;
                return true;
            }
    return false;
}

// ---------------------------------------------------------------- abertura de arquivos

void MainWindow::openFolder()
{
    QSettings s;
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("Abrir pasta ou CD/DVD"),
                                                          s.value(QStringLiteral("lastDir")).toString());
    if (dir.isEmpty())
        return;
    s.setValue(QStringLiteral("lastDir"), dir);
    loadPaths({dir});
}

void MainWindow::openFiles()
{
    QSettings s;
    const QStringList files = QFileDialog::getOpenFileNames(this, QStringLiteral("Abrir arquivos DICOM"),
                                                            s.value(QStringLiteral("lastDir")).toString());
    if (files.isEmpty())
        return;
    loadPaths(files);
}

void MainWindow::loadPaths(const QStringList& paths)
{
    if (m_loading || paths.isEmpty())
        return;
    m_loading = true;
    statusBar()->showMessage(QStringLiteral("Procurando arquivos..."));

    auto progress = std::make_shared<std::atomic<int>>(0);
    auto cancel = std::make_shared<std::atomic<bool>>(false);
    auto total = std::make_shared<std::atomic<int>>(0);

    auto* dlg = new QProgressDialog(QStringLiteral("Lendo arquivos DICOM..."), QStringLiteral("Cancelar"), 0, 0, this);
    dlg->setWindowModality(Qt::WindowModal);
    dlg->setMinimumDuration(500);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    connect(dlg, &QProgressDialog::canceled, this, [cancel]() { cancel->store(true); });

    auto* timer = new QTimer(dlg);
    connect(timer, &QTimer::timeout, dlg, [dlg, progress, total]() {
        if (total->load() > 0) {
            dlg->setMaximum(total->load());
            dlg->setValue(progress->load());
        }
    });
    timer->start(100);

    auto* watcher = new QFutureWatcher<IndexResult>(this);
    connect(watcher, &QFutureWatcher<IndexResult>::finished, this, [this, watcher, dlg]() {
        const IndexResult r = watcher->result();
        watcher->deleteLater();
        dlg->close();
        m_loading = false;
        statusBar()->showMessage(QStringLiteral("%1 arquivos lidos, %2 imagens em %3 estudo(s)")
                                     .arg(r.filesScanned).arg(r.dicomImages).arg(r.studies.size()), 8000);
        if (r.studies.empty())
            QMessageBox::information(this, QStringLiteral("LaudoViewer"), QStringLiteral("Nenhuma imagem DICOM encontrada."));
        else
            onIndexed(r.studies);
        emit loadFinished();
    });
    watcher->setFuture(QtConcurrent::run([paths, progress, cancel, total]() {
        const QStringList files = DicomIndexer::collectFiles(paths);
        total->store(int(files.size()));
        return DicomIndexer::index(files, progress.get(), cancel.get());
    }));
}

void MainWindow::onIndexed(const std::vector<StudyPtr>& studies)
{
    for (const StudyPtr& st : studies) {
        StudyPtr existing;
        for (const StudyPtr& e : m_studies)
            if (e->studyUid == st->studyUid)
                existing = e;
        if (!existing) {
            m_studies.push_back(st);
            continue;
        }
        for (const SeriesPtr& s : st->series) {
            bool found = false;
            for (const SeriesPtr& es : existing->series)
                found |= es->seriesUid == s->seriesUid;
            if (!found)
                existing->series.push_back(s);
        }
    }
    m_browser->setStudies(m_studies);

    // Distribui as séries do primeiro estudo aberto pelos viewports visíveis
    const StudyPtr& first = studies.front();
    const auto vps = visibleViewports();
    for (int i = 0; i < vps.size() && i < int(first->series.size()); ++i)
        vps[i]->setSeries(first, first->series[i]);
    if (!vps.isEmpty())
        setActive(vps[0]);
    setWindowTitle(QStringLiteral("LaudoViewer — ") + first->patientName);
}

void MainWindow::dragEnterEvent(QDragEnterEvent* e)
{
    if (e->mimeData()->hasUrls())
        e->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent* e)
{
    QStringList paths;
    for (const QUrl& u : e->mimeData()->urls())
        if (u.isLocalFile())
            paths << u.toLocalFile();
    loadPaths(paths);
}

void MainWindow::closeEvent(QCloseEvent* e)
{
    QSettings s;
    s.setValue(QStringLiteral("geometry"), saveGeometry());
    s.setValue(QStringLiteral("windowState"), saveState());
    QMainWindow::closeEvent(e);
}

// ---------------------------------------------------------------- exportação e diálogos

void MainWindow::exportImage()
{
    if (!m_active || !m_active->currentImage())
        return;
    QSettings s;
    const QString file = QFileDialog::getSaveFileName(this, QStringLiteral("Exportar imagem"),
                                                      s.value(QStringLiteral("lastExport")).toString(),
                                                      QStringLiteral("PNG (*.png);;JPEG (*.jpg)"));
    if (file.isEmpty())
        return;
    s.setValue(QStringLiteral("lastExport"), file);
    if (!m_active->grab().save(file))
        QMessageBox::warning(this, QStringLiteral("Exportar"), QStringLiteral("Falha ao salvar %1").arg(file));
}

void MainWindow::copyImage()
{
    if (m_active && m_active->currentImage()) {
        QApplication::clipboard()->setPixmap(m_active->grab());
        statusBar()->showMessage(QStringLiteral("Imagem copiada para a área de transferência"), 3000);
    }
}

void MainWindow::showTags()
{
    if (!m_active || !m_active->currentRef())
        return;
    auto* dlg = new TagDialog(m_active->currentRef()->filePath, this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->show();
}

void MainWindow::showShortcuts()
{
    QMessageBox::information(this, QStringLiteral("Atalhos"), QStringLiteral(
        "<b>Mouse</b><br>"
        "Esquerdo: ferramenta ativa (padrão: janela/nível)<br>"
        "Shift + esquerdo: janela/nível<br>"
        "Meio: mover &nbsp;|&nbsp; Direito: zoom<br>"
        "Roda: rolar cortes &nbsp;|&nbsp; Ctrl + roda: zoom<br>"
        "Duplo clique: maximizar viewport<br><br>"
        "<b>Ferramentas</b><br>"
        "W janela/nível · P mover · Z zoom · D distância · A ângulo · C Cobb<br>"
        "E elipse · B retângulo · X sonda · S seta<br>"
        "Del apaga medida sob o cursor · Ctrl+Del apaga todas · Esc cancela<br><br>"
        "<b>Imagem</b><br>"
        "0 janela original · 1–9 presets de TC<br>"
        "I inverter · R restaurar · H/V espelhar · . , girar<br>"
        "↑↓ PgUp PgDn Home End navegar · Espaço cine · + − velocidade<br>"
        "F maximizar · F11 tela cheia · T tags DICOM · Ctrl+L sincronizar<br>"
        "Ctrl+C copiar imagem · Ctrl+E exportar"));
}
