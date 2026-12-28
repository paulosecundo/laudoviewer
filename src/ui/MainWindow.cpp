#include "MainWindow.h"
#include "core/DisplayOrientation.h"
#include "core/Anonymizer.h"
#include "core/Session.h"
#include "RoiDialog.h"
#include "RecistDialog.h"
#include "core/ProfileAlign.h"
#include "LicenseDialog.h"
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include "Volume3DWindow.h"
#include "core/VolumeRender.h"
#include "core/Diffusion.h"
#include "core/Perfusion.h"
#include "EnhancementCurveDialog.h"
#include "LiverVolumetryDialog.h"
#include "GuidedMeasureDialog.h"
#include "SubtractionDialog.h"
#include "core/HeadAlign.h"
#include "MeasurementPanel.h"
#include "VideoDialog.h"
#include <utility>
#include <QProgressDialog>
#include <QRegularExpression>
#include "KeyImages.h"
#include "WelcomePage.h"
#include "CalculatorDialog.h"
#include "ReportEditor.h"
#include "core/CurvedMpr.h"
#include "core/RecentStudies.h"
#include <QStackedWidget>
#include <QStorageInfo>
#include "core/Vertebrae.h"
#include "SeriesBrowser.h"
#include "SettingsDialog.h"
#include "StudyBrowser.h"
#include "core/DicomNetwork.h"
#include "core/StudyDatabase.h"
#include "TagDialog.h"
#include "Viewport.h"
#include "core/DicomIndexer.h"
#include "core/DicomUtils.h"
#include "core/ImageCache.h"
#include "core/LesionMeasure.h"
#include "core/Mpr.h"
#include "core/Settings.h"

#include <QAction>
#include <QDate>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDockWidget>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QLabel>
#include <QProgressBar>
#include <QSlider>
#include <QCheckBox>
#include <QComboBox>
#include <QSplitter>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QSpinBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QJsonObject>
#include <QJsonArray>
#include <QStandardPaths>
#include <QLineEdit>
#include <QPushButton>
#include <QPainter>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QProgressDialog>
#include <QSettings>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include "Icons.h"
#include "LayoutPicker.h"
#include <QWidgetAction>
#include <QDateTime>
#include <QProcess>
#include <QTabWidget>
#include <QTabBar>
#include <QGuiApplication>
#include <QScreen>
#include <QInputDialog>
#include "ShortcutDialog.h"
#include "core/SeriesSplit.h"
#include "ToolbarDialog.h"
#include "ProtocolDialog.h"
#include <QToolButton>
#include <QtConcurrent/QtConcurrentRun>

static const int kMaxRows = 6, kMaxCols = 8;   // seletor de layout
// Créditos exibidos em Ajuda › Sobre
static const char kDeveloperCredit[] = "Paulo Secundo";
static const int kMaxViewports = kMaxRows * kMaxCols;

static QList<MainWindow*> s_windows;

QList<MainWindow*> MainWindow::windows()
{
    return s_windows;
}

MainWindow::MainWindow(QWidget* parent, bool secondary) : QMainWindow(parent), m_secondary(secondary)
{
    s_windows << this;
    setWindowTitle(QStringLiteral("Natila Dicom Viewer"));
    setAcceptDrops(true);
    m_syncWindow = appSettings().syncWindowDefault;
    m_syncZoom = appSettings().syncZoomDefault;
    ImageCache::instance().setBudgetBytes(size_t(appSettings().cacheMb) * 1024 * 1024);
    buildUi();
    buildActions();
    setLayoutGrid(1, 1);
    if (!m_secondary) {   // abre na última grade usada
        int r = 1, c = 1;
        if (studylayout::lastGrid(&r, &c))
            setLayoutGrid(r, c);
        // sessão gravada de tempos em tempos e logo depois de medir (recuperação após travamento)
        m_sessionTimer = new QTimer(this);
        m_sessionTimer->setSingleShot(true);
        m_sessionTimer->setInterval(3000);
        connect(m_sessionTimer, &QTimer::timeout, this, &MainWindow::saveSession);
        connect(&MeasurementNotifier::instance(), &MeasurementNotifier::changed, m_sessionTimer, qOverload<>(&QTimer::start));
        m_measureTimer = new QTimer(this);
        m_measureTimer->setSingleShot(true);
        m_measureTimer->setInterval(1500);
        connect(m_measureTimer, &QTimer::timeout, this, &MainWindow::saveStudyMeasurements);
        connect(&MeasurementNotifier::instance(), &MeasurementNotifier::changed, this, [this]() {
            m_measureTimer->start();
            if (!m_matchQueued) {   // fora do sinal: a comparação também altera as medidas
                m_matchQueued = true;
                QTimer::singleShot(0, this, &MainWindow::matchNewMeasurements);
            }
        });
        auto* periodic = new QTimer(this);
        connect(periodic, &QTimer::timeout, this, [this]() {
            if (!m_studies.empty())
                saveSession();
        });
        periodic->start(60000);
    }
    if (!m_secondary) {
        // atualização automática: uma vez por dia, alguns segundos depois de abrir (não roda nos testes)
        QDir old(update::downloadDir());
        for (const QFileInfo& fi : old.entryInfoList({QStringLiteral("LaudoViewer-Instalador-*")}, QDir::Files)) {
            const QString v = fi.fileName().section(QLatin1Char('-'), 2).remove(QStringLiteral(".exe")).remove(QStringLiteral(".parcial"));
            if (update::compareVersions(v, QCoreApplication::applicationVersion()) <= 0 || fi.fileName().endsWith(QLatin1String(".parcial")))
                QFile::remove(fi.filePath());   // instaladores já usados ou incompletos
        }
        const QDateTime last = QSettings().value(QStringLiteral("atualizacao/ultimaVerificacao")).toDateTime();
        if (appSettings().autoUpdate && !qEnvironmentVariableIsSet("LAUDO_SEM_ATUALIZACAO")
            && QGuiApplication::platformName() != QLatin1String("offscreen")
            && (!last.isValid() || last.secsTo(QDateTime::currentDateTime()) > 20 * 3600))
            QTimer::singleShot(15000, this, [this]() { checkForUpdates(false); });
        connect(qApp, &QCoreApplication::aboutToQuit, this, [this]() { launchInstaller(); });
    }
    if (m_secondary) {
        setAttribute(Qt::WA_DeleteOnClose);
        resize(1400, 900);
        updateServerIndicator();
        return;
    }
    QSettings s;
    if (!restoreGeometry(s.value(QStringLiteral("geometry")).toByteArray()))
        resize(1400, 900);
    restoreState(s.value(QStringLiteral("windowState")).toByteArray());
    openDatabase();
}

void MainWindow::forgetWindowState()
{
    QSettings s;
    s.remove(QStringLiteral("geometry"));
    s.remove(QStringLiteral("windowState"));
}

MainWindow::~MainWindow()
{
    // os ganchos do mouse e do desenho são globais e apontam para esta janela
    if (m_obliqueArmed || m_lesionArmed) {
        Viewport::setMouseHook(nullptr);
        Viewport::setPaintHook(nullptr);
    }
    s_windows.removeAll(this);
    for (MainWindow* w : s_windows)   // os vínculos de rolagem podem apontar para quadros desta janela
        w->rebuildLinksLocal();
    waitLibraryCleanup();
    delete m_studyBrowser;
    if (m_server) {
        m_server->stopServer();
        delete m_server;
    }
    m_db.reset();
}

void MainWindow::openDatabase()
{
    // (Re)abre o banco na pasta configurada; o servidor depende dele
    waitLibraryCleanup();
    delete m_studyBrowser;
    m_studyBrowser = nullptr;
    const bool wasListening = m_server && m_server->isListening();
    if (m_server) {
        m_server->stopServer();
        delete m_server;
        m_server = nullptr;
    }
    m_db.reset();
    if (!appSettings().databaseEnabled) {
        updateServerIndicator();
        return;
    }
    m_db = std::make_unique<StudyDatabase>(appSettings().effectiveLibraryDir());
    QString err;
    if (!m_db->open(&err)) {
        statusBar()->showMessage(QStringLiteral("Banco de exames indisponível: %1").arg(err), 10000);
        m_db.reset();
        updateServerIndicator();
        return;
    }
    m_server = new StoreServer(m_db.get(), this);
    connect(m_server, &StoreServer::associationFinished, this, &MainWindow::onStudiesReceived);
    connect(m_server, &QThread::finished, this, &MainWindow::updateServerIndicator);
    if (wasListening || appSettings().serverAutoStart) {
        if (!m_server->startServer(appSettings().localAeTitle, appSettings().localPort, &err))
            statusBar()->showMessage(QStringLiteral("Recebimento DICOM não iniciou: %1").arg(err), 10000);
    }
    updateServerIndicator();
    if (!m_secondary && appSettings().cleanupDays > 0)
        QTimer::singleShot(4000, this, &MainWindow::startLibraryCleanup);
}

int MainWindow::cleanLibraryNow()
{
    if (!m_db || appSettings().cleanupDays <= 0)
        return 0;
    waitLibraryCleanup();
    QSet<QString> open;
    for (MainWindow* w : s_windows)
        for (const StudyPtr& s : w->m_studies)
            open.insert(s->studyUid);
    return m_db->deleteOlderThan(appSettings().cleanupDays, open);
}

void MainWindow::startLibraryCleanup()
{
    if (!m_db || appSettings().cleanupDays <= 0 || m_cleanup.isRunning())
        return;
    QSet<QString> open;
    for (MainWindow* w : s_windows)
        for (const StudyPtr& s : w->m_studies)
            open.insert(s->studyUid);
    StudyDatabase* db = m_db.get();
    const int days = appSettings().cleanupDays;
    m_cleanupCancel = false;
    m_cleanup = QtConcurrent::run([this, db, days, open]() {
        const int n = db->deleteOlderThan(days, open, &m_cleanupCancel);
        db->releaseThreadConnection();
        return n;
    });
    auto* watcher = new QFutureWatcher<int>(this);
    connect(watcher, &QFutureWatcher<int>::finished, this, [this, watcher]() {
        const int n = watcher->result();
        watcher->deleteLater();
        if (n > 0) {
            statusBar()->showMessage(QStringLiteral("Limpeza da biblioteca: %1 exame(s) com mais de %2 dias apagado(s)")
                                         .arg(n).arg(appSettings().cleanupDays), 10000);
            if (m_studyBrowser)
                m_studyBrowser->refreshLocal();
        }
    });
    watcher->setFuture(m_cleanup);
}

void MainWindow::waitLibraryCleanup()
{
    if (m_cleanup.isRunning()) {
        m_cleanupCancel = true;
        m_cleanup.waitForFinished();
    }
}

StudyBrowser* MainWindow::openStudyBrowser(int tab)
{
    if (!m_db) {
        QMessageBox::warning(this, QStringLiteral("Banco de exames"),
                             QStringLiteral("O banco de exames não pôde ser aberto. Verifique a pasta em Configurações."));
        return nullptr;
    }
    if (!m_studyBrowser) {
        m_studyBrowser = new StudyBrowser(m_db.get(), m_server, this);
        connect(m_studyBrowser, &StudyBrowser::openStudyRequested, this, [this](const QStringList& files) {
            loadPaths(files);
        });
        connect(m_studyBrowser, &StudyBrowser::serverStateChanged, this, &MainWindow::updateServerIndicator);
    }
    m_studyBrowser->selectTab(tab);
    m_studyBrowser->updateServerStatus();
    m_studyBrowser->refreshLocal();
    m_studyBrowser->show();
    m_studyBrowser->raise();
    m_studyBrowser->activateWindow();
    return m_studyBrowser;
}

void MainWindow::importToDatabase()
{
    StudyBrowser* b = openStudyBrowser(0);
    if (!b)
        return;
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("Importar pasta ou CD para o banco"));
    if (!dir.isEmpty())
        b->importPaths({dir}, appSettings().importCopy);
}

void MainWindow::updateServerIndicator()
{
    if (!m_serverIndicator)
        return;
    const bool on = m_server && m_server->isListening();
    m_serverIndicator->setText(on ? QStringLiteral("● DICOM %1:%2").arg(m_server->aeTitle()).arg(m_server->port())
                                  : QStringLiteral("○ DICOM desligado"));
    m_serverIndicator->setStyleSheet(on ? QStringLiteral("color:#6c6; padding: 0 6px")
                                        : QStringLiteral("color:#888; padding: 0 6px"));
    m_serverIndicator->setToolTip(on ? QStringLiteral("Recebendo imagens (C-STORE).")
                                     : QStringLiteral("Recebimento desligado. Ligue no Banco de exames ou em Configurações."));
}

// ---------------------------------------------------------------- reconstrução

static const double kSlabSteps[] = {0, 1, 2, 3, 5, 8, 10, 15, 20, 30, 40, 60};

// Espessura na barra: as setas e a roda andam pelos passos usuais (1, 2, 3, 5, 8, 10...); 0 aparece como "fino"
SlabSpinBox::SlabSpinBox(QWidget* parent) : QDoubleSpinBox(parent)
{
    setRange(0, 200);
    setDecimals(1);
    setSuffix(QStringLiteral(" mm"));
    setSpecialValueText(QStringLiteral("fino"));
    setKeyboardTracking(false);
    setLocale(QLocale(QLocale::Portuguese, QLocale::Brazil));
    setToolTip(QStringLiteral("Espessura da reconstrução: setas ou roda mudam o passo; digite outro valor se quiser"));
}

void SlabSpinBox::stepBy(int steps)
{
    double v = value();
    for (int i = 0; i < std::abs(steps); ++i) {
        double next = v;
        if (steps > 0) {
            for (double t : kSlabSteps)
                if (t > v + 1e-6) {
                    next = t;
                    break;
                }
        } else {
            for (double t : kSlabSteps)
                if (t < v - 1e-6)
                    next = t;
        }
        v = next;
    }
    setValue(v);
}

void MainWindow::withVolume(const SeriesPtr& series, const std::function<void(int)>& then)
{
    if (!series)
        return;
    const QString key = series->seriesUid;
    if (m_volumes.contains(key) && mpr::volume(m_volumes.value(key))) {
        then(m_volumes.value(key));
        return;
    }
    if (m_buildingVolume)
        return;
    m_buildingVolume = true;
    auto progress = std::make_shared<std::atomic<int>>(0);
    auto* dlg = new QProgressDialog(QStringLiteral("Montando o volume para reconstrução..."), QString(), 0,
                                    int(series->images.size()), this);
    dlg->setWindowModality(Qt::WindowModal);
    dlg->setMinimumDuration(400);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    auto* timer = new QTimer(dlg);
    connect(timer, &QTimer::timeout, dlg, [dlg, progress]() { dlg->setValue(progress->load()); });
    timer->start(100);
    using Out = std::pair<VolumePtr, QString>;
    auto* watcher = new QFutureWatcher<Out>(this);
    connect(watcher, &QFutureWatcher<Out>::finished, this, [this, watcher, dlg, key, then]() {
        const Out r = watcher->result();
        watcher->deleteLater();
        dlg->close();
        m_buildingVolume = false;
        if (!r.first) {
            statusBar()->showMessage(r.second, 10000);
            emit mprReady(false, r.second);
            return;
        }
        const int id = mpr::registerVolume(r.first);
        m_volumes.insert(key, id);
        if (r.first->tilted)
            statusBar()->showMessage(QStringLiteral("Gantry inclinado: a reconstrução corrige a inclinação."), 6000);
        then(id);
    });
    watcher->setFuture(QtConcurrent::run([series, progress]() {
        QString err;
        VolumePtr v = mpr::buildVolume(series, &err, progress.get());
        return Out(v, err);
    }));
}

LiverVolumetryDialog* MainWindow::liverDialog() const
{
    return m_liverDialog.data();
}

bool MainWindow::lesionToolArmed() const
{
    return m_lesionArmed;
}

void MainWindow::setLesionToolArmed(bool on)
{
    if (on && m_liverDialog) {
        statusBar()->showMessage(QStringLiteral("Feche a volumetria hepática para medir lesões."), 6000);
        on = false;
    }
    if (on)
        setObliqueToolArmed(false);
    if (m_lesionAction) {
        const QSignalBlocker b(m_lesionAction);
        m_lesionAction->setChecked(on);
    }
    if (on == m_lesionArmed)
        return;
    if (on && m_subtractionDialog)
        m_subtractionDialog->close();
    m_lesionArmed = on;
    if (!on) {
        Viewport::setMouseHook(nullptr);
        for (Viewport* v : Viewport::all())
            v->refreshCursor();
        return;
    }
    for (Viewport* v : Viewport::all())
        v->setCursor(Qt::CrossCursor);
    Viewport::setMouseHook([this](Viewport& v, QMouseEvent* e) {
        if (e->type() != QEvent::MouseButtonPress)
            return false;
        if (e->button() != Qt::LeftButton) {   // botão direito cancela
            QTimer::singleShot(0, this, [this]() { setLesionToolArmed(false); });
            return true;
        }
        Vec3 seed;
        if (!v.worldAt(e->position().toPoint(), seed)) {
            statusBar()->showMessage(QStringLiteral("Esta imagem não tem geometria para medir a lesão."), 6000);
            return true;
        }
        QPointer<Viewport> vp(&v);
        QTimer::singleShot(0, this, [this, vp, seed]() {   // fora do evento do mouse (o gancho é trocado)
            setLesionToolArmed(false);
            if (vp)
                measureLesionAt(vp, seed);
        });
        return true;
    });
    statusBar()->showMessage(QStringLiteral("Medição de lesão: clique no centro da lesão (botão direito cancela)."), 8000);
}

void MainWindow::measureLesionAt(Viewport* v, const Vec3& seed, double edgeFraction, quint64 replaceSeq, double reference)
{
    const SeriesPtr series = v ? v->series() : nullptr;
    if (!series) {
        emit lesionMeasured(false, QStringLiteral("Nenhuma série no quadro."));
        return;
    }
    QPointer<Viewport> vp(v);
    const double maxDiam = m_lesionMaxDiameter;
    auto run = [this, vp, seed, maxDiam, edgeFraction, replaceSeq, reference](VolumePtr vol) {
        if (!vol) {
            emit lesionMeasured(false, QStringLiteral("Não foi possível montar o volume da série."));
            return;
        }
        statusBar()->showMessage(QStringLiteral("Medindo a lesão..."));
        using Out = lesion::Result;
        auto* watcher = new QFutureWatcher<Out>(this);
        connect(watcher, &QFutureWatcher<Out>::finished, this, [this, watcher, vol, vp, seed, edgeFraction, replaceSeq, reference]() {
            const Out r = watcher->result();
            watcher->deleteLater();
            auto fail = [this](const QString& msg) {
                statusBar()->showMessage(msg, 10000);
                emit lesionMeasured(false, msg);
            };
            if (!r.ok)
                return fail(r.error);
            // imagem original do corte de maior diâmetro
            const SeriesPtr src = vol->source;
            int refIndex = -1;
            if (src)
                for (size_t i = 0; i < src->images.size(); ++i) {
                    const ImageRef& ref = src->images[i];
                    if (ref.hasPosition && (ref.position - vol->origins[r.bestSlice]).length() < 0.05) {
                        refIndex = int(i);
                        break;
                    }
                }
            if (refIndex < 0)
                return fail(QStringLiteral("Não encontrei a imagem original do corte medido."));
            const LoadedImage& img = *vol->slices[r.bestSlice];
            Measurement m(Tool::Bidimensional, {r.longA, r.longB, r.shortA, r.shortB});
            m.extra = lesion::describe(r, src->modality == QLatin1String("CT") ? QStringLiteral("HU") : QString());
            m.outline = QVector<QLineF>(r.outline.begin(), r.outline.end());
            m.context = QStringLiteral("S%1 Im %2").arg(src->seriesNumber).arg(refIndex + 1);
            if (!src->description.isEmpty())
                m.context += QStringLiteral(" (") + src->description + QLatin1Char(')');
            m.context += QStringLiteral(" · lesão");
            m.summary = measure::describe(m, img);
            m.diametersMm = measure::diameters(m, img);
            if (replaceSeq) {   // ajuste: a medida anterior sai
                for (const Measurement& old : MeasurementStore::all())
                    if (old.seq == replaceSeq) {
                        const auto& list = MeasurementStore::forImage(old.imageKey);
                        for (int i = 0; i < list.size(); ++i)
                            if (list[i].seq == replaceSeq) {
                                MeasurementStore::removeAt(old.imageKey, i);
                                break;
                            }
                        break;
                    }
            }
            MeasurementStore::add(src->images[refIndex].key(), m);
            m_lastLesion.seed = seed;
            m_lastLesion.viewport = vp;
            m_lastLesion.edgeFraction = edgeFraction;
            m_lastLesion.reference = reference;
            m_lastLesion.center = r.center;
            m_lastLesion.measuredCenter = r.measuredCenter;
            m_lastLesion.unit = src->modality == QLatin1String("CT") ? QStringLiteral("HU") : QString();
            m_lastLesion.seq = MeasurementStore::forImage(src->images[refIndex].key()).last().seq;
            if (vp && vp->series() && vp->series()->seriesUid == src->seriesUid)
                vp->scrollToPosition(vol->origins[r.bestSlice] + vol->row * (vol->nx * vol->sx / 2) +
                                     vol->col * (vol->ny * vol->sy / 2));
            Viewport::updateAll();
            refreshLesionAdjust();
            const QString text = m.summary.join(QStringLiteral("; "));
            statusBar()->showMessage(QStringLiteral("Lesão: ") + text, 15000);
            emit lesionMeasured(true, text);
        });
        lesion::Params p;
        p.seed = seed;
        p.maxDiameterMm = maxDiam;
        p.edgeFraction = edgeFraction;
        p.referenceValue = reference;
        watcher->setFuture(QtConcurrent::run([vol, p]() { return lesion::measure(*vol, p); }));
    };
    mpr::Spec spec;
    if (mpr::parseSeries(series, &spec)) {   // reconstrução: usa o volume de origem
        run(mpr::volume(spec.volumeId));
        return;
    }
    withVolume(series, [run](int id) { run(mpr::volume(id)); });
}

bool MainWindow::remeasureLastLesion(double edgeFraction, double maxDiameterMm, double reference)
{
    if (!m_lastLesion.seq || !m_lastLesion.viewport || !m_lastLesion.viewport->series())
        return false;
    m_lesionMaxDiameter = maxDiameterMm;
    measureLesionAt(m_lastLesion.viewport, m_lastLesion.seed, edgeFraction, m_lastLesion.seq, reference);
    return true;
}

double MainWindow::lastLesionCenter(bool* manual) const
{
    if (manual)
        *manual = std::isfinite(m_lastLesion.reference);
    return m_lastLesion.center;
}

void MainWindow::refreshLesionAdjust()
{
    if (!m_lesionAdjust)
        return;
    const bool manual = std::isfinite(m_lastLesion.reference);
    const QString unit = m_lastLesion.unit.isEmpty() ? QString() : QStringLiteral(" ") + m_lastLesion.unit;
    if (auto* ref = m_lesionAdjust->findChild<QDoubleSpinBox*>(QStringLiteral("referenciaLesao"))) {
        ref->setSuffix(unit);
        ref->setValue(m_lastLesion.center);
        ref->setEnabled(manual);
    }
    if (auto* autoRef = m_lesionAdjust->findChild<QCheckBox*>(QStringLiteral("referenciaAutomatica"))) {
        const QSignalBlocker b(autoRef);
        autoRef->setChecked(!manual);
    }
    if (auto* info = m_lesionAdjust->findChild<QLabel*>(QStringLiteral("referenciaInfo")))
        info->setText(QStringLiteral("Mediana em volta do ponto: %1%2")
                          .arg(QLocale(QLocale::Portuguese, QLocale::Brazil).toString(m_lastLesion.measuredCenter, 'f', 0), unit));
}

void MainWindow::openLesionAdjust()
{
    if (!m_lastLesion.seq) {
        statusBar()->showMessage(QStringLiteral("Meça uma lesão primeiro (Shift+L)."), 6000);
        return;
    }
    if (!m_lesionAdjust) {
        auto* dlg = new QDialog(this);
        dlg->setObjectName(QStringLiteral("ajusteLesao"));
        dlg->setWindowTitle(QStringLiteral("Ajustar medida da lesão"));
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        auto* form = new QFormLayout(dlg);
        auto* help = new QLabel(QStringLiteral(
            "Refaz a segmentação da última lesão a partir do mesmo ponto.<br>"
            "<b>Borda</b> maior inclui mais da transição (lesão maior); menor fica mais justa.<br>"
            "As pontas dos eixos também podem ser arrastadas na imagem."));
        help->setWordWrap(true);
        form->addRow(help);
        auto* edge = new QSpinBox;
        edge->setObjectName(QStringLiteral("bordaLesao"));
        edge->setRange(20, 80);
        edge->setSingleStep(5);
        edge->setSuffix(QStringLiteral(" % do contraste"));
        auto* diam = new QDoubleSpinBox;
        diam->setObjectName(QStringLiteral("diametroMaximo"));
        diam->setRange(10, 200);
        diam->setDecimals(0);
        diam->setSingleStep(10);
        diam->setSuffix(QStringLiteral(" mm"));
        form->addRow(QStringLiteral("Borda:"), edge);
        form->addRow(QStringLiteral("Diâmetro máximo:"), diam);
        // sinal de referência: automático (mediana em ~3 mm do ponto) ou escolhido para ajuste fino
        auto* autoRef = new QCheckBox(QStringLiteral("Automático"));
        autoRef->setObjectName(QStringLiteral("referenciaAutomatica"));
        auto* ref = new QDoubleSpinBox;
        ref->setObjectName(QStringLiteral("referenciaLesao"));
        ref->setRange(-3000, 100000);
        ref->setDecimals(0);
        ref->setSingleStep(5);
        ref->setToolTip(QStringLiteral("Média do sinal da lesão usada para separar a lesão do tecido em volta. "
                                       "Suba ou desça em pequenos passos e clique em Remedir."));
        auto* refRow = new QHBoxLayout;
        refRow->addWidget(ref, 1);
        refRow->addWidget(autoRef);
        form->addRow(QStringLiteral("Sinal de referência:"), refRow);
        auto* refInfo = new QLabel;
        refInfo->setObjectName(QStringLiteral("referenciaInfo"));
        form->addRow(QString(), refInfo);
        connect(autoRef, &QCheckBox::toggled, ref, [ref](bool on) { ref->setEnabled(!on); });
        auto* box = new QDialogButtonBox;
        QPushButton* again = box->addButton(QStringLiteral("Remedir"), QDialogButtonBox::ApplyRole);
        box->addButton(QDialogButtonBox::Close);
        form->addRow(box);
        connect(box, &QDialogButtonBox::rejected, dlg, &QDialog::close);
        connect(again, &QPushButton::clicked, this, [this, edge, diam, autoRef, ref]() {
            const double reference = autoRef->isChecked() ? std::numeric_limits<double>::quiet_NaN() : ref->value();
            if (!remeasureLastLesion(edge->value() / 100.0, diam->value(), reference))
                statusBar()->showMessage(QStringLiteral("A lesão medida não está mais aberta."), 6000);
        });
        m_lesionAdjust = dlg;
    }
    if (auto* edge = m_lesionAdjust->findChild<QSpinBox*>(QStringLiteral("bordaLesao")))
        edge->setValue(int(std::lround(m_lastLesion.edgeFraction * 100)));
    if (auto* diam = m_lesionAdjust->findChild<QDoubleSpinBox*>(QStringLiteral("diametroMaximo")))
        diam->setValue(m_lesionMaxDiameter);
    refreshLesionAdjust();
    m_lesionAdjust->show();
    m_lesionAdjust->raise();
}

void MainWindow::openLiverVolumetry()
{
    setLesionToolArmed(false);
    setObliqueToolArmed(false);
    if (m_subtractionDialog)
        m_subtractionDialog->close();   // os ganchos do mouse são de uma ferramenta por vez
    if (!m_liverDialog) {
        auto provider = [this](const SeriesPtr& series, std::function<void(VolumePtr)> done) {
            SeriesPtr src = series;
            mpr::Spec spec;
            if (mpr::parseSeries(series, &spec)) {   // reconstrução: usa o volume de origem
                done(mpr::volume(spec.volumeId));
                return;
            }
            withVolume(src, [done](int id) { done(mpr::volume(id)); });
        };
        m_liverDialog = new LiverVolumetryDialog(provider, [this]() { return m_active; }, this);
        m_liverDialog->setAttribute(Qt::WA_DeleteOnClose);
        m_liverDialog->resize(460, 640);
    }
    m_liverDialog->show();
    m_liverDialog->raise();
    m_liverDialog->activateWindow();
    statusBar()->showMessage(QStringLiteral("Volumetria: escolha o órgão, clique em \"Marcar ponto\" e depois no parênquima."), 8000);
}

void MainWindow::openGuidedMeasure(guided::Kind kind)
{
    setLesionToolArmed(false);
    setObliqueToolArmed(false);
    if (m_liverDialog)
        m_liverDialog->close();   // os ganchos do mouse são de uma ferramenta por vez
    if (m_subtractionDialog)
        m_subtractionDialog->close();
    if (!m_guidedDialog) {
        m_guidedDialog = new GuidedMeasureDialog(kind, [this](const QString& t) {
            openReport();
            if (m_report)
                m_report->insertText(t);
        }, this);
        m_guidedDialog->setAttribute(Qt::WA_DeleteOnClose);
    } else if (m_guidedDialog->kind() != kind) {
        m_guidedDialog->setKind(kind);
    }
    m_guidedDialog->show();
    m_guidedDialog->raise();
    statusBar()->showMessage(guided::title(kind) + QStringLiteral(": siga os passos indicados na janela."), 6000);
}

void MainWindow::openManualSubtraction()
{
    if (!m_active || !m_active->series() || !m_active->study()) {
        statusBar()->showMessage(QStringLiteral("Subtração manual: abra uma fase do dinâmico"), 6000);
        return;
    }
    setLesionToolArmed(false);
    setObliqueToolArmed(false);
    if (m_liverDialog)
        m_liverDialog->close();   // os ganchos do mouse são de uma ferramenta por vez
    if (m_guidedDialog)
        m_guidedDialog->close();
    if (!m_subtractionDialog) {
        const auto rebuild = [this]() {
            for (MainWindow* w : s_windows)
                w->m_browser->setStudies(w->m_studies);
        };
        m_subtractionDialog = new SubtractionDialog(
            [this, rebuild](const StudyPtr& study, const SeriesPtr& series) {
                auto& list = study->series;
                list.erase(std::remove_if(list.begin(), list.end(),
                                          [&](const SeriesPtr& s) { return s->seriesUid == series->seriesUid; }),
                           list.end());
                list.push_back(series);
                rebuild();
                Viewport* v = m_active;
                if (!v)
                    return;
                Vec3 origin, normal;
                const bool hadPlane = v->planeInfo(origin, normal);
                v->setSeries(study, series, int(series->images.size()) / 2);
                if (hadPlane)
                    v->scrollToPosition(origin);
                rebuildLinks();
            },
            rebuild, this);
        m_subtractionDialog->setAttribute(Qt::WA_DeleteOnClose);
    }
    m_subtractionDialog->setStudy(m_active->study(), m_active->series());
    m_subtractionDialog->show();
    m_subtractionDialog->raise();
}

SubtractionDialog* MainWindow::subtractionDialog() const
{
    return m_subtractionDialog;
}

GuidedMeasureDialog* MainWindow::guidedDialog() const
{
    return m_guidedDialog;
}

void MainWindow::replaceSeries(Viewport* v, const SeriesPtr& series)
{
    if (!v || !series)
        return;
    // Mantém a posição anatômica e a janela
    Vec3 origin, normal;
    const bool hadPlane = v->planeInfo(origin, normal);
    const double c = v->windowCenter(), w = v->windowWidth();
    const bool hadImage = v->currentImage() != nullptr;
    v->setSeries(v->study(), series, int(series->images.size()) / 2);
    if (hadPlane)
        v->scrollToPosition(origin);
    if (hadImage)
        v->setWindow(c, w);
    if (v == m_active)
        updateReconControls();
}

void MainWindow::openMpr()
{
    if (!m_active || !m_active->series())
        return;
    SeriesPtr src = m_active->series();
    mpr::Spec spec;
    if (mpr::parseSeries(src, &spec)) { // já é reconstrução: usa a série de origem
        const VolumePtr vol = mpr::volume(spec.volumeId);
        if (!vol)
            return;
        src = vol->source;
    }
    const StudyPtr study = m_active->study();
    const double c = m_active->windowCenter(), w = m_active->windowWidth();
    const bool hasWindow = m_active->currentImage() != nullptr;
    withVolume(src, [this, study, src, c, w, hasWindow](int id) {
        MainWindow* target = appSettings().mprSeparateWindow && !m_isMprWindow ? ensureMprWindow() : this;
        target->showMpr(study, src, id, c, w, hasWindow);
        if (target != this) {
            // as reconstruções também na lista de séries desta janela
            m_browser->setStudies(m_studies);
            target->raise();
            target->activateWindow();
        }
        emit mprReady(true, {});
    });
}

void MainWindow::alignHeadCt()
{
    if (!m_active || !m_active->series()) {
        emit headAligned(false, QStringLiteral("Nenhuma série aberta."));
        return;
    }
    const SeriesPtr shown = m_active->series();
    SeriesPtr src = shown;
    // plano, modo e espessura do quadro são mantidos: axial vira axial alinhado, coronal vira coronal alinhado...
    mpr::Mode mode = mpr::Mode::Average;
    double thickness = 0;
    mpr::Spec spec;
    if (mpr::parseSeries(shown, &spec)) {
        const VolumePtr vol = mpr::volume(spec.volumeId);
        if (!vol)
            return;
        src = vol->source;
        mode = spec.mode;
        thickness = spec.thickness;
    }
    const int kind = shown->hasOrientation ? orient::dominantPlane(shown->rowDir, shown->colDir) : 0;
    QPointer<Viewport> target(m_active);
    statusBar()->showMessage(QStringLiteral("Alinhando a TC de crânio..."));
    withVolume(src, [=](int id) {
        const VolumePtr vol = mpr::volume(id);
        if (!vol) {
            emit headAligned(false, QStringLiteral("Não foi possível montar o volume."));
            return;
        }
        auto apply = [=](const headalign::Result& r) {
            if (!target || target->series() != shown) {   // o quadro mudou durante o cálculo
                emit headAligned(false, QStringLiteral("A série do quadro mudou durante o alinhamento."));
                return;
            }
            // axial: direita da imagem = esquerda do paciente, baixo = posterior, da cabeça para os pés
            // coronal: baixo = pés, de anterior para posterior; sagital: direita = posterior, da direita para a esquerda
            const mpr::Plane plane = kind == 1   ? mpr::registerPlane(r.left, r.superior * -1, false)
                                     : kind == 2 ? mpr::registerPlane(r.posterior, r.superior * -1, true)
                                                 : mpr::registerPlane(r.left, r.posterior, true);
            const Vec3 normal = kind == 1 ? r.posterior : kind == 2 ? r.left : r.superior;
            // mesmo nível: onde o eixo do crânio cruza o corte que estava na tela
            Vec3 level = r.center, origin, n;
            if (target->planeInfo(origin, n) && std::abs(normal.dot(n)) > 0.3)
                level = r.center + normal * ((origin - r.center).dot(n) / normal.dot(n));
            replaceSeries(target, mpr::makeSeries(id, plane, mode, thickness));
            target->scrollToPosition(level);
            rebuildLinks();
            QLocale br(QLocale::Portuguese, QLocale::Brazil);
            statusBar()->showMessage(
                QStringLiteral("Crânio alinhado no quadro: rotação axial %1°, inclinação lateral %2°, inclinação "
                               "anteroposterior %3° (simetria %4%). Shift+O volta ao original; Shift+B ajusta à mão.")
                    .arg(br.toString(r.yawDeg, 'f', 1), br.toString(r.rollDeg, 'f', 1), br.toString(r.pitchDeg, 'f', 1),
                         br.toString(r.symmetry * 100, 'f', 0)), 12000);
            emit headAligned(true, {});
        };
        if (m_headAlign.contains(id)) {   // outro quadro da mesma série: já calculado
            apply(m_headAlign.value(id));
            return;
        }
        QApplication::setOverrideCursor(Qt::WaitCursor);
        auto* watcher = new QFutureWatcher<headalign::Result>(this);
        connect(watcher, &QFutureWatcher<headalign::Result>::finished, this, [=]() {
            QApplication::restoreOverrideCursor();
            const headalign::Result r = watcher->result();
            watcher->deleteLater();
            if (!r.ok) {
                statusBar()->showMessage(r.error, 8000);
                emit headAligned(false, r.error);
                return;
            }
            m_headAlign.insert(id, r);
            apply(r);
        });
        watcher->setFuture(QtConcurrent::run([vol]() { return headalign::align(*vol); }));
    });
}

MainWindow* MainWindow::ensureMprWindow()
{
    if (m_mprWindow)
        return m_mprWindow;
    auto* w = new MainWindow(nullptr, true);
    w->m_isMprWindow = true;
    w->m_sync = m_sync;
    w->m_syncWindow = m_syncWindow;
    w->m_syncZoom = m_syncZoom;
    if (w->m_syncAction)
        w->m_syncAction->setChecked(m_sync);
    if (!m_studies.empty())
        w->onIndexed(m_studies);
    // na outra tela, se houver; senão, do mesmo tamanho desta
    QScreen* here = screen();
    bool placed = false;
    for (QScreen* sc : QGuiApplication::screens())
        if (sc != here) {
            w->setGeometry(sc->availableGeometry());
            placed = true;
            break;
        }
    if (!placed)
        w->setGeometry(geometry());
    w->show();
    if (placed)
        w->showMaximized();
    m_mprWindow = w;
    return w;
}

void MainWindow::showMpr(const StudyPtr& study, const SeriesPtr& src, int id, double c, double w, bool hasWindow)
{
    const mpr::Plane planes[] = {mpr::Plane::Axial, mpr::Plane::Coronal, mpr::Plane::Sagittal};
    std::vector<SeriesPtr> list;
    for (mpr::Plane p : planes)
        list.push_back(mpr::makeSeries(id, p, mpr::Mode::Average, 0));
    // Mostra as reconstruções na lista de séries (uma vez por volume)
    if (study) {
        bool listed = false;
        for (const SeriesPtr& s : study->series)
            listed |= s->seriesUid == list[0]->seriesUid;
        if (!listed) {
            for (const SeriesPtr& s : list)
                study->series.push_back(s);
            m_browser->setStudies(m_studies);
        }
    }
    m_pages.clear();
    m_pageIndex = -1;
    m_links.clear();
    setLayoutGrid(1, 3);
    const VolumePtr vol = mpr::volume(id);
    Vec3 cs[8];
    vol->corners(cs);
    Vec3 center;
    for (const Vec3& p : cs)
        center = center + p * 0.125;
    const auto vps = visibleViewports();
    for (int i = 0; i < 3 && i < vps.size(); ++i) {
        Viewport* v = vps[i];
        v->setDisplayDefaults(false, false, 0);
        v->setCaption(QString());
        v->setSeries(study, list[size_t(i)], int(list[size_t(i)]->images.size()) / 2);
        v->scrollToPosition(center);
        if (hasWindow)
            v->setWindow(c, w);
        v->setCrosshair(center);
    }
    updateReferenceLines(id);
    setActive(vps[0]);
    if (!m_sync)
        setSync(true);
    setTool(Tool::Crosshair);
    statusBar()->showMessage(QStringLiteral("MPR de \"%1\": clique para mover a cruz; arraste uma linha colorida (pelas alças) "
                                            "para girar os outros planos (oblíquo); Alt+0 restaura; Alt+2 = MIP; [ ] = espessura")
                                 .arg(src->description), 10000);
    if (m_isMprWindow)
        setWindowTitle(QStringLiteral("Natila Dicom Viewer — MPR de %1")
                           .arg(src->description.isEmpty() ? QStringLiteral("série") : src->description));
}

void MainWindow::setSlab(int mode, double thickness)
{
    Viewport* v = m_active;
    if (!v || !v->series())
        return;
    mpr::Spec spec;
    if (mpr::parseSeries(v->series(), &spec)) {
        replaceSeries(v, mpr::makeSeries(spec.volumeId, spec.plane, mpr::Mode(mode), thickness));
        emit mprReady(true, {});
        return;
    }
    // Série original: reconstrói no próprio plano de aquisição
    withVolume(v->series(), [this, v, mode, thickness](int id) {
        replaceSeries(v, mpr::makeSeries(id, mpr::Plane::Original, mpr::Mode(mode), thickness));
        emit mprReady(true, {});
    });
}

int MainWindow::separateSequences(int criterion)
{
    Viewport* v = m_active;
    const SeriesPtr src = v ? v->series() : nullptr;
    const StudyPtr study = v ? v->study() : nullptr;
    if (!src || !study) {
        statusBar()->showMessage(QStringLiteral("Separar sequências: escolha um quadro com uma série."), 6000);
        return 0;
    }
    if (src->seriesUid.contains(QLatin1Char(':'))) {
        statusBar()->showMessage(QStringLiteral("Separar sequências: use a série original (não a reconstrução)."), 6000);
        return 0;
    }
    seriessplit::Criterion used = seriessplit::Criterion::Auto;
    std::vector<SeriesPtr> subs = seriessplit::split(*src, seriessplit::Criterion(criterion), &used);
    if (subs.empty()) {
        statusBar()->showMessage(QStringLiteral("Separar sequências: \"%1\" não tem sequências agrupadas (mesmo b, tipo, "
                                                "TE e fase em todas as imagens).").arg(src->description), 8000);
        return 0;
    }
    // Na lista de séries, logo depois da original; separada antes pelo mesmo critério: reaproveita
    auto pos = std::find(study->series.begin(), study->series.end(), src);
    size_t insertAt = pos == study->series.end() ? study->series.size() : size_t(pos - study->series.begin()) + 1;
    for (SeriesPtr& sub : subs) {
        auto same = std::find_if(study->series.begin(), study->series.end(),
                                 [&](const SeriesPtr& x) { return x->seriesUid == sub->seriesUid; });
        if (same != study->series.end()) {
            sub = *same;
            insertAt = size_t(same - study->series.begin()) + 1;
            continue;
        }
        study->series.insert(study->series.begin() + std::ptrdiff_t(insertAt), sub);
        ++insertAt;
    }
    m_browser->setStudies(m_studies);

    // Acrescenta ao layout aberto: primeiro os quadros vazios, depois quadros novos (a grade cresce)
    if (m_maximized)
        toggleMaximize(v);
    QVector<Viewport*> vps = visibleViewports();
    int empty = 0;
    for (Viewport* x : vps)
        empty += x->series() ? 0 : 1;
    const int needed = std::min(kMaxViewports, int(vps.size()) + std::max(0, int(subs.size()) - empty));
    if (needed > vps.size()) {
        int bestR = m_rows, bestC = m_cols;
        double best = 1e9;
        for (int r = 1; r <= kMaxRows; ++r) {
            const int c = (needed + r - 1) / r;
            if (c > kMaxCols)
                continue;
            const double score = (r * c - needed) + 1.5 * std::abs(double(c) / r - 1.6);
            if (score < best) {
                best = score;
                bestR = r;
                bestC = c;
            }
        }
        const int before = int(vps.size());
        setLayoutGrid(bestR, bestC);
        vps = visibleViewports();
        for (int i = before; i < vps.size(); ++i)
            vps[i]->clear();   // quadros que voltam a aparecer começam vazios
    }
    int opened = 0;
    for (Viewport* x : vps) {
        if (opened >= int(subs.size()))
            break;
        if (x->series())
            continue;
        x->setSeries(study, subs[size_t(opened)], int(subs[size_t(opened)]->images.size()) / 2);
        ++opened;
    }
    rebuildLinks();
    QString msg = QStringLiteral("Série separada por %1 em %2 sequências").arg(seriessplit::criterionName(used)).arg(subs.size());
    if (opened < int(subs.size()))
        msg += QStringLiteral(" (%1 na tela; as outras estão na lista de séries)").arg(opened);
    statusBar()->showMessage(msg + QLatin1Char('.'), 8000);
    return opened;
}

void MainWindow::setReconPlane(int plane)
{
    Viewport* v = m_active;
    if (!v || !v->series())
        return;
    const mpr::Plane p = mpr::Plane(plane);
    mpr::Spec spec;
    if (mpr::parseSeries(v->series(), &spec)) {
        const VolumePtr vol = mpr::volume(spec.volumeId);
        if (p == mpr::Plane::Original && spec.thickness <= 0 && vol && vol->source) {
            replaceSeries(v, vol->source);   // volta aos cortes adquiridos
        } else {
            replaceSeries(v, mpr::makeSeries(spec.volumeId, p, spec.mode, spec.thickness));
        }
        emit mprReady(true, {});
        return;
    }
    if (p == mpr::Plane::Original)
        return;   // já é a série original
    withVolume(v->series(), [this, v, p](int id) {
        replaceSeries(v, mpr::makeSeries(id, p, mpr::Mode::Average, 0));
        emit mprReady(true, {});
    });
}

// ---------------------------------------------------------------- plano oblíquo no quadro

// Volume e eixos do plano mostrado no quadro (série reconstruída ou original). then(volumeId, u, v, reverse).
void MainWindow::withPlaneOf(Viewport* v, const std::function<void(int, Vec3, Vec3, bool, mpr::Spec)>& then)
{
    if (!v || !v->series())
        return;
    mpr::Spec spec;
    if (mpr::parseSeries(v->series(), &spec)) {
        Vec3 u, w, step;
        if (!mpr::planeAxes(spec.plane, &u, &w, &step)) {
            const ImagePtr img = v->currentImage();
            if (!img)
                return;
            u = img->rowDir;
            w = img->colDir;
            step = u.cross(w);
        }
        then(spec.volumeId, u, w, step.dot(u.cross(w)) < 0, spec);
        return;
    }
    const ImagePtr img = v->currentImage();
    if (!img || !img->hasOrientation || !v->series()->hasOrientation)
        return;
    const Vec3 u = img->rowDir, w = img->colDir;
    QPointer<Viewport> vp(v);
    withVolume(v->series(), [vp, u, w, then](int id) {
        if (!vp)
            return;
        mpr::Spec s;
        s.volumeId = id;
        s.plane = mpr::Plane::Original;
        then(id, u, w, false, s);
    });
}

bool MainWindow::swivelPlane(Viewport* v, double yawDeg, double pitchDeg, double rollDeg, const Vec3* pivotIn,
                             const QPointF* pivotScreenIn)
{
    // Pivotar (swivel): o plano do quadro gira em torno de um ponto fixo do paciente (o pivô, onde se clicou), que
    // continua no mesmo lugar da tela. yaw = em torno do eixo vertical da tela que passa pelo pivô, pitch = do eixo
    // horizontal, roll = no próprio plano.
    if (!v || !v->currentImage() || m_swivelBusy)
        return false;
    Vec3 pivot;
    if (pivotIn)
        pivot = *pivotIn;
    else if (!v->worldAt(v->rect().center(), pivot))
        return false;
    QPointF pivotScreen = QRectF(v->rect()).center();
    if (pivotScreenIn)
        pivotScreen = *pivotScreenIn;
    else if (pivotIn)
        v->screenOf(pivot, &pivotScreen);
    // Eixos de giro pela tela (como o usuário vê, já com giro/espelhamento da exibição): vertical e horizontal da
    // tela no espaço do paciente
    Vec3 p0, pRight, pDown;
    const QPoint sc = v->rect().center();
    if (!v->worldAt(sc, p0) || !v->worldAt(sc + QPoint(50, 0), pRight) || !v->worldAt(sc + QPoint(0, 50), pDown))
        return false;
    const Vec3 screenRight = (pRight - p0).normalized(), screenDown = (pDown - p0).normalized();
    m_swivelBusy = true;
    QPointer<Viewport> vp(v);
    withPlaneOf(v, [this, vp, pivot, pivotScreen, yawDeg, pitchDeg, rollDeg, screenRight, screenDown](
                       int id, Vec3 u, Vec3 w, bool reverse, mpr::Spec spec) {
        m_swivelBusy = false;
        if (!vp)
            return;
        const double k = M_PI / 180;
        if (yawDeg != 0) {   // arrastar na horizontal: gira em torno do eixo vertical da tela
            u = mpr::rotate(u, screenDown, yawDeg * k);
            w = mpr::rotate(w, screenDown, yawDeg * k);
        }
        if (pitchDeg != 0) {   // na vertical: em torno do eixo horizontal da tela
            const Vec3 axis = mpr::rotate(screenRight, screenDown, yawDeg * k);
            u = mpr::rotate(u, axis, pitchDeg * k);
            w = mpr::rotate(w, axis, pitchDeg * k);
        }
        if (rollDeg != 0) {   // Shift: no próprio plano
            const Vec3 n = u.cross(w).normalized();
            u = mpr::rotate(u, n, rollDeg * k);
            w = mpr::rotate(w, n, rollDeg * k);
        }
        u = u.normalized();
        w = (w - u * w.dot(u)).normalized();
        const mpr::Plane plane = mpr::registerPlane(u, w, reverse);
        // mesma apresentação de tela (giro, espelhamento, zoom, janela): sem "pular" quando o plano passa de 45°
        vp->setSeriesKeepingDisplay(vp->study(), mpr::makeSeries(id, plane, spec.mode, spec.thickness));
        vp->scrollToPosition(pivot);   // o corte mostrado passa pelo pivô
        vp->placeAt(pivot, pivotScreen);   // o pivô fica parado na tela
        if (vp == m_active)
            updateReconControls();
        emit mprReady(true, {});
        // movimento acumulado enquanto este passo era calculado
        if (vp == m_swivelView && (m_swivelPending != QPointF() || m_swivelRollPending != 0))
            QTimer::singleShot(0, this, [this]() { flushSwivel(); });
    });
    return true;
}

void MainWindow::flushSwivel()
{
    if (!m_swivelView || m_swivelBusy || (m_swivelPending == QPointF() && m_swivelRollPending == 0))
        return;
    const QPointF d = m_swivelPending;
    const double roll = m_swivelRollPending;
    m_swivelPending = QPointF();
    m_swivelRollPending = 0;
    swivelPlane(m_swivelView, d.x(), d.y(), roll, &m_swivelPivot, &m_swivelPivotScreen);
}

bool MainWindow::obliqueToolArmed() const
{
    return m_obliqueArmed;
}

bool MainWindow::swivelPivot(Viewport** view, Vec3* pivot) const
{
    if (!m_swivelPivotView)
        return false;
    if (view)
        *view = m_swivelPivotView;
    if (pivot)
        *pivot = m_swivelPivot;
    return true;
}

void MainWindow::setObliqueToolArmed(bool on)
{
    if (on && m_liverDialog) {
        statusBar()->showMessage(QStringLiteral("Feche a volumetria hepática para criar um plano oblíquo."), 6000);
        on = false;
    }
    if (on)
        setLesionToolArmed(false);
    if (m_obliqueAction) {
        const QSignalBlocker b(m_obliqueAction);
        m_obliqueAction->setChecked(on);
    }
    if (on == m_obliqueArmed)
        return;
    if (on && m_subtractionDialog)
        m_subtractionDialog->close();
    m_obliqueArmed = on;
    m_swivelView = nullptr;
    m_swivelPivotView = nullptr;
    if (!on) {
        Viewport::setMouseHook(nullptr);
        Viewport::setPaintHook(nullptr);
        for (Viewport* v : Viewport::all())
            v->refreshCursor();
        Viewport::updateAll();
        return;
    }
    for (Viewport* v : Viewport::all())
        v->setCursor(Qt::CrossCursor);
    // Marca do pivô: alvo laranja no ponto fixo, com os dois eixos de giro (horizontal e vertical da tela)
    Viewport::setPaintHook([this](QPainter& p, const Viewport& v) {
        if (!v.currentImage() || &v != m_swivelPivotView)
            return;
        QPointF c;
        double dist = 0;
        if (!v.screenOf(m_swivelPivot, &c, &dist) || dist > std::max(2.0, v.currentImage()->sliceThickness))
            return;   // fora do corte mostrado (após rolar)
        p.setRenderHint(QPainter::Antialiasing, true);
        const QColor orange(255, 140, 0, 230);
        p.setPen(QPen(QColor(255, 140, 0, 120), 1, Qt::DashLine));
        p.drawLine(QPointF(0, c.y()), QPointF(v.width(), c.y()));
        p.drawLine(QPointF(c.x(), 0), QPointF(c.x(), v.height()));
        p.setPen(QPen(orange, 2));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(c, 9, 9);
        p.setBrush(orange);
        p.drawEllipse(c, 2.5, 2.5);
        p.setPen(QPen(orange));
        p.drawText(c + QPointF(13, -11), QStringLiteral("pivô"));
    });
    Viewport::setMouseHook([this](Viewport& v, QMouseEvent* e) {
        if (e->type() == QEvent::MouseButtonPress) {
            if (e->button() == Qt::RightButton) {   // botão direito encerra a ferramenta
                QTimer::singleShot(0, this, [this]() { setObliqueToolArmed(false); });
                return true;
            }
            if (e->button() != Qt::LeftButton)
                return false;
            // o clique fixa o pivô no ponto do paciente sob o mouse
            if (!v.worldAt(e->position().toPoint(), m_swivelPivot))
                return true;
            m_swivelPivotScreen = e->position();
            m_swivelPivotView = &v;
            m_swivelView = &v;
            m_swivelLast = e->position().toPoint();
            m_swivelPending = QPointF();
            m_swivelRollPending = 0;
            emit v.activated(&v);
            Viewport::updateAll();
            return true;
        }
        if (e->type() == QEvent::MouseMove && m_swivelView == &v && (e->buttons() & Qt::LeftButton)) {
            const QPoint d = e->position().toPoint() - m_swivelLast;
            m_swivelLast = e->position().toPoint();
            const double k = 0.35;   // graus por pixel
            if (e->modifiers() & Qt::ShiftModifier)
                m_swivelRollPending += d.x() * k;
            else
                m_swivelPending += QPointF(d.x() * k, d.y() * k);
            if (!m_swivelTimer->isActive())
                m_swivelTimer->start();
            return true;
        }
        if (e->type() == QEvent::MouseButtonRelease && m_swivelView == &v && e->button() == Qt::LeftButton) {
            m_swivelTimer->stop();
            flushSwivel();
            m_swivelView = nullptr;
            return true;
        }
        return false;
    });
    Viewport::updateAll();
    statusBar()->showMessage(QStringLiteral("Pivotar: clique no ponto que deve ficar fixo e arraste para girar o plano "
                                            "em torno dele (Shift + arrastar gira no próprio plano; roda rola os cortes; "
                                            "botão direito ou Shift+B encerra)."),
                             10000);
}

void MainWindow::setReconMode(int mode)
{
    mpr::Spec spec;
    const bool isMpr = m_active && mpr::parseSeries(m_active->series(), &spec);
    if (mode < 0) {   // corte fino
        if (isMpr && spec.thickness > 0)
            setSlab(int(mpr::Mode::Average), 0);
        return;
    }
    m_slabMode = mode;
    setSlab(mode, isMpr && spec.thickness > 0 ? spec.thickness : 10);
}

void MainWindow::setReconThickness(double mm)
{
    mpr::Spec spec;
    const bool isMpr = m_active && mpr::parseSeries(m_active->series(), &spec);
    if (mm <= 0) {
        setReconMode(-1);
        return;
    }
    // Corte fino engrossado: usa o último modo escolhido (padrão MIP)
    setSlab(isMpr && spec.thickness > 0 ? int(spec.mode) : m_slabMode, mm);
}

void MainWindow::updateReconMenu()
{
    mpr::Spec spec;
    const bool isMpr = m_active && mpr::parseSeries(m_active->series(), &spec);
    const int plane = isMpr ? (int(spec.plane) >= mpr::kCustomPlaneBase ? -1 : int(spec.plane)) : int(mpr::Plane::Original);
    const double thick = isMpr ? spec.thickness : 0;
    const int mode = thick > 0 ? int(spec.mode) : -1;
    bool known = false;
    for (QAction* a : m_reconMenu->actions()) {
        const QString d = a->data().toString();
        if (d.startsWith(QLatin1String("plane:")))
            a->setChecked(d.mid(6).toInt() == plane);
        else if (d.startsWith(QLatin1String("mode:")))
            a->setChecked(d.mid(5).toInt() == mode);
        else if (d.startsWith(QLatin1String("thick:")) && d != QLatin1String("thick:other")) {
            const bool on = thick > 0 && std::abs(d.mid(6).toDouble() - thick) < 1e-6;
            a->setChecked(on);
            known |= on;
        }
    }
    for (QAction* a : m_reconMenu->actions())
        if (a->data().toString() == QLatin1String("thick:other")) {
            a->setChecked(thick > 0 && !known);
            a->setText(thick > 0 && !known ? QStringLiteral("Outra espessura (%1 mm)...").arg(thick)
                                           : QStringLiteral("Outra espessura..."));
        }
    // Planos oblíquos/MPR só para séries de cortes paralelos
    const bool can = m_active && m_active->series() && (isMpr || m_active->series()->hasOrientation);
    for (QAction* a : m_reconMenu->actions())
        if (!a->data().toString().isEmpty())
            a->setEnabled(can);
}

void MainWindow::stepSlabThickness(int direction)
{
    if (!m_active)
        return;
    mpr::Spec spec;
    const bool isMpr = mpr::parseSeries(m_active->series(), &spec);
    const double cur = isMpr ? spec.thickness : 0;
    double next = cur;
    if (direction > 0) {
        for (double t : kSlabSteps)
            if (t > cur + 1e-6) {
                next = t;
                break;
            }
    } else {
        for (double t : kSlabSteps)
            if (t < cur - 1e-6)
                next = t;
    }
    if (next == cur)
        return;
    // Ao engrossar um corte fino, o padrão é MIP (nódulos, vasos); a média é escolhida por Alt+4
    const mpr::Mode mode = isMpr && cur > 0 ? spec.mode : mpr::Mode::Mip;
    setSlab(int(next > 0 ? mode : mpr::Mode::Average), next);
    statusBar()->showMessage(next > 0 ? QStringLiteral("%1 %2 mm").arg(mpr::modeName(mode)).arg(next)
                                      : QStringLiteral("Corte fino"), 3000);
}

void MainWindow::onCrosshair(Viewport* v, const Vec3& point)
{
    if (!v->series())
        return;
    m_syncing = true;
    for (Viewport* o : visibleViewports()) {
        if (!o->series() || !o->series()->hasOrientation)
            continue;
        if (o != v && o->series()->frameOfReferenceUid == v->series()->frameOfReferenceUid)
            o->scrollToPosition(point);
        if (o->series()->frameOfReferenceUid == v->series()->frameOfReferenceUid)
            o->setCrosshair(point);
    }
    m_syncing = false;
    for (Viewport* o : m_viewports)
        o->update();
}

void MainWindow::open3D()
{
    if (!m_active || !m_active->series())
        return;
    SeriesPtr src = m_active->series();
    mpr::Spec spec;
    if (mpr::parseSeries(src, &spec)) {
        const VolumePtr vol = mpr::volume(spec.volumeId);
        if (!vol)
            return;
        src = vol->source;
    }
    withVolume(src, [this, src](int id) {
        const VolumePtr vol = mpr::volume(id);
        if (!vol)
            return;
        auto progress = std::make_shared<std::atomic<int>>(0);
        auto* dlg = new QProgressDialog(QStringLiteral("Preparando o volume 3D..."), QString(), 0, 384, this);
        dlg->setWindowModality(Qt::WindowModal);
        dlg->setMinimumDuration(400);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        auto* timer = new QTimer(dlg);
        connect(timer, &QTimer::timeout, dlg, [dlg, progress]() { dlg->setValue(std::min(383, progress->load())); });
        timer->start(100);
        auto* watcher = new QFutureWatcher<GridPtr>(this);
        connect(watcher, &QFutureWatcher<GridPtr>::finished, this, [this, watcher, dlg, src]() {
            const GridPtr grid = watcher->result();
            watcher->deleteLater();
            dlg->close();
            if (!grid) {
                emit volume3DReady(nullptr, QStringLiteral("Falha ao preparar o volume 3D"));
                return;
            }
            auto* win = new Volume3DWindow(grid, src->description, this);
            win->show();
            statusBar()->showMessage(QStringLiteral("3D: arraste para girar; Shift+arrastar ajusta o limiar"), 6000);
            emit volume3DReady(win, {});
        });
        watcher->setFuture(QtConcurrent::run([vol, progress]() { return vr::buildGrid(*vol, 384, progress.get()); }));
    });
}

void MainWindow::openAdc()
{
    Viewport* v = m_active;
    if (!v || !v->series() || !v->study())
        return;
    const StudyPtr study = v->study();
    SeriesPtr src = v->series();
    if (src->seriesUid.startsWith(QLatin1String("adc:"))) // já é o mapa: recalcula a partir da série de origem
        for (const SeriesPtr& s : study->series)
            if (QStringLiteral("adc:") + s->seriesUid == src->seriesUid)
                src = s;
    const std::vector<diffusion::BSeries> set = diffusion::findBSeries(*study, src);
    if (set.empty()) {
        const QString msg = QStringLiteral("Mapa ADC: abra uma série de difusão. É preciso ter pelo menos dois valores de b "
                                           "(ex.: b 0 e b 1000) com os mesmos cortes.");
        statusBar()->showMessage(msg, 10000);
        emit adcReady(false, msg);
        return;
    }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    using Out = std::pair<SeriesPtr, QString>;
    auto* watcher = new QFutureWatcher<Out>(this);
    connect(watcher, &QFutureWatcher<Out>::finished, this, [this, watcher, v, study]() {
        QApplication::restoreOverrideCursor();
        const Out r = watcher->result();
        watcher->deleteLater();
        if (!r.first) {
            statusBar()->showMessage(r.second, 10000);
            emit adcReady(false, r.second);
            return;
        }
        // Substitui um mapa anterior da mesma série
        auto& list = study->series;
        list.erase(std::remove_if(list.begin(), list.end(),
                                  [&](const SeriesPtr& s) { return s->seriesUid == r.first->seriesUid; }),
                   list.end());
        list.push_back(r.first);
        m_browser->setStudies(m_studies);
        Vec3 origin, normal;
        const bool hadPlane = v->planeInfo(origin, normal);
        v->setSeries(study, r.first, int(r.first->images.size()) / 2);
        if (hadPlane)
            v->scrollToPosition(origin);
        statusBar()->showMessage(QStringLiteral("%1. Meça com a elipse: a média sai em %2.")
                                     .arg(r.first->description, diffusion::adcUnits()), 10000);
        emit adcReady(true, {});
    });
    watcher->setFuture(QtConcurrent::run([set]() {
        QString err;
        SeriesPtr s = diffusion::computeAdc(set, &err);
        return Out(s, err);
    }));
}

void MainWindow::showEnhancementCurve()
{
    auto fail = [this](const QString& msg) {
        statusBar()->showMessage(msg, 10000);
        emit curveReady(nullptr, msg);
    };
    Viewport* v = m_active;
    if (!v || !v->series() || !v->study() || !v->currentRef() || !v->currentImage())
        return fail(QStringLiteral("Curva de realce: abra uma fase do dinâmico"));
    const ImageRef ref = *v->currentRef();
    const ImagePtr img = v->currentImage();
    // ROI: a selecionada nesta imagem ou, se não houver, a última desenhada (elipse, retângulo, polígono fechado ou
    // mão livre)
    const Measurement* roi = nullptr;
    const QString refKey = ref.key();
    const auto& list = MeasurementStore::forImage(refKey);
    for (const Measurement& m : list)
        if (measure::isRoi(m.type) && m.pts.size() >= 2) {
            if (!roi || roi->seq != MeasurementStore::selected())
                roi = &m;
        }
    if (!roi)
        return fail(QStringLiteral("Curva de realce: desenhe uma ROI (elipse, retângulo, polígono fechado ou mão livre) "
                                   "sobre a lesão nesta imagem"));
    const std::vector<perfusion::Phase> phases = perfusion::findPhases(*v->study(), v->series());
    if (phases.size() < 3)
        return fail(QStringLiteral("Curva de realce: são necessárias pelo menos 3 fases com os mesmos cortes (encontradas: %1)")
                        .arg(phases.size()));
    if (!img->hasOrientation || !img->hasPosition || !img->hasSpacing)
        return fail(QStringLiteral("Curva de realce: imagem sem geometria"));

    // A ROI vai para as outras fases pelas coordenadas do paciente (funciona mesmo se a matriz mudar)
    std::vector<Vec3> world;
    for (const QPointF& pt : roi->pts)
        world.push_back(img->position + img->rowDir * (pt.x() * img->spacingX) + img->colDir * (pt.y() * img->spacingY));
    std::vector<perfusion::CurvePoint> curve;
    QStringList names;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    for (const perfusion::Phase& ph : phases) {
        const ImageRef* match = nullptr;
        for (const ImageRef& r : ph.series->images)
            if (r.hasPosition && (r.position - ref.position).length() < 0.5)
                match = &r;
        QString err;
        const ImagePtr pi = match ? ImageCache::instance().get(*match, &err) : nullptr;
        if (!pi || !pi->hasSpacing) {
            QApplication::restoreOverrideCursor();
            return fail(QStringLiteral("Curva de realce: corte não encontrado em %1").arg(ph.series->description));
        }
        Measurement m = *roi;
        for (int i = 0; i < m.pts.size(); ++i) {
            const Vec3 d = world[size_t(i)] - pi->position;
            m.pts[i] = QPointF(d.dot(pi->rowDir) / pi->spacingX, d.dot(pi->colDir) / pi->spacingY);
        }
        const measure::RoiStats st = measure::roiStats(m, *pi);
        curve.push_back({ph.time >= 0 ? ph.time - phases.front().time : -1.0, st.mean});
        names << ph.series->description;
    }
    QApplication::restoreOverrideCursor();
    auto* dlg = new EnhancementCurveDialog(v->series()->description, names, curve, img->units, this);
    dlg->show();
    statusBar()->showMessage(dlg->reportText(), 10000);
    emit curveReady(dlg, {});
}

void MainWindow::computeDce(bool maps)
{
    const QString what = maps ? QStringLiteral("Mapas do dinâmico") : QStringLiteral("Subtração");
    auto fail = [this](const QString& msg) {
        statusBar()->showMessage(msg, 10000);
        emit dceSeriesReady(0, msg);
    };
    Viewport* v = m_active;
    if (!v || !v->series() || !v->study())
        return fail(QStringLiteral("%1: abra uma fase do dinâmico").arg(what));
    const StudyPtr study = v->study();
    SeriesPtr src = v->series();
    const QString origin = perfusion::derivedSourceUid(src->seriesUid); // já é subtração ou mapa: usa a origem
    if (!origin.isEmpty())
        for (const SeriesPtr& s : study->series)
            if (s->seriesUid == origin)
                src = s;
    const std::vector<perfusion::Phase> phases = perfusion::findPhases(*study, src);
    const size_t need = maps ? 3 : 2;
    if (phases.size() < need)
        return fail(QStringLiteral("%1: são necessárias pelo menos %2 fases do dinâmico com os mesmos cortes (encontradas: %3)")
                        .arg(what)
                        .arg(need)
                        .arg(phases.size()));
    QApplication::setOverrideCursor(Qt::WaitCursor);
    using Out = std::pair<std::vector<SeriesPtr>, QString>;
    auto* watcher = new QFutureWatcher<Out>(this);
    connect(watcher, &QFutureWatcher<Out>::finished, this, [this, watcher, v, study, maps, what, fail]() {
        QApplication::restoreOverrideCursor();
        const Out r = watcher->result();
        watcher->deleteLater();
        if (r.first.empty())
            return fail(QStringLiteral("%1: %2").arg(what, r.second));
        // Substitui resultados anteriores das mesmas fases
        auto& list = study->series;
        for (const SeriesPtr& n : r.first)
            list.erase(std::remove_if(list.begin(), list.end(),
                                      [&](const SeriesPtr& s) { return s->seriesUid == n->seriesUid; }),
                       list.end());
        list.insert(list.end(), r.first.begin(), r.first.end());
        m_browser->setStudies(m_studies);
        // Mostra o tipo de curva (mapas) ou a primeira subtração, no mesmo corte
        const SeriesPtr show = maps ? r.first.back() : r.first.front();
        Vec3 origin, normal;
        const bool hadPlane = v->planeInfo(origin, normal);
        v->setSeries(study, show, int(show->images.size()) / 2);
        if (hadPlane)
            v->scrollToPosition(origin);
        statusBar()->showMessage(maps ? QStringLiteral("Mapas do dinâmico: pico, wash-in, washout e tipo de curva no navegador "
                                                       "de séries. Tipo: I azul, II amarelo, III vermelho.")
                                      : QStringLiteral("Subtração: %1 séries no navegador de séries.").arg(r.first.size()),
                                 10000);
        emit dceSeriesReady(int(r.first.size()), {});
    });
    watcher->setFuture(QtConcurrent::run([phases, maps]() {
        QString err;
        std::vector<SeriesPtr> s = maps ? perfusion::parametricMaps(phases, &err) : perfusion::subtractions(phases, &err);
        return Out(s, err);
    }));
}

QList<Viewport*> MainWindow::mprViewports(int volumeId) const
{
    QList<Viewport*> out;
    for (Viewport* v : visibleViewports()) {
        mpr::Spec spec;
        if (mpr::parseSeries(v->series(), &spec) && spec.volumeId == volumeId)
            out << v;
    }
    return out;
}

static Vec3 planeNormal(const SeriesPtr& s)
{
    return s->rowDir.cross(s->colDir).normalized();
}

void MainWindow::updateReferenceLines(int volumeId)
{
    // Cada viewport tem uma cor; nos outros, a linha do seu plano aparece nessa cor
    static const QColor colors[] = {QColor(255, 95, 95), QColor(80, 190, 255), QColor(255, 210, 60), QColor(120, 255, 120)};
    const QList<Viewport*> vps = mprViewports(volumeId);
    for (int i = 0; i < vps.size(); ++i) {
        QVector<Viewport::RefLine> lines;
        const Vec3 ni = planeNormal(vps[i]->series());
        for (int j = 0; j < vps.size(); ++j) {
            if (j == i)
                continue;
            const Vec3 d = ni.cross(planeNormal(vps[j]->series()));
            if (d.length() < 1e-6) // planos paralelos
                continue;
            lines.push_back({d.normalized(), colors[j % 4]});
        }
        vps[i]->setReferenceLines(lines);
    }
}

void MainWindow::rotateMprPlanes(Viewport* v, double angle)
{
    mpr::Spec spec;
    Vec3 center;
    if (!v || !mpr::parseSeries(v->series(), &spec) || !v->crosshair(&center))
        return;
    const Vec3 axis = planeNormal(v->series());
    m_syncing = true;
    for (Viewport* o : mprViewports(spec.volumeId)) {
        mpr::Spec os;
        Vec3 u, w, step;
        if (o == v || !mpr::parseSeries(o->series(), &os) || !mpr::planeAxes(os.plane, &u, &w, &step))
            continue;
        if (os.plane == mpr::Plane::Original) { // eixos da série
            u = o->series()->rowDir;
            w = o->series()->colDir;
            step = o->series()->normal;
        }
        const bool reverse = step.dot(u.cross(w)) < 0;
        const mpr::Plane plane = mpr::registerPlane(mpr::rotate(u, axis, angle), mpr::rotate(w, axis, angle), reverse);
        const double c = o->windowCenter(), ww = o->windowWidth();
        o->setSeries(o->study(), mpr::makeSeries(os.volumeId, plane, os.mode, os.thickness), 0);
        o->scrollToPosition(center);
        o->setWindow(c, ww);
        o->setCrosshair(center);
    }
    m_syncing = false;
    updateReferenceLines(spec.volumeId);
}

void MainWindow::resetMprPlanes()
{
    mpr::Spec spec;
    if (!m_active || !mpr::parseSeries(m_active->series(), &spec))
        return;
    Vec3 center;
    const bool hasCenter = m_active->crosshair(&center);
    const mpr::Plane planes[] = {mpr::Plane::Axial, mpr::Plane::Coronal, mpr::Plane::Sagittal};
    const QList<Viewport*> vps = mprViewports(spec.volumeId);
    m_syncing = true;
    for (int i = 0; i < vps.size() && i < 3; ++i) {
        mpr::Spec os;
        mpr::parseSeries(vps[i]->series(), &os);
        if (os.plane == planes[i])
            continue;
        const double c = vps[i]->windowCenter(), w = vps[i]->windowWidth();
        vps[i]->setSeries(vps[i]->study(), mpr::makeSeries(os.volumeId, planes[i], os.mode, os.thickness), 0);
        if (hasCenter) {
            vps[i]->scrollToPosition(center);
            vps[i]->setCrosshair(center);
        }
        vps[i]->setWindow(c, w);
    }
    m_syncing = false;
    updateReferenceLines(spec.volumeId);
}

bool MainWindow::ensureServerFor(const DicomNode& node, QString* error)
{
    if (node.useGet || !m_server || m_server->isListening())
        return true;
    const bool ok = m_server->startServer(appSettings().localAeTitle, appSettings().localPort, error);
    updateServerIndicator();
    if (m_studyBrowser)
        m_studyBrowser->updateServerStatus();
    return ok;
}

void MainWindow::fetchPriorFor(const StudyPtr& study)
{
    if (!appSettings().autoFetchPrior || !m_db || appSettings().nodes.empty() || m_fetchingPrior || !study
        || study->patientId.trimmed().isEmpty() || m_priorChecked.contains(study->studyUid))
        return;
    m_priorChecked.insert(study->studyUid);
    const DicomNode node = appSettings().nodes.front();
    QString err;
    if (!ensureServerFor(node, &err)) {
        statusBar()->showMessage(QStringLiteral("Exame anterior: %1").arg(err), 8000);
        return;
    }
    m_fetchingPrior = true;
    statusBar()->showMessage(QStringLiteral("Procurando exame anterior de %1 em %2...").arg(study->patientName, node.name));
    QStringList modalities = study->modalities;
    const QString ae = appSettings().localAeTitle;
    const QString patientId = study->patientId, uid = study->studyUid, date = study->studyDate;
    StudyDatabase* db = m_db.get();
    struct Out {
        QString uid, date, message;
        bool downloaded = false;
    };
    auto* watcher = new QFutureWatcher<Out>(this);
    connect(watcher, &QFutureWatcher<Out>::finished, this, [this, watcher]() {
        const Out r = watcher->result();
        watcher->deleteLater();
        m_fetchingPrior = false;
        statusBar()->showMessage(r.message, 15000);
        if (!r.uid.isEmpty() && m_db) {
            m_priorChecked.insert(r.uid); // não procurar o anterior do anterior
            bool open = false;
            for (const StudyPtr& st : m_studies)
                open |= st->studyUid == r.uid;
            if (!open && !m_loading) {
                m_loadingPrior = true;
                loadPaths(m_db->studyFiles(r.uid));
                if (!m_loading)
                    m_loadingPrior = false;
            }
        }
        emit priorFetchFinished(r.uid, r.message);
    });
    watcher->setFuture(QtConcurrent::run([ae, node, patientId, uid, date, modalities, db]() {
        Out out;
        QString err;
        // O dia do próprio exame entra na busca (dois exames no mesmo dia); depois filtra pela data/hora
        const auto priors = dicomnet::findPriorStudies(ae, node, patientId, uid, date, &err);
        std::vector<StudyRow> older;
        for (const StudyRow& p : priors)
            if (date.isEmpty() || p.studyDate <= date)
                older.push_back(p);
        if (older.empty()) {
            out.message = err.isEmpty() ? QStringLiteral("Nenhum exame anterior no PACS") : QStringLiteral("Exame anterior: %1").arg(err);
            return out;
        }
        // Prefere a mesma modalidade (se o PACS informar ModalitiesInStudy); senão, o mais recente
        const StudyRow* best = &older.front();
        for (const StudyRow& p : older) {
            bool match = false;
            for (const QString& m : modalities)
                match |= p.modalities.split(QLatin1Char('/')).contains(m);
            if (match) {
                best = &p;
                break;
            }
        }
        out.uid = best->studyUid;
        out.date = dicomutil::formatDate(best->studyDate);
        const QString what = QStringLiteral("Exame anterior de %1%2").arg(out.date,
                                 best->description.isEmpty() ? QString() : QStringLiteral(" (") + best->description + QLatin1Char(')'));
        if (db->instanceCount(best->studyUid) > 0) {
            out.message = what + QStringLiteral(" já está no banco. Pressione K para comparar.");
        } else if (dicomnet::retrieveStudy(ae, node, best->studyUid, db, nullptr, &err)) {
            out.downloaded = true;
            out.message = what + QStringLiteral(" baixado do PACS. Pressione K para comparar.");
        } else {
            out.message = what + QStringLiteral(": falha ao baixar (%1)").arg(err);
            out.uid.clear();
        }
        db->releaseThreadConnection();
        return out;
    }));
}

void MainWindow::onStudiesReceived(const QStringList& studyUids, int images, const QString& callingAe)
{
    QStringList names;
    for (const QString& uid : studyUids) {
        const StudyRow r = m_db ? m_db->study(uid) : StudyRow{};
        names << (r.patientName.isEmpty() ? uid : r.patientName + QStringLiteral(" (") + r.modalities + QLatin1Char(')'));
    }
    statusBar()->showMessage(QStringLiteral("Recebido de %1: %2 imagem(ns) — %3")
                                 .arg(callingAe).arg(images).arg(names.join(QStringLiteral(", "))),
                             15000);
}

void MainWindow::buildUi()
{
    m_gridHost = new QWidget;
    m_gridHost->setStyleSheet(QStringLiteral("background:#000;"));
    m_grid = new QGridLayout(m_gridHost);
    m_grid->setContentsMargins(0, 0, 0, 0);
    m_grid->setSpacing(2);
    m_stack = new QStackedWidget;
    m_stack->setObjectName(QStringLiteral("areaCentral"));
    if (!m_secondary) {
        m_welcome = new WelcomePage;
        m_stack->addWidget(m_welcome);
        connect(m_welcome, &WelcomePage::openFolderRequested, this, &MainWindow::openFolder);
        connect(m_welcome, &WelcomePage::openCdRequested, this, &MainWindow::openCd);
        connect(m_welcome, &WelcomePage::openZipRequested, this, &MainWindow::openZip);
        connect(m_welcome, &WelcomePage::databaseRequested, this, [this]() { openStudyBrowser(0); });
        connect(m_welcome, &WelcomePage::pacsRequested, this, [this]() { openStudyBrowser(1); });
        connect(m_welcome, &WelcomePage::openRecentRequested, this, [this](const QStringList& paths) { loadPaths(paths); });
        connect(m_welcome, &WelcomePage::backRequested, this, [this]() { showWelcome(false); });
    }
    m_stack->addWidget(m_gridHost);
    m_stack->setCurrentWidget(m_welcome ? static_cast<QWidget*>(m_welcome) : m_gridHost);
    setCentralWidget(m_stack);

    for (int i = 0; i < kMaxViewports; ++i) {
        auto* v = new Viewport(m_gridHost);
        v->hide();
        v->setStudyRankProvider([this](const StudyPtr& st) { return hanging::studyRank(st, m_studies); });
        connect(v, &Viewport::activated, this, &MainWindow::setActive);
        connect(v, &Viewport::imageChanged, this, &MainWindow::onImageChanged);
        connect(v, &Viewport::maximizeRequested, this, &MainWindow::toggleMaximize);
        connect(v, &Viewport::seriesMenuRequested, this, &MainWindow::showSeriesMenu);
        connect(v, &Viewport::vertebraClicked, this, [this](Viewport* vp, const Vec3& p, bool remove) {
            if (!vp->study())
                return;
            if (remove) {
                if (vertebra::removeNear(vp->study()->studyUid, p, 15))
                    Viewport::updateAll();
                return;
            }
            QString name;
            if (appSettings().vertebraAsk && vertebra::forStudy(vp->study()->studyUid).empty()) {
                // 1º clique no exame: qual é esta vértebra e para que lado contar
                QDialog dlg(this);
                dlg.setWindowTitle(QStringLiteral("Contador de vértebras"));
                auto* form = new QFormLayout(&dlg);
                auto* combo = new QComboBox;
                combo->addItems(vertebra::sequence());
                combo->setCurrentText(appSettings().vertebraStart);
                auto* dir = new QComboBox;
                dir->addItems({QStringLiteral("descendo (para os pés)"), QStringLiteral("subindo (para a cabeça)")});
                dir->setCurrentIndex(appSettings().vertebraDirection >= 0 ? 0 : 1);
                auto* ask = new QCheckBox(QStringLiteral("Perguntar no 1º clique de cada exame"));
                ask->setChecked(true);
                form->addRow(QStringLiteral("Esta vértebra é:"), combo);
                form->addRow(QStringLiteral("Próximos cliques:"), dir);
                form->addRow(ask);
                auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
                form->addRow(box);
                connect(box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
                connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
                if (dlg.exec() != QDialog::Accepted)
                    return;
                appSettings().vertebraStart = combo->currentText();
                appSettings().vertebraDirection = dir->currentIndex() == 0 ? 1 : -1;
                appSettings().vertebraAsk = ask->isChecked();
                appSettings().save();
                name = combo->currentText();
            }
            labelVertebraAt(vp, p, name);
        });
        connect(v, &Viewport::windowChanged, this, &MainWindow::onWindowChanged);
        connect(v, &Viewport::viewChanged, this, &MainWindow::onViewChanged);
        connect(v, &Viewport::crosshairMoved, this, &MainWindow::onCrosshair);
        connect(v, &Viewport::planeRotated, this, &MainWindow::rotateMprPlanes);
        connect(v, &Viewport::cursorInfo, this, [this](const QString& t) { m_cursorLabel->setText(t); });
        connect(v, &Viewport::swapRequested, this, &MainWindow::swapViewports);
        connect(v, &Viewport::seriesDropped, this, [this](Viewport* vp, const QString& uid) {
            StudyPtr st;
            SeriesPtr se;
            if (findSeries(uid, st, se)) {
                vp->setSeries(st, se);
                rebuildLinks();
            }
        });
        m_viewports << v;
    }
    for (Viewport* v : m_viewports)
        v->setPeers(QList<Viewport*>(m_viewports.begin(), m_viewports.end()));

    m_browser = new SeriesBrowser;
    connect(m_browser, &SeriesBrowser::seriesActivated, this, [this](const QString& uid) {
        StudyPtr st;
        SeriesPtr se;
        if (findSeries(uid, st, se) && m_active) {
            m_active->setSeries(st, se);
            rebuildLinks();
        }
    });
    auto* dock = new QDockWidget(QStringLiteral("Estudos e séries"), this);
    m_seriesDock = dock;
    dock->setObjectName(QStringLiteral("seriesDock"));
    m_seriesPanel = new SeriesPanel(m_browser);
    connect(m_seriesPanel, &SeriesPanel::searchFinished, this, [this]() {
        if (m_active)
            m_active->setFocus();
    });
    dock->setWidget(m_seriesPanel);
    dock->setMinimumWidth(130);   // a lista se ajusta à largura (descrição em cima, imagem embaixo)
    addDockWidget(Qt::LeftDockWidgetArea, dock);

    m_measPanel = new MeasurementPanel;
    connect(m_measPanel, &MeasurementPanel::measurementActivated, this, &MainWindow::goToImage);
    m_measPanel->setSuggestionProvider([this](const Measurement& m) { return nameSuggestions(m); });
    connect(m_measPanel, &MeasurementPanel::renameRequested, this, &MainWindow::nameMeasurement);
    m_keyPanel = new KeyImagePanel;
    connect(m_keyPanel, &KeyImagePanel::imageActivated, this, &MainWindow::goToImage);
    // medidas em cima e imagens-chave embaixo, na mesma coluna
    auto* measSplit = new QSplitter(Qt::Vertical);
    measSplit->setObjectName(QStringLiteral("colunaMedidas"));
    measSplit->addWidget(m_measPanel);
    auto* keyBox = new QWidget;
    auto* keyLay = new QVBoxLayout(keyBox);
    keyLay->setContentsMargins(0, 0, 0, 0);
    auto* keyTitle = new QLabel(QStringLiteral("<b>Imagens-chave</b>"));
    keyTitle->setContentsMargins(4, 2, 4, 0);
    keyLay->addWidget(keyTitle);
    keyLay->addWidget(m_keyPanel, 1);
    measSplit->addWidget(keyBox);
    measSplit->setStretchFactor(0, 3);
    measSplit->setStretchFactor(1, 2);
    auto* mdock = new QDockWidget(QStringLiteral("Medidas e imagens-chave"), this);
    m_measDock = mdock;
    mdock->setObjectName(QStringLiteral("measurementDock"));
    mdock->setWidget(measSplit);
    addDockWidget(Qt::RightDockWidgetArea, mdock);

    m_cursorLabel = new QLabel;
    statusBar()->addPermanentWidget(m_cursorLabel);
    m_mouseLabel = new QLabel;
    m_mouseLabel->setToolTip(QStringLiteral("Ferramenta de cada botão do mouse. Clique direito num ícone de ferramenta "
                                            "da barra para colocá-la no botão direito."));
    statusBar()->addPermanentWidget(m_mouseLabel);
    m_serverIndicator = new QLabel;
    statusBar()->addPermanentWidget(m_serverIndicator);
}

void MainWindow::buildActions()
{
    // Barra de montagem (oculta): os botões são criados aqui e distribuídos nas abas por applyToolbarItems()
    auto* tb = new QToolBar(QStringLiteral("Ferramentas"), this);
    tb->hide();
    tb->setObjectName(QStringLiteral("barraMontagem"));
    tb->setToolButtonStyle(appSettings().toolbarText ? Qt::ToolButtonTextUnderIcon : Qt::ToolButtonIconOnly);
    tb->setIconSize(QSize(26, 26));
    tb->setMovable(false);
    m_toolbar = tb;

    // Arquivo
    QMenu* file = menuBar()->addMenu(QStringLiteral("&Arquivo"));
    QAction* aOpen = file->addAction(QStringLiteral("Abrir pasta / CD..."), this, &MainWindow::openFolder);
    aOpen->setShortcut(QKeySequence(QStringLiteral("Ctrl+O")));
    file->addAction(QStringLiteral("Abrir arquivos..."), QKeySequence(QStringLiteral("Ctrl+Shift+O")), this, &MainWindow::openFiles);
    file->addAction(QStringLiteral("Abrir CD/DVD"), this, &MainWindow::openCd)->setObjectName(QStringLiteral("abrir_cd"));
    file->addAction(QStringLiteral("Abrir .zip..."), this, &MainWindow::openZip)->setObjectName(QStringLiteral("abrir_zip"));
    if (!m_secondary) {
        QAction* home = file->addAction(QStringLiteral("Tela inicial"), QKeySequence(QStringLiteral("Alt+Home")), this,
                                        [this]() { showWelcome(!welcomeVisible()); });
        home->setObjectName(QStringLiteral("tela_inicial"));
    }
    QAction* aClose = file->addAction(QStringLiteral("Fechar exame"), QKeySequence(QStringLiteral("Ctrl+W")), this,
                                      [this]() { closeStudy(); });
    aClose->setObjectName(QStringLiteral("fechar_exame"));
    aClose->setToolTip(QStringLiteral("Fecha o exame do quadro ativo sem fechar o programa (a distribuição dos quadros fica gravada)"));
    file->addAction(QStringLiteral("Fechar todos os exames"), QKeySequence(QStringLiteral("Ctrl+Alt+W")), this,
                    &MainWindow::closeAllStudies)->setObjectName(QStringLiteral("fechar_todos"));
    file->addAction(QStringLiteral("Exportar exame anonimizado..."), this, &MainWindow::exportAnonymizedDialog)
        ->setObjectName(QStringLiteral("exportar_anonimizado"));
    file->addSeparator();
    QAction* aDb = file->addAction(QStringLiteral("Banco de exames..."), QKeySequence(QStringLiteral("Ctrl+B")), this,
                                   [this]() { openStudyBrowser(0); });
    file->addAction(QStringLiteral("Importar pasta / CD para o banco..."), QKeySequence(QStringLiteral("Ctrl+I")), this,
                    &MainWindow::importToDatabase);
    QAction* aPacs = file->addAction(QStringLiteral("Consultar PACS..."), QKeySequence(QStringLiteral("Ctrl+Shift+F")),
                                     this, [this]() { openStudyBrowser(1); });
    file->addSeparator();
    file->addAction(QStringLiteral("Exportar imagem..."), QKeySequence(QStringLiteral("Ctrl+E")), this, &MainWindow::exportImage);
    file->addAction(QStringLiteral("Exportar vídeo (cine)..."), QKeySequence(QStringLiteral("Ctrl+Alt+E")), this,
                    &MainWindow::exportVideoDialog)
        ->setObjectName(QStringLiteral("exportar_video"));
    // Ctrl+C: a imagem do quadro ativo vai para a área de transferência do sistema (colar em outros programas) e a
    // medida selecionada, se houver, para a do programa (Ctrl+V)
    file->addAction(QStringLiteral("Copiar imagem do quadro (e a medida selecionada)"), QKeySequence(QStringLiteral("Ctrl+C")), this,
                    &MainWindow::copySelection)
        ->setObjectName(QStringLiteral("copiar"));
    file->addAction(QStringLiteral("Colar medida"), QKeySequence(QStringLiteral("Ctrl+V")), this,
                    [this]() { pasteMeasurement(); })
        ->setObjectName(QStringLiteral("colar_medida"));
    file->addAction(QStringLiteral("Copiar imagem"), this, &MainWindow::copyImage)
        ->setObjectName(QStringLiteral("copiar_imagem"));
    m_keyImageAction = new QAction(icons::get(QStringLiteral("key_image")), QStringLiteral("Marcar imagem-chave"), this);
    m_keyImageAction->setObjectName(QStringLiteral("imagem_chave"));
    m_keyImageAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+K")));
    m_keyImageAction->setIconText(QStringLiteral("Imagem-chave"));
    m_keyImageAction->setToolTip(QStringLiteral("Guarda a imagem do quadro ativo (com medidas) na lista de imagens-chave"));
    connect(m_keyImageAction, &QAction::triggered, this, [this]() { addKeyImage(); });
    file->addAction(m_keyImageAction);
    file->addSeparator();
    QAction* aSettings = file->addAction(QStringLiteral("Configurações..."), QKeySequence(QStringLiteral("Ctrl+,")), this,
                                         &MainWindow::openSettings);
    aSettings->setIcon(icons::get(QStringLiteral("settings")));
    aSettings->setIconText(QStringLiteral("Config."));
    file->addAction(QStringLiteral("Atalhos de teclado..."), this, &MainWindow::openShortcutDialog);
    file->addSeparator();
    file->addAction(QStringLiteral("Sair"), QKeySequence(QStringLiteral("Ctrl+Q")), this, &QWidget::close);
    aOpen->setIcon(icons::get(QStringLiteral("open")));
    aOpen->setIconText(QStringLiteral("Abrir"));
    aDb->setIcon(icons::get(QStringLiteral("database")));
    aDb->setIconText(QStringLiteral("Banco"));
    aPacs->setIcon(icons::get(QStringLiteral("pacs")));
    aPacs->setIconText(QStringLiteral("PACS"));
    tb->addAction(aOpen);
    tb->addAction(aDb);
    tb->addAction(aPacs);
    QAction* afterFiles = tb->addSeparator();

    // Ferramentas (exclusivas)
    QMenu* tools = menuBar()->addMenu(QStringLiteral("&Ferramentas"));
    m_toolGroup = new QActionGroup(this);
    struct ToolDef { Tool t; const char* label; const char* key; const char* icon; const char* id; };
    const ToolDef defs[] = {
        {Tool::WindowLevel, "W/L", "W", "wl", "janela"},       {Tool::Scroll, "Rolar", "R", "scroll", "rolar"},
        {Tool::Pan, "Mover", "P", "pan", "mover"},             {Tool::Zoom, "Zoom", "Z", "zoom", "zoom"},
        {Tool::Length, "Distância", "D", "length", "distancia"}, {Tool::Angle, "Ângulo", "A", "angle", "angulo"},
        {Tool::Cobb, "Cobb", "C", "cobb", "cobb"},             {Tool::Ellipse, "Elipse", "E", "ellipse", "elipse"},
        {Tool::Rectangle, "Retângulo", "B", "rectangle", "retangulo"}, {Tool::Probe, "Sonda", "X", "probe", "sonda"},
        {Tool::Polygon, "Polígono", "Y", "polygon", "poligono"}, {Tool::Polyline, "Polilinha", "U", "polyline", "polilinha"},
        {Tool::Arrow, "Seta", "S", "arrow", "seta"},           {Tool::Bidimensional, "Bidimensional", "Q", "bidim", "bidimensional"},
        {Tool::Magnifier, "Lupa", "L", "magnifier", "lupa"},   {Tool::Crosshair, "Cruz (MPR)", "J", "crosshair", "cruz"},
        {Tool::Vertebra, "Vértebras", "Shift+V", "vertebra", "vertebras"}, {Tool::Text, "Texto", "Shift+T", "text", "texto"},
        {Tool::Freehand, "Mão livre", "Shift+F", "freehand", "mao_livre"},
    };
    for (const ToolDef& d : defs) {
        QAction* a = tools->addAction(toolName(d.t));
        a->setObjectName(QStringLiteral("ferramenta_") + QLatin1String(d.id));
        a->setIconText(QString::fromUtf8(d.label));
        a->setIcon(icons::get(QString::fromLatin1(d.icon)));
        a->setProperty("iconName", QString::fromLatin1(d.icon));
        a->setCheckable(true);
        a->setShortcut(QKeySequence(QString::fromLatin1(d.key)));
        a->setChecked(d.t == m_tool);
        a->setData(int(d.t));
        m_toolGroup->addAction(a);
        const Tool t = d.t;
        connect(a, &QAction::triggered, this, [this, t]() { setTool(t); });
        tb->addAction(a);
        // Clique direito no ícone: ferramenta do botão direito
        if (QWidget* b = tb->widgetForAction(a)) {
            b->setProperty("laudoTool", int(d.t));
            b->installEventFilter(this);
        }
    }
    tools->addSeparator();
    {
        QMenu* vm = tools->addMenu(icons::get(QStringLiteral("vertebra")), QStringLiteral("Contador de vértebras"));
        vm->addAction(QStringLiteral("Opções (1ª vértebra e sentido)..."), this, &MainWindow::editVertebraOptions);
        QAction* undoV = vm->addAction(QStringLiteral("Apagar o último rótulo"), this, [this]() {
            if (m_active && m_active->study()) {
                vertebra::removeLast(m_active->study()->studyUid);
                Viewport::updateAll();
            }
        });
        undoV->setObjectName(QStringLiteral("vertebra_desfazer"));
        QAction* clearV = vm->addAction(QStringLiteral("Apagar os rótulos do exame"), this, [this]() {
            if (m_active && m_active->study()) {
                vertebra::clear(m_active->study()->studyUid);
                Viewport::updateAll();
            }
        });
        clearV->setObjectName(QStringLiteral("vertebra_limpar"));
        QAction* copyV = vm->addAction(QStringLiteral("Copiar a contagem para o laudo"), this, [this]() {
            if (m_active && m_active->study()) {
                const QString text = vertebra::summary(vertebra::forStudy(m_active->study()->studyUid));
                if (!text.isEmpty())
                    QApplication::clipboard()->setText(text);
            }
        });
        copyV->setObjectName(QStringLiteral("vertebra_copiar"));
    }
    {
        QMenu* gm = tools->addMenu(icons::get(QStringLiteral("ruler")), QStringLiteral("Medidas guiadas"));
        gm->setObjectName(QStringLiteral("medidas_guiadas"));
        const struct {
            guided::Kind kind;
            const char* text;
            const char* key;
        } items[] = {{guided::Kind::TaGt, "Distância TA-GT (joelho)...", "Ctrl+Alt+T"},
                     {guided::Kind::Carotid, "Estenose carotídea (NASCET / ECST)...", "Ctrl+Alt+N"},
                     {guided::Kind::RenalStone, "Cálculo renal (tamanho, UH, grupamento calicinal)...", "Ctrl+Alt+J"},
                     {guided::Kind::PleuralEffusion, "Derrame pleural (volume por Hazlinger)...", "Ctrl+Alt+P"},
                     {guided::Kind::Ribs, "Contador de arcos costais...", "Ctrl+Alt+C"},
                     {guided::Kind::VertebralHeight, "Colapso vertebral (% de redução da altura)...", "Ctrl+Alt+V"}};
        for (const auto& it : items) {
            QAction* a = gm->addAction(QString::fromUtf8(it.text), QKeySequence(QString::fromLatin1(it.key)), this,
                                       [this, k = it.kind]() { openGuidedMeasure(k); });
            a->setObjectName(QStringLiteral("guiada_") + guided::shortName(it.kind));
        }
    }
    QAction* aCalc = tools->addAction(QStringLiteral("Calculadoras (Fleischner, Lung-RADS, TI-RADS...)"),
                                      QKeySequence(QStringLiteral("Ctrl+Shift+K")), this, [this]() { openCalculators(); });
    aCalc->setObjectName(QStringLiteral("calculadoras"));
    aCalc->setIcon(icons::get(QStringLiteral("calc")));
    aCalc->setIconText(QStringLiteral("Calculadoras"));
    QAction* aReport = tools->addAction(QStringLiteral("Laudo (modelos, macros, medidas, PDF e Word)..."),
                                        QKeySequence(QStringLiteral("Ctrl+Shift+E")), this, [this]() { openReport(); });
    aReport->setObjectName(QStringLiteral("laudo_acao"));
    aReport->setIcon(icons::get(QStringLiteral("report")));
    aReport->setIconText(QStringLiteral("Laudo"));
    QAction* aRoi = tools->addAction(QStringLiteral("Estatísticas das ROIs (histograma, washout)..."),
                                     QKeySequence(QStringLiteral("Ctrl+Shift+R")), this, &MainWindow::openRoiStats);
    aRoi->setObjectName(QStringLiteral("roi_estatisticas"));
    QAction* aRecist = tools->addAction(QStringLiteral("Acompanhamento de lesões (RECIST 1.1 / mRECIST)..."),
                                        QKeySequence(QStringLiteral("Ctrl+Alt+R")), this, &MainWindow::openRecist);
    aRecist->setObjectName(QStringLiteral("recist_acao"));
    aRecist->setIcon(icons::get(QStringLiteral("recist")));
    aRecist->setIconText(QStringLiteral("RECIST"));
    tools->addSeparator();
    // Ferramentas dos botões direito e do meio
    m_rightTool = Tool(std::clamp(appSettings().rightButtonTool, 0, int(Tool::Text)));
    m_middleTool = Tool(std::clamp(appSettings().middleButtonTool, 0, int(Tool::Text)));
    for (int which = 0; which < 2; ++which) {
        const Qt::MouseButton button = which == 0 ? Qt::RightButton : Qt::MiddleButton;
        QMenu* sub = tools->addMenu(which == 0 ? QStringLiteral("Botão direito do mouse") : QStringLiteral("Botão do meio do mouse"));
        auto* group = new QActionGroup(this);
        (which == 0 ? m_rightGroup : m_middleGroup) = group;
        for (const ToolDef& d : defs) {
            QAction* a = sub->addAction(icons::get(QString::fromLatin1(d.icon)), toolName(d.t));
            a->setObjectName(QString::fromLatin1(which == 0 ? "direito_" : "meio_") + QLatin1String(d.id));
            a->setCheckable(true);
            a->setData(int(d.t));
            a->setChecked(d.t == (which == 0 ? m_rightTool : m_middleTool));
            group->addAction(a);
            const Tool t = d.t;
            connect(a, &QAction::triggered, this, [this, button, t]() { setButtonTool(button, t); });
        }
    }
    // Shift + arrastar e Ctrl + arrastar (botão esquerdo): padrão zoom e mover
    m_shiftTool = Tool(std::clamp(appSettings().shiftDragTool, 0, int(Tool::Text)));
    m_ctrlTool = Tool(std::clamp(appSettings().ctrlDragTool, 0, int(Tool::Text)));
    for (int which = 0; which < 2; ++which) {
        const Qt::KeyboardModifier mod = which == 0 ? Qt::ShiftModifier : Qt::ControlModifier;
        QMenu* sub = tools->addMenu(which == 0 ? QStringLiteral("Shift + arrastar (botão esquerdo)")
                                               : QStringLiteral("Ctrl + arrastar (botão esquerdo)"));
        auto* group = new QActionGroup(this);
        (which == 0 ? m_shiftGroup : m_ctrlGroup) = group;
        for (const ToolDef& d : defs) {
            if (!(d.t == Tool::WindowLevel || d.t == Tool::Pan || d.t == Tool::Zoom || d.t == Tool::Scroll))
                continue;   // só navegação: as teclas também servem enquanto se desenha
            QAction* a = sub->addAction(icons::get(QString::fromLatin1(d.icon)), toolName(d.t));
            a->setObjectName(QString::fromLatin1(which == 0 ? "shift_" : "ctrl_") + QLatin1String(d.id));
            a->setCheckable(true);
            a->setData(int(d.t));
            a->setChecked(d.t == (which == 0 ? m_shiftTool : m_ctrlTool));
            group->addAction(a);
            const Tool t = d.t;
            connect(a, &QAction::triggered, this, [this, mod, t]() { setModifierTool(mod, t); });
        }
    }
    tb->addSeparator();

    // Visualizar
    QMenu* view = menuBar()->addMenu(QStringLiteral("&Visualizar"));
    QMenu* layouts = view->addMenu(QStringLiteral("Layout"));
    auto* layoutBtn = new QToolButton;
    layoutBtn->setText(QStringLiteral("Layout"));
    layoutBtn->setToolTip(QStringLiteral("Layout (número de quadros)"));
    layoutBtn->setIcon(icons::get(QStringLiteral("layout")));
    layoutBtn->setPopupMode(QToolButton::InstantPopup);
    layoutBtn->setMenu(layouts);
    // Grade: passar o mouse e clicar (até 6 × 8)
    auto* picker = new LayoutPicker(kMaxRows, kMaxCols);
    m_layoutPicker = picker;
    auto* pickerAction = new QWidgetAction(layouts);
    pickerAction->setDefaultWidget(picker);
    layouts->addAction(pickerAction);
    connect(picker, &LayoutPicker::picked, this, [this](int r, int c) {
        while (QWidget* popup = QApplication::activePopupWidget())   // fecha o menu (e o submenu)
            popup->close();
        chooseLayout(r, c);
    });
    connect(layouts, &QMenu::aboutToShow, this, [this, picker]() { picker->setCurrent(m_rows, m_cols); });
    layouts->addSeparator();
    const QPair<int, int> grids[] = {{1, 1}, {1, 2}, {2, 1}, {2, 2}, {1, 3}, {2, 3}, {3, 3}, {3, 4}, {4, 4}};
    for (const auto& g : grids) {
        const int r = g.first, c = g.second;
        layouts->addAction(QStringLiteral("%1 × %2").arg(r).arg(c), this, [this, r, c]() { chooseLayout(r, c); });
    }
    layouts->addSeparator();
    QAction* aSaveLayout = layouts->addAction(QStringLiteral("Salvar layout atual como protocolo..."), this, &MainWindow::saveLayoutDialog);
    aSaveLayout->setObjectName(QStringLiteral("salvar_layout"));
    aSaveLayout->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+L")));
    aSaveLayout->setToolTip(QStringLiteral("Guarda a grade e a série de cada quadro com um nome, para abrir outros exames igual"));
    QMenu* savedLayouts = layouts->addMenu(QStringLiteral("Layouts salvos"));
    connect(savedLayouts, &QMenu::aboutToShow, this, [this, savedLayouts]() {
        savedLayouts->clear();
        const auto& list = appSettings().viewProtocols;
        const bool hasStudy = !m_studies.empty();
        for (int i = 0; i < int(list.size()); ++i) {
            const ViewProtocol& p = list[size_t(i)];
            QAction* a = savedLayouts->addAction(QStringLiteral("%1  (%2 × %3)").arg(p.name).arg(p.rows).arg(p.cols));
            a->setEnabled(hasStudy);
            connect(a, &QAction::triggered, this, [this, i]() { applyViewProtocol(i); });
        }
        if (list.empty())
            savedLayouts->addAction(QStringLiteral("Nenhum layout salvo"))->setEnabled(false);
        savedLayouts->addSeparator();
        savedLayouts->addAction(QStringLiteral("Gerenciar layouts salvos..."), this, &MainWindow::editViewProtocols);
    });
    {
        auto* wa = new QWidgetAction(this);   // ação própria: pode sair e voltar à barra (personalizar)
        wa->setDefaultWidget(layoutBtn);
        wa->setObjectName(QStringLiteral("botao_layout"));
        wa->setText(QStringLiteral("Layout (grade de quadros)"));
        wa->setIcon(layoutBtn->icon());
        tb->addAction(wa);
    }

    auto onActive = [this](auto fn) { return [this, fn]() { if (m_active) fn(m_active); }; };
    view->addAction(QStringLiteral("Inverter (I)"), this, onActive([](Viewport* v) { v->toggleInvert(); }));
    // R virou o atalho de Rolar: restaurar passa a Shift+R (o id antigo fica, para não perder a barra personalizada)
    view->addAction(QStringLiteral("Restaurar visualização (Shift+R)"), this, onActive([](Viewport* v) { v->resetView(); v->resetWindow(); }))
        ->setObjectName(QStringLiteral("visualizar_restaurar_visualizacao_r"));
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
    aSync->setToolTip(QStringLiteral("Sincronizar rolagem (Ctrl+L). Entre exames diferentes, alinhe os cortes "
                                     "e religue para fixar o deslocamento."));
    connect(aSync, &QAction::toggled, this, &MainWindow::setSync);
    QAction* aSyncHere = view->addAction(QStringLiteral("Sincronizar a partir dos cortes atuais"), QKeySequence(QStringLiteral("Ctrl+Alt+D")),
                                         this, &MainWindow::syncFromCurrentSlices);
    aSyncHere->setObjectName(QStringLiteral("sincronizar_cortes_atuais"));
    aSyncHere->setToolTip(QStringLiteral("Mantém ao rolar a diferença entre os cortes que está na tela (Ctrl+Alt+D).\n"
                                         "Para acertar um só quadro: Alt + roda do mouse sobre ele."));
    view->addAction(QStringLiteral("Zerar ajuste manual da rolagem"), this, &MainWindow::resetSyncOffsets)
        ->setObjectName(QStringLiteral("zerar_ajuste_rolagem"));
    m_syncAction = aSync;
    m_syncWindowAction = view->addAction(QStringLiteral("Sincronizar janela/nível"));
    m_syncWindowAction->setCheckable(true);
    m_syncWindowAction->setChecked(m_syncWindow);
    m_syncWindowAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+W")));
    connect(m_syncWindowAction, &QAction::toggled, this, &MainWindow::setSyncWindow);
    m_syncZoomAction = view->addAction(QStringLiteral("Sincronizar zoom/posição"));
    m_syncZoomAction->setCheckable(true);
    m_syncZoomAction->setChecked(m_syncZoom);
    m_syncZoomAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+Z")));
    connect(m_syncZoomAction, &QAction::toggled, this, &MainWindow::setSyncZoom);
    QAction* aOverlay = view->addAction(QStringLiteral("Textos sobre a imagem"));
    aOverlay->setCheckable(true);
    aOverlay->setChecked(appSettings().showOverlay);
    aOverlay->setShortcut(QKeySequence(QStringLiteral("O")));
    connect(aOverlay, &QAction::toggled, this, [this](bool on) {
        appSettings().showOverlay = on;
        for (Viewport* v : m_viewports)
            v->update();
    });
    QAction* aName = view->addAction(QStringLiteral("Nome da série nos quadros"));
    aName->setObjectName(QStringLiteral("nome_da_serie"));
    aName->setCheckable(true);
    aName->setChecked(appSettings().showSeriesName);
    connect(aName, &QAction::toggled, this, [](bool on) {
        appSettings().showSeriesName = on;
        appSettings().save();
        for (MainWindow* w : s_windows) {
            if (QAction* a = w->findChild<QAction*>(QStringLiteral("nome_da_serie")))
                a->setChecked(on);
            for (Viewport* v : w->m_viewports)
                v->update();
        }
    });
    QAction* aRank = view->addAction(QStringLiteral("Rótulo ATUAL / ANTERIOR nos quadros"));
    aRank->setObjectName(QStringLiteral("rotulo_atual_anterior"));
    aRank->setCheckable(true);
    aRank->setChecked(appSettings().showStudyRank);
    connect(aRank, &QAction::toggled, this, [](bool on) {
        appSettings().showStudyRank = on;
        appSettings().save();
        for (MainWindow* w : s_windows)
            for (Viewport* v : w->m_viewports)
                v->update();
    });
    // linhas de referência e eixos do MPR (cruz): Shift+X oculta e mostra
    m_refLinesAction = view->addAction(QStringLiteral("Linhas de referência e eixos do MPR"));
    m_refLinesAction->setObjectName(QStringLiteral("linhas_referencia"));
    m_refLinesAction->setCheckable(true);
    m_refLinesAction->setChecked(true);
    m_refLinesAction->setShortcut(QKeySequence(QStringLiteral("Shift+X")));
    connect(m_refLinesAction, &QAction::toggled, this, [this](bool on) {
        for (Viewport* v : m_viewports)
            v->setShowReferenceLines(on);
        statusBar()->showMessage(on ? QStringLiteral("Linhas de referência visíveis")
                                    : QStringLiteral("Linhas de referência ocultas (Shift+X mostra)"), 3000);
    });
    view->addSeparator();
    m_hideAction = view->addAction(QStringLiteral("Ocultar dados do paciente"));
    m_hideAction->setObjectName(QStringLiteral("ocultar_paciente"));
    m_hideAction->setCheckable(true);
    m_hideAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+H")));
    m_hideAction->setIcon(icons::get(QStringLiteral("privacy")));
    m_hideAction->setIconText(QStringLiteral("Ocultar"));
    m_hideAction->setChecked(appSettings().hidePatientData);   // janelas novas seguem o estado atual
    connect(m_hideAction, &QAction::toggled, this, &MainWindow::setHidePatientData);
    QAction* aTags = view->addAction(QStringLiteral("Tags DICOM..."), this, &MainWindow::showTags);
    aTags->setShortcut(QKeySequence(QStringLiteral("T")));
    QAction* aNewWin = view->addAction(QStringLiteral("Nova janela (segunda tela)"), QKeySequence(QStringLiteral("Ctrl+Shift+N")),
                                       this, [this]() { openNewWindow(); });
    aNewWin->setObjectName(QStringLiteral("nova_janela"));
    aNewWin->setIcon(icons::get(QStringLiteral("newwindow")));
    aNewWin->setIconText(QStringLiteral("Janela"));
    aNewWin->setToolTip(QStringLiteral("Abre outra janela do programa com os mesmos exames (para a segunda tela)"));
    QAction* aFull = view->addAction(QStringLiteral("Tela cheia"));
    aFull->setShortcut(QKeySequence(Qt::Key_F11));
    connect(aFull, &QAction::triggered, this, [this]() { isFullScreen() ? showNormal() : showFullScreen(); });
    QAction* aMax = view->addAction(QStringLiteral("Maximizar viewport"));
    aMax->setShortcut(QKeySequence(QStringLiteral("F")));
    connect(aMax, &QAction::triggered, this, [this]() { toggleMaximize(m_active); });
    view->addSeparator();
    m_toggleToolbarAction = view->addAction(QStringLiteral("Mostrar barra de ferramentas"));
    m_toggleToolbarAction->setObjectName(QStringLiteral("mostrar_barra"));
    m_toggleToolbarAction->setCheckable(true);
    m_toggleToolbarAction->setShortcut(QKeySequence(Qt::Key_F8));
    connect(m_toggleToolbarAction, &QAction::triggered, this, [this](bool on) {
        if (m_ribbonHost)
            m_ribbonHost->setVisible(on);
    });
    if (m_seriesDock) {
        m_toggleSeriesAction = m_seriesDock->toggleViewAction();
        m_toggleSeriesAction->setText(QStringLiteral("Mostrar estudos e séries"));
        m_toggleSeriesAction->setObjectName(QStringLiteral("mostrar_series"));
        m_toggleSeriesAction->setShortcut(QKeySequence(Qt::Key_F9));
        view->addAction(m_toggleSeriesAction);
        QAction* aSearch = view->addAction(icons::get(QStringLiteral("search")), QStringLiteral("Pesquisar séries..."),
                                           QKeySequence(QStringLiteral("Ctrl+F")), this, [this]() {
                                               m_seriesDock->show();
                                               m_seriesDock->raise();
                                               m_seriesPanel->focusSearch();
                                           });
        aSearch->setObjectName(QStringLiteral("pesquisar_series"));
    }
    if (m_measDock) {
        m_toggleMeasAction = m_measDock->toggleViewAction();
        m_toggleMeasAction->setText(QStringLiteral("Mostrar medidas e imagens-chave"));
        m_toggleMeasAction->setObjectName(QStringLiteral("mostrar_medidas"));
        m_toggleMeasAction->setShortcut(QKeySequence(QStringLiteral("Shift+F9")));
        view->addAction(m_toggleMeasAction);
    }
    QAction* aCustomize = view->addAction(QStringLiteral("Personalizar barra de ferramentas..."), this,
                                          &MainWindow::customizeToolbar);
    aCustomize->setObjectName(QStringLiteral("personalizar_barra"));
    QAction* aToolbarText = view->addAction(QStringLiteral("Nomes sob os ícones da barra"));
    aToolbarText->setCheckable(true);
    aToolbarText->setChecked(appSettings().toolbarText);
    connect(aToolbarText, &QAction::toggled, this, [this](bool on) {
        appSettings().toolbarText = on;
        appSettings().save();
        for (MainWindow* w : s_windows)
            w->setToolbarTextStyle(on);
    });
    aSync->setIcon(icons::get(QStringLiteral("sync")));
    aSync->setIconText(QStringLiteral("Sinc."));
    aTags->setIcon(icons::get(QStringLiteral("tags")));
    aTags->setIconText(QStringLiteral("Tags"));
    tb->addAction(aSync);
    tb->addAction(aNewWin);
    tb->insertAction(afterFiles, m_hideAction);   // no começo da barra: nunca fica escondido no ">>"
    tb->addAction(aTags);

    // Janela (presets de TC)
    m_windowMenu = menuBar()->addMenu(QStringLiteral("&Janela"));
    rebuildWindowMenu();
    auto* presetBtn = new QToolButton;
    presetBtn->setText(QStringLiteral("Janelas"));
    presetBtn->setToolTip(QStringLiteral("Janelas de TC predefinidas (teclas 1 a 9; 0 = janela do exame)"));
    presetBtn->setIcon(icons::get(QStringLiteral("presets")));
    presetBtn->setPopupMode(QToolButton::InstantPopup);
    presetBtn->setMenu(m_windowMenu);
    {
        auto* wa = new QWidgetAction(this);
        wa->setDefaultWidget(presetBtn);
        wa->setObjectName(QStringLiteral("botao_janelas"));
        wa->setText(QStringLiteral("Janelas de TC predefinidas"));
        wa->setIcon(presetBtn->icon());
        tb->addAction(wa);
    }

    // Protocolos de exibição
    QMenu* proto = menuBar()->addMenu(QStringLiteral("&Protocolos"));
    QAction* aMammo = proto->addAction(QStringLiteral("Mamografia: 4 incidências"), this, [this]() {
        StudyPtr st = m_active ? m_active->study() : nullptr;
        if (!hanging::isMammoStudy(st))
            for (const StudyPtr& s : m_studies)
                if (hanging::isMammoStudy(s)) {
                    st = s;
                    break;
                }
        if (!applyMammoProtocol(st))
            QMessageBox::information(this, QStringLiteral("Mamografia"),
                                     QStringLiteral("Nenhuma mamografia com lateralidade/incidência identificável."));
    });
    aMammo->setShortcut(QKeySequence(QStringLiteral("M")));
    QAction* aCompare = proto->addAction(QStringLiteral("Comparar com exame anterior"), this, [this]() { compareWithPrior(); });
    aCompare->setShortcut(QKeySequence(QStringLiteral("K")));
    QMenu* compareWith = proto->addMenu(QStringLiteral("Comparar com..."));
    compareWith->setObjectName(QStringLiteral("comparar_com"));
    connect(compareWith, &QMenu::aboutToShow, this, [this, compareWith]() {
        compareWith->clear();
        const StudyPtr cur = m_active ? m_active->study() : nullptr;
        for (const PriorEntry& e : priorCandidates()) {
            const QString interval = cur ? hanging::intervalText(e.date, cur->studyDate) : QString();
            QAction* a = compareWith->addAction(QStringLiteral("%1  %2  %3%4%5")
                                                    .arg(dicomutil::formatDate(e.date), e.modalities, e.description,
                                                         interval.isEmpty() ? QString() : QStringLiteral("  (") + interval + QLatin1Char(')'),
                                                         e.open ? QString() : QStringLiteral("  — biblioteca")));
            const QString uid = e.studyUid;
            connect(a, &QAction::triggered, this, [this, uid]() { compareWithPrior(uid); });
        }
        if (compareWith->isEmpty())
            compareWith->addAction(QStringLiteral("Nenhum exame anterior deste paciente"))->setEnabled(false);
    });
    QAction* aAlign = proto->addAction(QStringLiteral("Alinhar o anterior à mão (desliga/religa o vínculo)"), this,
                                       &MainWindow::toggleManualAlign);
    aAlign->setObjectName(QStringLiteral("alinhar_anterior"));
    aAlign->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+K")));
    proto->addSeparator();
    proto->addAction(QStringLiteral("Próxima página"), QKeySequence(QStringLiteral("N")), this,
                     [this]() { showPage(m_pageIndex + 1); });
    proto->addAction(QStringLiteral("Página anterior"), QKeySequence(QStringLiteral("Shift+N")), this,
                     [this]() { showPage(m_pageIndex - 1); });
    proto->addSeparator();
    QAction* aProtoEdit = proto->addAction(QStringLiteral("Protocolos de visualização..."), this,
                                           &MainWindow::editViewProtocols);
    aProtoEdit->setObjectName(QStringLiteral("protocolos_visualizacao"));
    aProtoEdit->setIcon(icons::get(QStringLiteral("layout")));
    QAction* aProtoSave = proto->addAction(QStringLiteral("Salvar a tela como protocolo..."), this,
                                           &MainWindow::saveLayoutDialog);
    aProtoSave->setObjectName(QStringLiteral("salvar_protocolo"));
    aProtoSave->setToolTip(QStringLiteral("Grava o layout, a série de cada quadro, as reconstruções e as janelas para "
                                          "repetir nos exames do mesmo tipo"));
    m_applyProtocolMenu = proto->addMenu(QStringLiteral("Aplicar protocolo ao exame"));
    connect(m_applyProtocolMenu, &QMenu::aboutToShow, this, [this]() {
        m_applyProtocolMenu->clear();
        const auto& list = appSettings().viewProtocols;
        const StudyPtr st = m_active ? m_active->study() : (m_studies.empty() ? nullptr : m_studies.front());
        const int best = st ? protocol::bestFor(list, *st) : -1;
        for (int i = 0; i < int(list.size()); ++i) {
            QAction* a = m_applyProtocolMenu->addAction(list[size_t(i)].name +
                                                        (i == best ? QStringLiteral("  (combina com o exame)") : QString()));
            a->setEnabled(st != nullptr);
            connect(a, &QAction::triggered, this, [this, i]() { applyViewProtocol(i); });
        }
        if (list.empty())
            m_applyProtocolMenu->addAction(QStringLiteral("Nenhum protocolo: crie em Protocolos de visualização"))->setEnabled(false);
    });
    QAction* aProtoAuto = proto->addAction(QStringLiteral("Aplicar automaticamente ao abrir o exame"));
    aProtoAuto->setObjectName(QStringLiteral("protocolo_automatico"));
    aProtoAuto->setCheckable(true);
    aProtoAuto->setChecked(appSettings().autoViewProtocol);
    connect(aProtoAuto, &QAction::toggled, this, [](bool on) {
        appSettings().autoViewProtocol = on;
        appSettings().save();
    });
    tb->addSeparator();
    aMammo->setIcon(icons::get(QStringLiteral("mammo")));
    aMammo->setIconText(QStringLiteral("Mamo"));
    aCompare->setIcon(icons::get(QStringLiteral("prior")));
    aCompare->setIconText(QStringLiteral("Anterior"));
    tb->addAction(aMammo);
    tb->addAction(aCompare);

    // Reconstrução
    QMenu* recon = menuBar()->addMenu(QStringLiteral("&Reconstrução"));
    QAction* aMpr = recon->addAction(QStringLiteral("MPR: axial, coronal e sagital"), QKeySequence(QStringLiteral("Ctrl+M")),
                                     this, &MainWindow::openMpr);
    QAction* aMprOblique = recon->addAction(icons::get(QStringLiteral("orbit")), QStringLiteral("MPR oblíquo em 3 planos"),
                                            QKeySequence(QStringLiteral("Ctrl+Shift+M")), this, &MainWindow::openMpr);
    aMprOblique->setObjectName(QStringLiteral("mpr_obliquo"));
    QAction* aSplit = recon->addAction(QStringLiteral("Separar sequências da série"), QKeySequence(QStringLiteral("Ctrl+F5")),
                                       this, [this]() { separateSequences(); });
    aSplit->setObjectName(QStringLiteral("separar_sequencias"));
    aSplit->setToolTip(QStringLiteral("Difusão com vários b, em fase / fora de fase, Dixon, multieco, dinâmico, localizador "
                                      "em 3 planos: cada sequência vai para um quadro novo, acrescentado ao layout"));
    QMenu* splitBy = recon->addMenu(QStringLiteral("Separar sequências por"));
    connect(splitBy, &QMenu::aboutToShow, this, [this, splitBy]() {
        splitBy->clear();
        const SeriesPtr s = m_active ? m_active->series() : nullptr;
        const QVector<seriessplit::Criterion> list = s ? seriessplit::available(*s) : QVector<seriessplit::Criterion>();
        for (seriessplit::Criterion c : list) {
            const int n = int(seriessplit::split(*s, c).size());
            splitBy->addAction(QStringLiteral("%1 (%2 séries)").arg(seriessplit::criterionName(c)).arg(n), this,
                               [this, c]() { separateSequences(int(c)); });
        }
        if (list.isEmpty())
            splitBy->addAction(QStringLiteral("Nada a separar na série do quadro ativo"))->setEnabled(false);
    });
    aMprOblique->setToolTip(QStringLiteral("Axial, coronal e sagital com a cruz: arraste uma linha colorida para girar "
                                           "os outros dois planos em torno da cruz (oblíquo duplo repetindo em outro plano)"));
    aMpr->setIconText(QStringLiteral("MPR"));
    recon->addSeparator();
    // Planos do quadro ativo sem abrir o MPR (atalhos personalizáveis)
    m_planeGroup = new QActionGroup(this);
    {
        struct PlaneDef { const char* label; const char* id; const char* key; const char* icon; mpr::Plane plane; };
        const PlaneDef planes[] = {
            {"Plano original (aquisição)", "plano_original", "Shift+O", "plane_original", mpr::Plane::Original},
            {"Plano axial", "plano_axial", "Shift+A", "plane_axial", mpr::Plane::Axial},
            {"Plano coronal", "plano_coronal", "Shift+C", "plane_coronal", mpr::Plane::Coronal},
            {"Plano sagital", "plano_sagital", "Shift+S", "plane_sagittal", mpr::Plane::Sagittal}};
        for (const PlaneDef& d : planes) {
            QAction* a = recon->addAction(QString::fromUtf8(d.label));
            a->setObjectName(QString::fromLatin1(d.id));
            a->setShortcut(QKeySequence(QString::fromLatin1(d.key)));
            a->setIcon(icons::get(QString::fromLatin1(d.icon)));
            a->setCheckable(true);
            a->setData(int(d.plane));
            m_planeGroup->addAction(a);
            const int plane = int(d.plane);
            connect(a, &QAction::triggered, this, [this, plane]() { setReconPlane(plane); });
        }
        // Pivotar (swivel): o clique fixa um ponto e arrastar gira o plano do quadro em torno dele
        m_obliqueAction = recon->addAction(QStringLiteral("Pivotar plano (clique no ponto fixo e arraste)"));
        m_obliqueAction->setObjectName(QStringLiteral("plano_obliquo"));
        m_obliqueAction->setShortcut(QKeySequence(QStringLiteral("Shift+B")));
        m_obliqueAction->setIcon(icons::get(QStringLiteral("swivel")));
        m_obliqueAction->setIconText(QStringLiteral("Pivotar"));
        m_obliqueAction->setCheckable(true);
        connect(m_obliqueAction, &QAction::toggled, this, &MainWindow::setObliqueToolArmed);
        m_swivelTimer = new QTimer(this);
        m_swivelTimer->setInterval(40);   // até ~25 reconstruções por segundo durante o arraste
        connect(m_swivelTimer, &QTimer::timeout, this, [this]() {
            flushSwivel();
            if (!m_swivelView)
                m_swivelTimer->stop();
        });
    }
    recon->addSeparator();
    struct ModeDef { const char* label; int mode; const char* key; };
    const ModeDef modes[] = {{"Corte fino (MPR)", 0, "Alt+1"}, {"MIP (máxima intensidade)", 1, "Alt+2"},
                             {"MinIP (mínima intensidade)", 2, "Alt+3"}, {"Média (espessura)", 3, "Alt+4"}};
    for (const ModeDef& d : modes) {
        const int mode = d.mode;
        recon->addAction(QString::fromUtf8(d.label), QKeySequence(QString::fromLatin1(d.key)), this, [this, mode]() {
            // 0 = fino; 1 MIP, 2 MinIP, 3 média: espessura atual ou 10 mm
            mpr::Spec spec;
            const bool isMpr = m_active && mpr::parseSeries(m_active->series(), &spec);
            const double cur = isMpr ? spec.thickness : 0;
            if (mode == 0)
                setSlab(int(mpr::Mode::Average), 0);
            else
                setSlab(mode == 1 ? int(mpr::Mode::Mip) : mode == 2 ? int(mpr::Mode::MinIp) : int(mpr::Mode::Average),
                        cur > 0 ? cur : 10);
        });
    }
    QAction* a3d = recon->addAction(QStringLiteral("Volume 3D"), QKeySequence(QStringLiteral("Ctrl+R")), this,
                                    &MainWindow::open3D);
    a3d->setIconText(QStringLiteral("3D"));
    QAction* aCpr = recon->addAction(QStringLiteral("MPR curvo pelo trajeto (polígono aberto)"),
                                     QKeySequence(QStringLiteral("Ctrl+Shift+U")), this, [this]() { openCurvedMpr(); });
    aCpr->setObjectName(QStringLiteral("mpr_curvo"));
    aCpr->setIcon(icons::get(QStringLiteral("polyline")));
    recon->addSeparator();
    recon->addAction(QStringLiteral("Mapa ADC (difusão)"), QKeySequence(QStringLiteral("Ctrl+Shift+A")), this,
                     &MainWindow::openAdc);
    recon->addAction(QStringLiteral("Curva de realce da ROI (dinâmico)"), QKeySequence(QStringLiteral("Ctrl+Shift+C")), this,
                     &MainWindow::showEnhancementCurve);
    recon->addAction(QStringLiteral("Subtração automática (dinâmico)"), QKeySequence(QStringLiteral("Ctrl+Shift+S")), this,
                     &MainWindow::openSubtraction);
    recon->addAction(QStringLiteral("Subtração manual com correção de movimento..."), QKeySequence(QStringLiteral("Ctrl+Alt+S")),
                     this, &MainWindow::openManualSubtraction)
        ->setObjectName(QStringLiteral("subtracao_manual"));
    recon->addAction(QStringLiteral("Mapas coloridos do dinâmico (pico, wash-in, washout, tipo)"),
                     QKeySequence(QStringLiteral("Ctrl+Shift+D")), this, &MainWindow::openDceMaps);
    recon->addSeparator();
    QAction* aLiver = recon->addAction(QStringLiteral("Volumetria de órgãos: fígado, baço, rins (TC)"), QKeySequence(QStringLiteral("Ctrl+Shift+V")),
                                       this, &MainWindow::openLiverVolumetry);
    aLiver->setObjectName(QStringLiteral("volumetria_hepatica"));
    aLiver->setIcon(icons::get(QStringLiteral("liver")));
    QAction* aHead = recon->addAction(QStringLiteral("Alinhar TC de crânio (automático: plano médio e CA-CP)"),
                                      QKeySequence(QStringLiteral("Ctrl+Alt+A")), this, &MainWindow::alignHeadCt);
    aHead->setObjectName(QStringLiteral("alinhar_cranio"));
    aHead->setIcon(icons::get(QStringLiteral("headalign")));
    aHead->setIconText(QStringLiteral("Alinhar"));
    m_lesionAction = recon->addAction(QStringLiteral("Medir lesão (automático: volume e diâmetros)"));
    m_lesionAction->setObjectName(QStringLiteral("lesao_automatica"));
    m_lesionAction->setShortcut(QKeySequence(QStringLiteral("Shift+L")));
    m_lesionAction->setCheckable(true);
    m_lesionAction->setIcon(icons::get(QStringLiteral("lesion")));
    m_lesionAction->setIconText(QStringLiteral("Lesão"));
    connect(m_lesionAction, &QAction::toggled, this, &MainWindow::setLesionToolArmed);
    QAction* aLesionAdjust = recon->addAction(QStringLiteral("Ajustar medida da lesão..."), this,
                                              &MainWindow::openLesionAdjust);
    aLesionAdjust->setObjectName(QStringLiteral("ajustar_lesao"));
    aLesionAdjust->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+L")));
    recon->addSeparator();
    recon->addAction(QStringLiteral("Aumentar espessura"), QKeySequence(QStringLiteral("]")), this,
                     [this]() { stepSlabThickness(+1); });
    recon->addAction(QStringLiteral("Diminuir espessura"), QKeySequence(QStringLiteral("[")), this,
                     [this]() { stepSlabThickness(-1); });
    recon->addSeparator();
    recon->addAction(QStringLiteral("Cruz: navegar entre os planos (J; arrastar uma linha colorida gira)"), this,
                     [this]() { setTool(Tool::Crosshair); });
    recon->addAction(QStringLiteral("Restaurar planos (axial, coronal, sagital)"), QKeySequence(QStringLiteral("Alt+0")),
                     this, &MainWindow::resetMprPlanes);
    aMpr->setIcon(icons::get(QStringLiteral("mpr")));
    a3d->setIcon(icons::get(QStringLiteral("volume3d")));
    tb->addAction(aMpr);

    // Botão de reconstrução: plano, modo e espessura do quadro ativo
    m_reconMenu = new QMenu(QStringLiteral("Reconstrução do quadro"), this);
    auto* reconBtn = new QToolButton;
    reconBtn->setText(QStringLiteral("Recon."));
    reconBtn->setToolTip(QStringLiteral("Reconstrução do quadro ativo: plano (axial, coronal, sagital), "
                                        "modo (fino, média, MIP, MinIP) e espessura"));
    reconBtn->setIcon(icons::get(QStringLiteral("slab")));
    reconBtn->setPopupMode(QToolButton::InstantPopup);
    reconBtn->setMenu(m_reconMenu);
    connect(m_reconMenu, &QMenu::aboutToShow, this, &MainWindow::updateReconMenu);
    {
        m_reconMenu->addSection(QStringLiteral("Plano"));
        auto* g = new QActionGroup(m_reconMenu);
        const std::pair<const char*, mpr::Plane> planes[] = {{"Original (aquisição)", mpr::Plane::Original},
                                                             {"Axial", mpr::Plane::Axial},
                                                             {"Coronal", mpr::Plane::Coronal},
                                                             {"Sagital", mpr::Plane::Sagittal}};
        for (const auto& pl : planes) {
            QAction* a = m_reconMenu->addAction(QString::fromUtf8(pl.first));
            a->setCheckable(true);
            a->setData(QStringLiteral("plane:%1").arg(int(pl.second)));
            g->addAction(a);
            const int plane = int(pl.second);
            connect(a, &QAction::triggered, this, [this, plane]() { setReconPlane(plane); });
        }
        m_reconMenu->addSection(QStringLiteral("Modo"));
        auto* gm = new QActionGroup(m_reconMenu);
        const std::pair<const char*, int> modes[] = {{"Corte fino", -1},
                                                     {"Média (average)", int(mpr::Mode::Average)},
                                                     {"MIP (máxima intensidade)", int(mpr::Mode::Mip)},
                                                     {"MinIP (mínima intensidade)", int(mpr::Mode::MinIp)}};
        for (const auto& md : modes) {
            QAction* a = m_reconMenu->addAction(QString::fromUtf8(md.first));
            a->setCheckable(true);
            a->setData(QStringLiteral("mode:%1").arg(md.second));
            gm->addAction(a);
            const int mode = md.second;
            connect(a, &QAction::triggered, this, [this, mode]() { setReconMode(mode); });
        }
        m_reconMenu->addSection(QStringLiteral("Espessura"));
        auto* gt = new QActionGroup(m_reconMenu);
        for (double t : kSlabSteps) {
            if (t <= 0)
                continue;
            QAction* a = m_reconMenu->addAction(QStringLiteral("%1 mm").arg(t));
            a->setCheckable(true);
            a->setData(QStringLiteral("thick:%1").arg(t));
            gt->addAction(a);
            connect(a, &QAction::triggered, this, [this, t]() { setReconThickness(t); });
        }
        QAction* other = m_reconMenu->addAction(QStringLiteral("Outra espessura..."));
        other->setCheckable(true);
        other->setData(QStringLiteral("thick:other"));
        gt->addAction(other);
        connect(other, &QAction::triggered, this, [this]() {
            mpr::Spec spec;
            const double cur = m_active && mpr::parseSeries(m_active->series(), &spec) ? spec.thickness : 10;
            bool ok = false;
            const double t = QInputDialog::getDouble(this, QStringLiteral("Espessura"), QStringLiteral("Espessura (mm):"),
                                                     cur > 0 ? cur : 10, 0.5, 200, 1, &ok);
            if (ok)
                setReconThickness(t);
        });
    }
    // (o menu completo continua em reconMenu(); na barra, os botões ficam na linha "Reconstrução")
    reconBtn->hide();
    tb->addAction(a3d);
    tb->addAction(aLiver);
    tb->addAction(m_lesionAction);
    tb->addAction(m_keyImageAction);
    tb->addSeparator();
    tb->addAction(aSettings);

    // Segunda linha: reconstrução do quadro ativo distribuída em botões (plano, modo, espessura)
    m_reconBar = new QToolBar(QStringLiteral("Reconstrução"), this);
    m_reconBar->setObjectName(QStringLiteral("reconToolbar"));
    m_reconBar->setMovable(false);
    m_reconBar->setIconSize(QSize(22, 22));
    m_reconBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    {
        auto* title = new QLabel(QStringLiteral(" Plano: "));
        title->setStyleSheet(QStringLiteral("color: #aaa"));
        m_reconBar->addWidget(title);
        const char* shortNames[] = {"Original", "Axial", "Coronal", "Sagital"};
        int i = 0;
        for (QAction* a : m_planeGroup->actions()) {
            a->setIconText(QString::fromLatin1(shortNames[i++]));
            m_reconBar->addAction(a);
        }
        m_reconBar->addAction(m_obliqueAction);
        m_reconBar->addSeparator();
        m_reconBar->addSeparator();
        m_modeGroup = new QActionGroup(this);
        const std::pair<const char*, int> modes[] = {{"Fino", -1}, {"Média", int(mpr::Mode::Average)},
                                                     {"MIP", int(mpr::Mode::Mip)}, {"MinIP", int(mpr::Mode::MinIp)}};
        const char* tips[] = {"Corte fino (sem espessura)", "Média (average) na espessura escolhida",
                              "MIP: máxima intensidade (vasos, nódulos)", "MinIP: mínima intensidade (vias aéreas)"};
        for (int i = 0; i < 4; ++i) {
            QAction* a = m_reconBar->addAction(QString::fromUtf8(modes[i].first));
            a->setObjectName(QStringLiteral("modo_recon_%1").arg(i));
            a->setToolTip(QString::fromUtf8(tips[i]));
            a->setCheckable(true);
            a->setData(modes[i].second);
            m_modeGroup->addAction(a);
            const int mode = modes[i].second;
            connect(a, &QAction::triggered, this, [this, mode]() { setReconMode(mode); });
            if (QWidget* w = m_reconBar->widgetForAction(a))
                static_cast<QToolButton*>(w)->setToolButtonStyle(Qt::ToolButtonTextOnly);
        }
        m_reconBar->addSeparator();
        m_reconBar->addWidget(new QLabel(QStringLiteral(" Espessura ")));
        m_thickSlider = new QSlider(Qt::Horizontal);
        m_thickSlider->setObjectName(QStringLiteral("espessuraSlider"));
        m_thickSlider->setRange(0, 60);
        m_thickSlider->setFixedWidth(130);
        m_thickSlider->setToolTip(QStringLiteral("Espessura da reconstrução (0 = corte fino). Solte para aplicar."));
        m_reconBar->addWidget(m_thickSlider);
        m_thickSpin = new SlabSpinBox;
        m_thickSpin->setObjectName(QStringLiteral("espessura"));
        m_reconBar->addWidget(m_thickSpin);
        connect(m_thickSlider, &QSlider::valueChanged, this, [this](int v) {
            if (m_updatingRecon)
                return;
            const QSignalBlocker b(m_thickSpin);
            m_thickSpin->setValue(v);
            if (!m_thickSlider->isSliderDown())
                setReconThickness(v);
        });
        connect(m_thickSlider, &QSlider::sliderReleased, this, [this]() { setReconThickness(m_thickSlider->value()); });
        connect(m_thickSpin, &QDoubleSpinBox::valueChanged, this, [this](double v) {
            if (m_updatingRecon)
                return;
            {
                const QSignalBlocker b(m_thickSlider);
                m_thickSlider->setValue(int(std::lround(std::min(60.0, v))));
            }
            setReconThickness(v);
        });
    }
    connect(this, &MainWindow::mprReady, this, [this]() { updateReconControls(); });

    // Botões com menu acompanham o estilo da barra (só ícone ou ícone com nome)
    for (QToolButton* b : {layoutBtn, presetBtn, reconBtn}) {
        b->setToolButtonStyle(tb->toolButtonStyle());
        b->setIconSize(tb->iconSize());
    }

    QMenu* help = menuBar()->addMenu(QStringLiteral("Aj&uda"));
    help->addAction(QStringLiteral("Atalhos e mouse"), QKeySequence(Qt::Key_F1), this, &MainWindow::showShortcuts);
    help->addSeparator();
    QAction* aLicense = help->addAction(QStringLiteral("Licença e aviso de uso..."), this, [this]() {
        LicenseDialog dlg(LicenseDialog::Mode::Manage, this);
        dlg.exec();
    });
    aLicense->setObjectName(QStringLiteral("licenca"));
    QAction* aUpdate = help->addAction(QStringLiteral("Procurar atualizações..."), this, [this]() { checkForUpdates(true); });
    aUpdate->setObjectName(QStringLiteral("procurar_atualizacoes"));
    aUpdate->setIcon(icons::get(QStringLiteral("update")));
    aUpdate->setIconText(QStringLiteral("Atualizar"));
    QAction* aAbout = help->addAction(QStringLiteral("Sobre o Natila Dicom Viewer..."), this, &MainWindow::showAbout);
    aAbout->setObjectName(QStringLiteral("sobre"));
    aAbout->setMenuRole(QAction::AboutRole);

    // Botão com o menu das medidas guiadas (para a aba Análise)
    if (auto* gm = findChild<QMenu*>(QStringLiteral("medidas_guiadas"))) {
        auto* btn = new QToolButton;
        btn->setText(QStringLiteral("Guiadas"));
        btn->setToolTip(QStringLiteral("Medidas guiadas: TA-GT, NASCET/ECST, cálculo renal, derrame pleural, arcos costais, colapso vertebral"));
        btn->setIcon(icons::get(QStringLiteral("ruler")));
        btn->setPopupMode(QToolButton::InstantPopup);
        btn->setMenu(gm);
        auto* wa = new QWidgetAction(this);
        wa->setDefaultWidget(btn);
        wa->setObjectName(QStringLiteral("botao_medidas_guiadas"));
        wa->setText(QStringLiteral("Medidas guiadas (menu)"));
        wa->setIcon(btn->icon());
        m_menuButtons << btn;
        m_extraBarActions << wa;
    }
    // Plano, modo e espessura da reconstrução num item só (a aba Reconstrução)
    {
        auto* wa = new QWidgetAction(this);
        wa->setDefaultWidget(m_reconBar);
        wa->setObjectName(QStringLiteral("controles_reconstrucao"));
        wa->setText(QStringLiteral("Reconstrução do quadro: plano, fino/média/MIP/MinIP e espessura"));
        wa->setIcon(icons::get(QStringLiteral("mpr")));
        m_extraBarActions << wa;
    }
    for (QToolButton* b : {layoutBtn, presetBtn, reconBtn})
        m_menuButtons << b;

    collectCommands();
    applyShortcuts();
    // Ícones (e nomes curtos para a barra) dos comandos de menu que não tinham
    {
        struct IconDef {
            const char* id;
            const char* icon;
            const char* shortText;
        };
        static const IconDef defs[] = {
            {"arquivo_abrir_arquivos", "file", "Arquivos"}, {"abrir_cd", "cd", "CD/DVD"}, {"abrir_zip", "zip", ".zip"},
            {"tela_inicial", "home", "Início"}, {"fechar_exame", "close_study", "Fechar"}, {"fechar_todos", "close_all", "Fechar todos"},
            {"exportar_anonimizado", "anonymize", "Anonimizar"}, {"arquivo_importar_pasta_cd_para_o_banco", "import", "Importar"},
            {"arquivo_exportar_imagem", "export_image", "Exportar"}, {"exportar_video", "video", "Vídeo"},
            {"copiar", "copy", "Copiar"}, {"copiar_imagem", "copy", "Copiar imagem"}, {"colar_medida", "paste", "Colar"}, {"arquivo_atalhos_de_teclado", "keyboard", "Atalhos"},
            {"arquivo_sair", "exit", "Sair"},
            {"ferramentas_contador_de_vertebras_opcoes_1_vertebra_e_sentido", "options", "Opções"},
            {"vertebra_desfazer", "undo", "Desfazer"}, {"vertebra_limpar", "trash", "Apagar"}, {"vertebra_copiar", "copy", "Copiar"},
            {"guiada_tagt", "knee", "TA-GT"}, {"guiada_nascet", "carotid", "NASCET"}, {"guiada_calculo_renal", "kidney", "Cálculo"},
            {"guiada_derrame_pleural", "pleural", "Derrame"}, {"guiada_costelas", "ribs", "Costelas"},
            {"guiada_colapso_vertebral", "vertebral_collapse", "Colapso"},
            {"roi_estatisticas", "histogram", "ROIs"}, {"visualizar_layout", "layout", "Layout"}, {"salvar_layout", "save", "Salvar"},
            {"visualizar_inverter_i", "invert", "Inverter"}, {"visualizar_restaurar_visualizacao_r", "reset_view", "Restaurar"},
            {"visualizar_girar_90_horario", "rotate_cw", "Girar ↻"}, {"visualizar_girar_90_anti_horario", "rotate_ccw", "Girar ↺"},
            {"visualizar_espelhar_horizontal_h", "flip_h", "Espelhar H"}, {"visualizar_espelhar_vertical_v", "flip_v", "Espelhar V"},
            {"visualizar_cine_play_pausa_espaco", "cine", "Cine"}, {"visualizar_sincronizar_janela_nivel", "sync_wl", "Sinc. J/N"},
            {"sincronizar_cortes_atuais", "sync_here", "Sinc. cortes"}, {"zerar_ajuste_rolagem", "sync_reset", "Zerar sinc."},
            {"visualizar_sincronizar_zoom_posicao", "sync_zoom", "Sinc. zoom"}, {"visualizar_textos_sobre_a_imagem", "overlay_text", "Textos"},
            {"rotulo_atual_anterior", "study_rank", "Atual/Ant."},
            {"nome_da_serie", "series_name", "Nome série"},
            {"linhas_referencia", "ref_lines", "Linhas"}, {"visualizar_tela_cheia", "fullscreen", "Tela cheia"},
            {"visualizar_maximizar_viewport", "maximize", "Maximizar"}, {"mostrar_barra", "panel_top", "Barra"},
            {"pesquisar_series", "search", "Pesquisar"},
            {"mostrar_series", "panel_left", "Séries"}, {"mostrar_medidas", "panel_right", "Medidas"},
            {"personalizar_barra", "customize", "Personalizar"}, {"visualizar_nomes_sob_os_icones_da_barra", "text_under", "Nomes"},
            {"alinhar_anterior", "link_prior", "Alinhar"}, {"protocolos_proxima_pagina", "page_next", "Próxima"},
            {"protocolos_pagina_anterior", "page_prev", "Anterior"}, {"salvar_protocolo", "save", "Salvar"},
            {"protocolo_automatico", "auto_protocol", "Automático"}, {"separar_sequencias", "split", "Separar"},
            {"reconstrucao_corte_fino_mpr", "slab_thin", "Fino"}, {"reconstrucao_mip_maxima_intensidade", "slab_mip", "MIP"},
            {"reconstrucao_minip_minima_intensidade", "slab_minip", "MinIP"}, {"reconstrucao_media_espessura", "slab_avg", "Média"},
            {"reconstrucao_mapa_adc_difusao", "adc", "ADC"}, {"reconstrucao_curva_de_realce_da_roi_dinamico", "enhancement", "Curva"},
            {"reconstrucao_subtracao_automatica_dinamico", "subtraction", "Subtração"},
            {"subtracao_manual", "subtraction_manual", "Sub. manual"},
            {"reconstrucao_mapas_coloridos_do_dinamico_pico_wash_in_washout_tipo", "color_map", "Mapas"},
            {"ajustar_lesao", "adjust", "Ajustar"}, {"reconstrucao_aumentar_espessura", "slab_plus", "Espessura +"},
            {"reconstrucao_diminuir_espessura", "slab_minus", "Espessura −"},
            {"reconstrucao_cruz_navegar_entre_os_planos_j_arrastar_uma_linha_colorida_gira", "crosshair", "Cruz"},
            {"reconstrucao_restaurar_planos_axial_coronal_sagital", "reset_planes", "Planos"},
            {"ajuda_atalhos_e_mouse", "keyboard", "Atalhos"}, {"licenca", "license", "Licença"}, {"sobre", "info", "Sobre"},
        };
        for (const IconDef& d : defs)
            if (QAction* a = commandAction(QString::fromLatin1(d.id))) {
                if (a->icon().isNull())
                    a->setIcon(icons::get(QString::fromLatin1(d.icon)));
                a->setIconText(QString::fromUtf8(d.shortText));
            }
        // layouts: grade desenhada (visualizar_layout_2_3 → grid_2x3)
        for (const Command& c : m_commands)
            if (c.id.startsWith(QLatin1String("visualizar_layout_")) && c.action->icon().isNull()) {
                const QStringList rc = c.id.mid(18).split(QLatin1Char('_'));
                if (rc.size() == 2)
                    c.action->setIcon(icons::get(QStringLiteral("grid_%1x%2").arg(rc[0], rc[1])));
            }
        // estes ids nascem do texto do menu: fixos, para a barra personalizada não perder o botão se o texto mudar
        for (const Command& c : m_commands)
            if (c.action->objectName().isEmpty())
                c.action->setObjectName(c.id);
    }
    for (QAction* a : tb->actions())
        if (!a->isSeparator())
            m_defaultActions << a;
    m_defaultActions << m_extraBarActions;
    // Abas padrão, pelos grupos da barra antiga
    {
        auto id = [this](const char* name) {
            QAction* a = findChild<QAction*>(QString::fromLatin1(name));
            return a ? toolbarId(a) : QString();
        };
        auto idOf = [this](QAction* a) { return a ? toolbarId(a) : QString(); };
        QStringList d;
        d << QStringLiteral("#Início") << idOf(aOpen) << idOf(aDb) << idOf(aPacs) << idOf(m_hideAction) << id("fechar_exame")
          << id("botao_layout") << idOf(aNewWin) << QStringLiteral("ferramenta_janela") << id("botao_janelas")
          << QStringLiteral("ferramenta_rolar") << QStringLiteral("ferramenta_mover") << QStringLiteral("ferramenta_zoom")
          << id("visualizar_girar_90_horario") << id("visualizar_girar_90_anti_horario") << id("visualizar_espelhar_horizontal_h")
          << id("visualizar_espelhar_vertical_v") << id("visualizar_restaurar_visualizacao_r")
          << id("visualizar_sincronizar_janela_nivel") << idOf(aSync) << id("visualizar_sincronizar_zoom_posicao") << idOf(aSettings);
        d << QStringLiteral("#Medidas");
        for (const char* t : {"distancia", "angulo", "cobb", "elipse", "retangulo", "poligono", "polilinha", "seta", "lupa", "cruz",
                              "vertebras", "texto", "mao_livre"})
            d << QStringLiteral("ferramenta_") + QLatin1String(t);
        d << idOf(aTags);
        d << QStringLiteral("#Avançadas") << idOf(aCompare) << idOf(aMpr) << idOf(a3d) << idOf(aLiver) << idOf(m_lesionAction)
          << idOf(m_keyImageAction);
        d << QStringLiteral("#Reconstrução") << QStringLiteral("controles_reconstrucao");
        d.removeAll(QString());
        m_defaultToolbar = d;
    }
    // atalhos dos botões funcionam mesmo com a aba escondida ou a barra oculta
    for (QAction* a : m_defaultActions)
        if (!qobject_cast<QWidgetAction*>(a))
            addAction(a);
    for (QAction* a : m_planeGroup->actions())
        addAction(a);
    addAction(m_obliqueAction);
    for (QAction* a : tb->actions())
        tb->removeAction(a);

    // Barra em abas: uma barra de ferramentas da janela com as abas dentro
    m_ribbonHost = addToolBar(QStringLiteral("Barra de ferramentas"));
    m_ribbonHost->setObjectName(QStringLiteral("barraAbas"));
    m_ribbonHost->setMovable(false);
    m_ribbonHost->setFloatable(false);
    m_ribbon = new QTabWidget;
    m_ribbon->setObjectName(QStringLiteral("abasBarra"));
    m_ribbon->setDocumentMode(true);
    m_ribbon->setUsesScrollButtons(true);
    m_ribbon->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_ribbonHost->addWidget(m_ribbon);
    m_ribbon->tabBar()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_ribbon->tabBar(), &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        QMenu menu;
        menu.addAction(QStringLiteral("Personalizar barra e abas..."), this, &MainWindow::customizeToolbar);
        menu.addAction(m_toggleToolbarAction);
        menu.exec(m_ribbon->tabBar()->mapToGlobal(pos));
    });
    connect(m_ribbon, &QTabWidget::currentChanged, this, [this](int i) {
        if (!m_applyingToolbar && i >= 0)
            QSettings().setValue(QStringLiteral("abaBarra"), m_ribbon->tabText(i));
    });
    m_toggleToolbarAction->setChecked(true);
    connect(m_ribbonHost, &QToolBar::visibilityChanged, m_toggleToolbarAction, &QAction::setChecked);
    applyToolbarItems(appSettings().toolbarItems);
    {
        const QString tab = QSettings().value(QStringLiteral("abaBarra")).toString();
        for (int i = 0; i < m_ribbon->count(); ++i)
            if (m_ribbon->tabText(i) == tab)
                m_ribbon->setCurrentIndex(i);
    }
    for (Viewport* v : m_viewports) {
        v->setButtonTool(Qt::RightButton, m_rightTool);
        v->setButtonTool(Qt::MiddleButton, m_middleTool);
        v->setModifierTool(Qt::ShiftModifier, m_shiftTool);
        v->setModifierTool(Qt::ControlModifier, m_ctrlTool);
    }
    updateMouseIndicator();
}

// ---------------------------------------------------------------- atalhos personalizáveis

namespace {
QString cleanLabel(QString t)
{
    t.remove(QLatin1Char('&'));
    if (t.endsWith(QLatin1String("...")))
        t.chop(3);
    return t.trimmed();
}

// Chave estável para as configurações: só letras e números sem acento
QString commandId(const QString& group, const QString& label)
{
    const QString src = (cleanLabel(group) + QLatin1Char('_') + label).normalized(QString::NormalizationForm_D);
    QString out;
    for (const QChar c : src) {
        if (c.isLetterOrNumber() && c.unicode() < 128)
            out += c.toLower();
        else if (!c.isMark() && !out.endsWith(QLatin1Char('_')))
            out += QLatin1Char('_');
    }
    while (out.endsWith(QLatin1Char('_')))
        out.chop(1);
    return out;
}
} // namespace

QString MainWindow::toolbarId(QAction* a) const
{
    if (!a->objectName().isEmpty())
        return a->objectName();
    for (const Command& c : m_commands)
        if (c.action == a)
            return c.id;
    return QStringLiteral("acao_") + cleanLabel(a->text()).toLower().replace(QLatin1Char(' '), QLatin1Char('_'));
}

std::vector<ToolbarItem> MainWindow::toolbarCatalog() const
{
    std::vector<ToolbarItem> out;
    QSet<QString> seen;
    auto add = [&](QAction* a, const QString& label) {
        const QString id = toolbarId(a);
        if (id.isEmpty() || seen.contains(id))
            return;
        seen.insert(id);
        out.push_back({id, label, a->icon()});
    };
    // primeiro o que está na barra padrão, depois todos os comandos dos menus
    for (QAction* a : m_defaultActions)
        add(a, cleanLabel(a->text()));
    for (const Command& c : m_commands)
        add(c.action, c.group + QStringLiteral(" › ") + c.tip);
    return out;
}

QAction* MainWindow::toolbarAction(const QString& id) const
{
    for (QAction* a : m_defaultActions)
        if (toolbarId(a) == id)
            return a;
    for (const Command& c : m_commands)
        if (c.id == id)
            return c.action;
    return nullptr;
}

QStringList MainWindow::toolbarItems() const
{
    QStringList out;
    for (int i = 0; i < m_ribbon->count(); ++i) {
        out << QLatin1Char('#') + m_ribbon->tabText(i);
        if (auto* bar = qobject_cast<QToolBar*>(m_ribbon->widget(i)))
            for (QAction* a : bar->actions())
                out << (a->isSeparator() ? QStringLiteral("|") : toolbarId(a));
    }
    return out;
}

QToolBar* MainWindow::toolbarPage(const QString& tab) const
{
    for (int i = 0; i < m_ribbon->count(); ++i)
        if (m_ribbon->tabText(i) == tab)
            return qobject_cast<QToolBar*>(m_ribbon->widget(i));
    return nullptr;
}

QToolBar* MainWindow::toolbarFor(QAction* action) const
{
    for (int i = 0; i < m_ribbon->count(); ++i)
        if (auto* bar = qobject_cast<QToolBar*>(m_ribbon->widget(i)))
            if (bar->actions().contains(action))
                return bar;
    return nullptr;
}

bool MainWindow::showToolbarTab(const QString& tab)
{
    for (int i = 0; i < m_ribbon->count(); ++i)
        if (m_ribbon->tabText(i) == tab) {
            m_ribbon->setCurrentIndex(i);
            return true;
        }
    return false;
}

void MainWindow::setToolbarTextStyle(bool on)
{
    const Qt::ToolButtonStyle st = on ? Qt::ToolButtonTextUnderIcon : Qt::ToolButtonIconOnly;
    m_toolbar->setToolButtonStyle(st);
    for (int i = 0; i < m_ribbon->count(); ++i)
        if (auto* bar = qobject_cast<QToolBar*>(m_ribbon->widget(i)))
            bar->setToolButtonStyle(st);
    for (QToolButton* b : m_menuButtons)
        b->setToolButtonStyle(st);
}

void MainWindow::applyToolbarItems(const QStringList& ids)
{
    QStringList list = ids.isEmpty() ? m_defaultToolbar : ids;
    // lista gravada antes das abas: vira a aba "Barra", e a reconstrução ganha a aba dela
    if (!list.isEmpty() && !list.first().startsWith(QLatin1Char('#'))) {
        bool hasTab = false;
        for (const QString& x : list)
            hasTab |= x.startsWith(QLatin1Char('#'));
        list.prepend(hasTab ? QStringLiteral("#Início") : QStringLiteral("#Barra"));
        if (!hasTab && !list.contains(QStringLiteral("controles_reconstrucao")))
            list << QStringLiteral("#Reconstrução") << QStringLiteral("controles_reconstrucao");
    }
    m_applyingToolbar = true;
    const QString current = m_ribbon->currentIndex() >= 0 ? m_ribbon->tabText(m_ribbon->currentIndex()) : QString();
    while (m_ribbon->count() > 0) {
        QWidget* page = m_ribbon->widget(0);
        m_ribbon->removeTab(0);
        if (auto* bar = qobject_cast<QToolBar*>(page))
            for (QAction* a : bar->actions())
                bar->removeAction(a);   // devolve os widgets dos botões com menu antes de apagar a página
        delete page;
    }
    QToolBar* bar = nullptr;
    const Qt::ToolButtonStyle st = appSettings().toolbarText ? Qt::ToolButtonTextUnderIcon : Qt::ToolButtonIconOnly;
    for (const QString& id : list) {
        if (id.startsWith(QLatin1Char('#'))) {
            bar = new QToolBar;
            bar->setObjectName(QStringLiteral("aba_") + QString::number(m_ribbon->count()));
            bar->setMovable(false);
            bar->setFloatable(false);
            bar->setIconSize(QSize(26, 26));
            bar->setToolButtonStyle(st);
            m_ribbon->addTab(bar, id.mid(1));
            continue;
        }
        if (!bar)
            continue;
        if (id == QLatin1String("|")) {
            bar->addSeparator();
            continue;
        }
        if (QAction* a = toolbarAction(id))
            bar->addAction(a);
    }
    // os botões das ferramentas são recriados: clique direito no ícone volta a escolher a ferramenta do botão direito
    for (QAction* a : m_toolGroup->actions())
        if (QToolBar* tbar = toolbarFor(a))
            if (QWidget* b = tbar->widgetForAction(a)) {
                b->setProperty("laudoTool", a->data());
                b->installEventFilter(this);
            }
    for (QToolButton* b : m_menuButtons) {
        b->setToolButtonStyle(st);
        b->setIconSize(QSize(26, 26));
    }
    m_applyingToolbar = false;
    if (!showToolbarTab(current) && m_ribbon->count() > 0)
        m_ribbon->setCurrentIndex(0);
}

void MainWindow::customizeToolbar()
{
    ToolbarDialog dlg(toolbarCatalog(), toolbarItems(), m_defaultToolbar, this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    setToolbarItems(dlg.items());
}

void MainWindow::setToolbarItems(const QStringList& ids)
{
    applyToolbarItems(ids);
    appSettings().toolbarItems = ids == m_defaultToolbar ? QStringList() : ids;
    appSettings().save();
    for (MainWindow* w : s_windows)
        if (w != this)
            w->applyToolbarItems(ids);
}

QMenu* MainWindow::createPopupMenu()
{
    QMenu* menu = QMainWindow::createPopupMenu();
    if (!menu)
        menu = new QMenu(this);
    menu->addSeparator();
    menu->addAction(QStringLiteral("Personalizar barra de ferramentas..."), this, &MainWindow::customizeToolbar);
    return menu;
}

void MainWindow::collectCommands()
{
    m_commands.clear();
    QSet<QAction*> seen;
    std::function<void(QMenu*, const QString&)> walk = [&](QMenu* menu, const QString& group) {
        for (QAction* a : menu->actions()) {
            if (a->isSeparator())
                continue;
            if (a->menu()) {
                if (a->menu() != m_windowMenu)   // presets de TC: recriados ao mudar as configurações
                    walk(a->menu(), group + QStringLiteral(" › ") + cleanLabel(a->text()));
                continue;
            }
            if (seen.contains(a))
                continue;
            seen.insert(a);
            Command c;
            c.action = a;
            c.group = group;
            c.tip = cleanLabel(a->text());
            c.id = a->objectName().isEmpty() ? commandId(group, c.tip) : a->objectName();
            c.defaultKey = a->shortcut();
            m_commands.push_back(c);
        }
    };
    for (QAction* top : menuBar()->actions())
        if (top->menu() && top->menu() != m_windowMenu)
            walk(top->menu(), cleanLabel(top->text()));
}

void MainWindow::applyShortcuts()
{
    const auto& over = appSettings().shortcuts;
    for (Command& c : m_commands) {
        const auto it = over.find(c.id);
        const QKeySequence k = it != over.end() ? QKeySequence(it->second, QKeySequence::PortableText) : c.defaultKey;
        c.action->setShortcut(k);
        c.action->setToolTip(k.isEmpty() ? c.tip : QStringLiteral("%1 (%2)").arg(c.tip, k.toString(QKeySequence::NativeText)));
    }
}

std::vector<ShortcutEntry> MainWindow::shortcutEntries() const
{
    std::vector<ShortcutEntry> out;
    for (const Command& c : m_commands)
        out.push_back({c.id, c.group, c.tip, c.defaultKey, c.action->shortcut()});
    return out;
}

void MainWindow::applyShortcutOverrides(const std::map<QString, QString>& overrides)
{
    appSettings().shortcuts = overrides;
    appSettings().save();
    applyShortcuts();
}

QAction* MainWindow::commandAction(const QString& id) const
{
    for (const Command& c : m_commands)
        if (c.id == id)
            return c.action;
    return nullptr;
}

void MainWindow::openShortcutDialog()
{
    ShortcutDialog dlg(shortcutEntries(), this);
    if (dlg.exec() == QDialog::Accepted) {
        applyShortcutOverrides(dlg.overrides());
        statusBar()->showMessage(QStringLiteral("Atalhos salvos"), 5000);
    }
}

// ---------------------------------------------------------------- layout e viewports

void MainWindow::chooseLayout(int rows, int cols)
{
    m_maximized = false;
    setLayoutGrid(rows, cols);
    // Quadros novos vazios recebem as séries do exame ativo que ainda não estão na tela, na ordem da lista
    fillEmptyViewports();
}

// ---------------------------------------------------------------- layout e viewports (grade)

void MainWindow::setLayoutGrid(int rows, int cols)
{
    rows = std::clamp(rows, 1, kMaxRows);
    cols = std::clamp(cols, 1, kMaxCols);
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
    for (int r = 0; r < kMaxRows; ++r)
        m_grid->setRowStretch(r, r < rows ? 1 : 0);
    for (int c = 0; c < kMaxCols; ++c)
        m_grid->setColumnStretch(c, c < cols ? 1 : 0);
    if (!m_active || !m_active->isVisible())
        setActive(m_viewports[0]);
}

bool MainWindow::swapViewports(Viewport* a, Viewport* b)
{
    if (!a || !b || a == b || a->isHidden() || b->isHidden() || !m_viewports.contains(a))
        return false;
    const auto i = m_viewports.indexOf(a), j = m_viewports.indexOf(b);
    if (j >= 0) {
        // mesma janela: os próprios quadros mudam de lugar, com tudo o que têm (corte, zoom, janela, cruz, cine)
        int ra, ca, rb, cb, rs, cs;
        m_grid->getItemPosition(m_grid->indexOf(a), &ra, &ca, &rs, &cs);
        m_grid->getItemPosition(m_grid->indexOf(b), &rb, &cb, &rs, &cs);
        m_grid->removeWidget(a);
        m_grid->removeWidget(b);
        m_grid->addWidget(a, rb, cb);
        m_grid->addWidget(b, ra, ca);
        m_viewports.swapItemsAt(i, j);   // a ordem é a do layout (gravação, maximizar, mudar a grade)
        for (Viewport* v : m_viewports)
            v->setPeers(QList<Viewport*>(m_viewports.begin(), m_viewports.end()));
        setActive(a);
        statusBar()->showMessage(QStringLiteral("Quadros trocados de lugar"), 3000);
        return true;
    }
    MainWindow* other = nullptr;
    for (MainWindow* w : s_windows)
        if (w->m_viewports.contains(b))
            other = w;
    if (!other)
        return false;
    if (m_isMprWindow || other->m_isMprWindow) {
        statusBar()->showMessage(QStringLiteral("Os quadros da janela do MPR só trocam de lugar entre si"), 5000);
        return false;
    }
    // outra janela: troca o conteúdo, sem que a sincronização leve o zoom ou o corte para os demais
    const Viewport::Content ca = a->content(), cb = b->content();
    const bool wasSyncing = std::exchange(m_syncing, true);   // vale para todas as janelas
    a->setContent(cb);
    b->setContent(ca);
    m_syncing = wasSyncing;
    rebuildLinks();
    updateReconControls();
    other->updateReconControls();
    statusBar()->showMessage(QStringLiteral("Quadros trocados entre as janelas"), 3000);
    return true;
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
    if (m_report && m_report->isVisible())
        updateReportStudy();
    for (Viewport* x : m_viewports)
        x->setActive(x == v);
    for (Viewport* x : m_viewports)
        x->update(); // cor da linha de referência muda
    updateBrowserMarks();
    updateReconControls();
    updateSyncNotes();
}

void MainWindow::updateReconControls()
{
    if (!m_reconBar)
        return;
    mpr::Spec spec;
    const bool isMpr = m_active && mpr::parseSeries(m_active->series(), &spec);
    const int plane = isMpr ? (int(spec.plane) >= mpr::kCustomPlaneBase ? -1 : int(spec.plane)) : int(mpr::Plane::Original);
    const double thick = isMpr ? spec.thickness : 0;
    const int mode = thick > 0 ? int(spec.mode) : -1;
    const bool can = m_active && m_active->series() && (isMpr || m_active->series()->hasOrientation);
    m_updatingRecon = true;
    m_planeGroup->setExclusive(false);
    for (QAction* a : m_planeGroup->actions()) {
        a->setChecked(a->data().toInt() == plane);
        a->setEnabled(can);
    }
    m_planeGroup->setExclusive(true);
    for (QAction* a : m_modeGroup->actions()) {
        a->setChecked(a->data().toInt() == mode);
        a->setEnabled(can);
    }
    m_thickSpin->setValue(thick);
    m_thickSlider->setValue(int(std::lround(std::min(60.0, thick))));
    m_thickSpin->setEnabled(can);
    m_thickSlider->setEnabled(can);
    if (m_obliqueAction)
        m_obliqueAction->setEnabled(can || m_obliqueArmed);
    m_updatingRecon = false;
}

QMenu* MainWindow::buildSeriesMenu(Viewport* v)
{
    auto* menu = new QMenu(this);
    menu->setObjectName(QStringLiteral("menuSeries"));
    const QString current = v && v->series() ? v->series()->seriesUid : QString();
    const QLocale br(QLocale::Portuguese, QLocale::Brazil);
    auto addStudy = [&](QMenu* target, const StudyPtr& st) {
        for (const SeriesPtr& se : st->series) {
            const QString desc = se->description.isEmpty() ? se->modality : se->description;
            const int n = int(se->images.size());
            QAction* a = target->addAction(QStringLiteral("%1 · %2  (%3 %4)")
                                               .arg(se->seriesNumber)
                                               .arg(desc)
                                               .arg(br.toString(n))
                                               .arg(n == 1 ? QStringLiteral("imagem") : QStringLiteral("imagens")));
            a->setIcon(m_browser ? m_browser->thumbnail(se->seriesUid) : QIcon());
            a->setCheckable(true);
            a->setChecked(se->seriesUid == current);
            a->setData(se->seriesUid);
            QPointer<Viewport> vp(v);
            connect(a, &QAction::triggered, this, [this, vp, st, se]() {
                if (!vp)
                    return;
                vp->setSeries(st, se);
                setActive(vp);
                rebuildLinks();
            });
        }
    };
    if (m_studies.size() == 1) {
        addStudy(menu, m_studies.front());
    } else {
        for (const StudyPtr& st : m_studies) {
            const QString date = QDate::fromString(st->studyDate, QStringLiteral("yyyyMMdd")).toString(QStringLiteral("dd/MM/yyyy"));
            QMenu* sub = menu->addMenu(QStringLiteral("%1 %2").arg(date, st->studyDescription));
            addStudy(sub, st);
        }
    }
    if (menu->isEmpty())
        menu->addAction(QStringLiteral("Nenhuma série aberta"))->setEnabled(false);
    return menu;
}

void MainWindow::showSeriesMenu(Viewport* v, const QPoint& globalPos)
{
    if (!v)
        return;
    setActive(v);
    QMenu* menu = buildSeriesMenu(v);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->popup(globalPos);
}

bool MainWindow::isMaximizedViewport() const
{
    return m_maximized;
}

void MainWindow::toggleMaximize(Viewport* v)
{
    // Duplo clique: o layout fica só com este quadro, a imagem ajustada e centralizada; de novo volta ao layout
    // anterior com cada quadro como estava (série, imagem, zoom e posição)
    if (!v)
        return;
    if (m_maximized) {
        m_maximized = false;
        setLayoutGrid(m_savedRows, m_savedCols);
        // cada quadro volta ao que era: sem a sincronização de zoom, que copiaria um para os outros
        const bool wasSyncing = std::exchange(m_syncing, true);
        for (const SavedView& s : m_savedViews)
            if (s.viewport)
                s.viewport->restoreViewState(s.state);
        m_syncing = wasSyncing;
        m_savedViews.clear();
        setActive(v);
        return;
    }
    m_savedRows = m_rows;
    m_savedCols = m_cols;
    m_savedViews.clear();
    for (Viewport* x : visibleViewports())
        m_savedViews.push_back({x, x->viewState()});
    m_maximized = true;
    for (Viewport* x : m_viewports) {
        m_grid->removeWidget(x);
        x->hide();
    }
    for (int r = 0; r < kMaxRows; ++r)
        m_grid->setRowStretch(r, r == 0 ? 1 : 0);
    for (int c = 0; c < kMaxCols; ++c)
        m_grid->setColumnStretch(c, c == 0 ? 1 : 0);
    m_grid->addWidget(v, 0, 0);
    v->show();
    setActive(v);
    const bool wasSyncing = std::exchange(m_syncing, true);   // não mexe nos quadros da outra janela
    v->setViewState(1.0, QPointF());   // ajustada ao quadro e centralizada
    m_syncing = wasSyncing;
}

void MainWindow::setTool(Tool t)
{
    m_tool = t;
    for (Viewport* v : m_viewports)
        v->setTool(t);
    for (QAction* a : m_toolGroup->actions())
        if (a->data().toInt() == int(t))
            a->setChecked(true);
    statusBar()->showMessage(QStringLiteral("Ferramenta: ") + toolName(t), 2000);
    updateMouseIndicator();
}

void MainWindow::setHidePatientData(bool hide)
{
    appSettings().hidePatientData = hide;
    for (MainWindow* w : s_windows) {   // vale para todas as janelas
        if (w->m_hideAction && w->m_hideAction->isChecked() != hide)
            w->m_hideAction->setChecked(hide);
        for (Viewport* v : w->m_viewports)
            v->update();
        w->m_browser->setStudies(w->m_studies);
        w->updateWindowTitle();
    }
    statusBar()->showMessage(hide ? QStringLiteral("Dados do paciente ocultos (Ctrl+Shift+H mostra de novo)")
                                  : QStringLiteral("Dados do paciente visíveis"),
                             4000);
}

void MainWindow::updateWindowTitle()
{
    if (m_studies.empty() || appSettings().hidePatientData)
        setWindowTitle(QStringLiteral("Natila Dicom Viewer"));
    else
        setWindowTitle(QStringLiteral("Natila Dicom Viewer — ") + m_studies.front()->patientName);
    // exames abertos ou fechados mudam a numeração ATUAL / ANTERIOR n dos quadros
    for (Viewport* v : m_viewports)
        v->update();
}

void MainWindow::setButtonTool(Qt::MouseButton button, Tool t)
{
    if (button == Qt::LeftButton) {
        setTool(t);
        return;
    }
    (button == Qt::RightButton ? m_rightTool : m_middleTool) = t;
    for (Viewport* v : m_viewports)
        v->setButtonTool(button, t);
    if (QActionGroup* g = button == Qt::RightButton ? m_rightGroup : m_middleGroup)
        for (QAction* a : g->actions())
            if (a->data().toInt() == int(t))
                a->setChecked(true);
    (button == Qt::RightButton ? appSettings().rightButtonTool : appSettings().middleButtonTool) = int(t);
    appSettings().save();
    updateMouseIndicator();
    statusBar()->showMessage(QStringLiteral("Botão %1: %2")
                                 .arg(button == Qt::RightButton ? QStringLiteral("direito") : QStringLiteral("do meio"),
                                      toolName(t)),
                             3000);
}

void MainWindow::setModifierTool(Qt::KeyboardModifier modifier, Tool t)
{
    const bool shift = modifier == Qt::ShiftModifier;
    (shift ? m_shiftTool : m_ctrlTool) = t;
    for (Viewport* v : m_viewports)
        v->setModifierTool(shift ? Qt::ShiftModifier : Qt::ControlModifier, t);
    if (QActionGroup* g = shift ? m_shiftGroup : m_ctrlGroup)
        for (QAction* a : g->actions())
            a->setChecked(a->data().toInt() == int(t));
    (shift ? appSettings().shiftDragTool : appSettings().ctrlDragTool) = int(t);
    appSettings().save();
    statusBar()->showMessage(QStringLiteral("%1 + arrastar: %2").arg(shift ? QStringLiteral("Shift") : QStringLiteral("Ctrl"),
                                                                     toolName(t)),
                             3000);
}

Tool MainWindow::modifierTool(Qt::KeyboardModifier modifier) const
{
    return modifier == Qt::ShiftModifier ? m_shiftTool : m_ctrlTool;
}

Tool MainWindow::buttonTool(Qt::MouseButton button) const
{
    return button == Qt::RightButton ? m_rightTool : button == Qt::MiddleButton ? m_middleTool : m_tool;
}

void MainWindow::updateMouseIndicator()
{
    if (m_mouseLabel)
        m_mouseLabel->setText(QStringLiteral("Mouse: esq. %1 · dir. %2 · meio %3")
                                  .arg(toolName(m_tool), toolName(m_rightTool), toolName(m_middleTool)));
    // Selo azul "D" no ícone da ferramenta do botão direito
    for (QAction* a : m_toolGroup->actions()) {
        const QString name = a->property("iconName").toString();
        a->setIcon(a->data().toInt() == int(m_rightTool) ? icons::withBadge(name, QStringLiteral("D")) : icons::get(name));
    }
}

bool MainWindow::eventFilter(QObject* o, QEvent* e)
{
    const QVariant tool = o->property("laudoTool");
    if (tool.isValid()) {
        if (e->type() == QEvent::MouseButtonPress && static_cast<QMouseEvent*>(e)->button() == Qt::RightButton) {
            setButtonTool(Qt::RightButton, Tool(tool.toInt()));
            return true;
        }
        if (e->type() == QEvent::ContextMenu)
            return true;   // sem o menu de barras do Qt
    }
    return QMainWindow::eventFilter(o, e);
}

// Diferença entre cortes fixada à mão, por par de séries ("uidA|uidB": posição em B menos posição em A, na normal).
// Vale para todas as janelas até fechar o programa. Reconstruções usam a série de origem.
static QHash<QString, Vec3>& pinnedOffsets()
{
    static QHash<QString, Vec3> h;
    return h;
}

static QString syncUid(const Viewport* v)
{
    mpr::Spec spec;
    if (v && mpr::parseSeries(v->series(), &spec))
        if (const VolumePtr vol = mpr::volume(spec.volumeId))
            return vol->source->seriesUid;
    return v && v->series() ? v->series()->seriesUid : QString();
}

static QString syncPair(const Viewport* a, const Viewport* b)
{
    return syncUid(a) + QLatin1Char('|') + syncUid(b);
}

static Vec3 pinnedOffset(const Viewport* a, const Viewport* b)
{
    return pinnedOffsets().value(syncPair(a, b));
}

static bool sameFrame(const Viewport* a, const Viewport* b)
{
    const QString& f = a->series()->frameOfReferenceUid;
    return !f.isEmpty() && f == b->series()->frameOfReferenceUid;
}

// Quadros cuja rolagem pode ser ligada: séries diferentes, no mesmo plano
static bool syncable(const Viewport* a, const Viewport* b)
{
    return a != b && a->series() && b->series() && a->series()->hasOrientation && b->series()->hasOrientation
           && std::abs(a->series()->normal.dot(b->series()->normal)) >= 0.99 && a->imageCount() > 1 && b->imageCount() > 1
           && syncUid(a) != syncUid(b);
}

void MainWindow::updateBrowserMarks()
{
    if (m_marksQueued)
        return;
    m_marksQueued = true;
    QTimer::singleShot(0, this, [this]() {
        m_marksQueued = false;
        QSet<QString> shown;
        for (const Viewport* v : visibleViewports())
            if (v->series())
                shown.insert(syncUid(v));
        m_browser->setShownSeries(shown, syncUid(m_active));
    });
}

int MainWindow::pinOffsets(Viewport* only)
{
    const auto vps = syncViewports();
    int pinned = 0;
    for (int i = 0; i < vps.size(); ++i)
        for (int j = i + 1; j < vps.size(); ++j) {
            Viewport *a = vps[i], *b = vps[j];
            if ((only && a != only && b != only) || !syncable(a, b))
                continue;
            const ImageRef *ra = a->currentRef(), *rb = b->currentRef();
            if (!ra || !rb || !ra->hasPosition || !rb->hasPosition)
                continue;
            // já na posição real (a menos do espaçamento entre cortes): não há ajuste a guardar
            if (sameFrame(a, b) && (b->indexNear(ra->position) == b->index() || a->indexNear(rb->position) == a->index())) {
                pinnedOffsets().remove(syncPair(a, b));
                pinnedOffsets().remove(syncPair(b, a));
                continue;
            }
            const Vec3 n = b->series()->normal.normalized();
            const Vec3 d = n * (rb->position - ra->position).dot(n);
            pinnedOffsets().insert(syncPair(a, b), d);
            pinnedOffsets().insert(syncPair(b, a), d * -1.0);
            ++pinned;
        }
    return pinned;
}

void MainWindow::clearOffsets(bool otherFramesOnly)
{
    const auto vps = syncViewports();
    for (Viewport* a : vps)
        for (Viewport* b : vps)
            if (a != b && a->series() && b->series() && !(otherFramesOnly && sameFrame(a, b)))
                pinnedOffsets().remove(syncPair(a, b));
}

void MainWindow::syncFromCurrentSlices()
{
    if (!m_sync)
        setSync(true);
    const int pinned = pinOffsets();
    rebuildLinks();
    m_manualAlign = false;
    statusBar()->showMessage(pinned > 0 ? QStringLiteral("Rolagem sincronizada a partir dos cortes atuais: a diferença entre os quadros será mantida")
                                        : QStringLiteral("Rolagem sincronizada: os quadros já estão na mesma posição ou não há séries "
                                                         "diferentes no mesmo plano para ajustar"), 6000);
}

void MainWindow::resetSyncOffsets()
{
    clearOffsets(false);
    rebuildLinks();
    if (m_active && m_active->series() && m_sync)
        onImageChanged(m_active);   // os outros voltam à posição do quadro ativo
    statusBar()->showMessage(QStringLiteral("Ajuste manual da rolagem zerado"), 4000);
}

void MainWindow::updateSyncNotes()
{
    const QLocale br(QLocale::Portuguese, QLocale::Brazil);
    for (Viewport* v : syncViewports()) {
        QString note;
        if (m_sync && m_active && syncable(m_active, v) && pinnedOffsets().contains(syncPair(m_active, v))) {
            note = QStringLiteral("Rolagem ajustada à mão");
            if (sameFrame(m_active, v)) {   // entre exames diferentes, o valor em mm não diz nada
                const Vec3 d = pinnedOffset(m_active, v);
                const double x = std::abs(d.x), y = std::abs(d.y), z = std::abs(d.z);
                const QString side = z >= x && z >= y ? (d.z > 0 ? QStringLiteral("cranial") : QStringLiteral("caudal"))
                                     : y >= x         ? (d.y > 0 ? QStringLiteral("posterior") : QStringLiteral("anterior"))
                                                      : (d.x > 0 ? QStringLiteral("à esquerda") : QStringLiteral("à direita"));
                note += QStringLiteral(" · %1 mm %2").arg(br.toString(d.length(), 'f', 1), side);
            }
        }
        v->setSyncNote(note);
    }
}

void MainWindow::onImageChanged(Viewport* v)
{
    updateBrowserMarks();
    if (v == m_active && m_reconBar && m_reconSeries != v->series().get()) {
        m_reconSeries = v->series().get();   // série nova no quadro ativo: atualiza a barra de reconstrução
        updateReconControls();
    }
    if (m_syncing)
        return;
    if (v->isSoloScroll() && m_sync) {   // Alt + roda: só este quadro anda, e a diferença nova passa a valer
        if (pinOffsets(v) > 0)
            statusBar()->showMessage(QStringLiteral("Rolagem ajustada: a diferença entre os cortes será mantida ao rolar "
                                                    "(Visualizar › Zerar ajuste manual da rolagem desfaz)"), 6000);
        rebuildLinks();
        for (MainWindow* w : s_windows)
            for (Viewport* o : w->m_viewports)
                if (o != v)
                    o->update();
        return;
    }
    m_syncing = true;
    Vec3 origin, normal;
    if (m_sync && v->planeInfo(origin, normal) && v->series()) {
        for (Viewport* o : syncViewports()) {
            if (o == v || !o->series() || !o->series()->hasOrientation)
                continue;
            if (o->series()->frameOfReferenceUid.isEmpty()
                || o->series()->frameOfReferenceUid != v->series()->frameOfReferenceUid)
                continue;
            if (std::abs(o->series()->normal.dot(normal)) < 0.99)
                continue; // planos diferentes: só linhas de referência
            o->scrollToPosition(origin + pinnedOffset(v, o), true);   // sem travar: lê em segundo plano se preciso
        }
    }
    if (m_sync) {
        for (const SyncLink& l : m_links) {
            double key;
            if (l.from == v && l.to->isVisible() && v->currentKey(l.normal, key))
                l.to->scrollToKey(l.normal, key + l.offset, true);
        }
    }
    m_syncing = false;
    updateSyncNotes();
    for (MainWindow* w : s_windows)
        for (Viewport* o : w->m_viewports)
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
        m_active->setWindow(appSettings().ctPresets[i].center, appSettings().ctPresets[i].width);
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

void MainWindow::showWelcome(bool show)
{
    if (!m_welcome)
        return;
    if (show) {
        m_welcome->refresh();
        m_welcome->setBackVisible(!m_studies.empty());
        m_stack->setCurrentWidget(m_welcome);
    } else {
        m_stack->setCurrentWidget(m_gridHost);
    }
}

bool MainWindow::welcomeVisible() const
{
    return m_welcome && m_stack->currentWidget() == m_welcome;
}

void MainWindow::openZip()
{
    QSettings s;
    const QString file = QFileDialog::getOpenFileName(this, QStringLiteral("Abrir exame compactado"),
                                                      s.value(QStringLiteral("lastDir")).toString(),
                                                      QStringLiteral("Arquivos .zip (*.zip);;Todos os arquivos (*)"));
    if (file.isEmpty())
        return;
    s.setValue(QStringLiteral("lastDir"), QFileInfo(file).absolutePath());
    loadPaths({file});
}

void MainWindow::openCd()
{
    // unidades com DICOMDIR na raiz (CD/DVD, pendrive)
    QStringList found;
    for (const QStorageInfo& v : QStorageInfo::mountedVolumes()) {
        if (!v.isValid() || !v.isReady())
            continue;
        const QDir root(v.rootPath());
        if (QFileInfo::exists(root.filePath(QStringLiteral("DICOMDIR"))) ||
            QFileInfo::exists(root.filePath(QStringLiteral("dicomdir"))))
            found << v.rootPath();
    }
    if (found.size() == 1) {
        loadPaths(found);
        return;
    }
    if (found.size() > 1) {
        QMenu menu(this);
        for (const QString& f : found)
            menu.addAction(QDir::toNativeSeparators(f))->setData(f);
        if (QAction* a = menu.exec(QCursor::pos()))
            loadPaths({a->data().toString()});
        return;
    }
    statusBar()->showMessage(QStringLiteral("Nenhum CD/DVD com DICOMDIR encontrado: escolha a pasta do exame."), 8000);
    openFolder();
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
    saveStudyLayouts();   // o exame novo ocupa os quadros: grava antes como estão os que já estão abertos
    m_loading = true;
    m_partialShown = false;
    statusBar()->showMessage(QStringLiteral("Procurando arquivos..."));

    auto progress = std::make_shared<std::atomic<int>>(0);
    auto cancel = std::make_shared<std::atomic<bool>>(false);
    auto total = std::make_shared<std::atomic<int>>(0);
    auto busy = std::make_shared<std::atomic<bool>>(false);   // uma leitura parcial por vez na fila da interface

    // Progresso na barra de status (não bloqueia: as imagens já lidas podem ser vistas durante a leitura)
    auto* box = new QWidget;
    box->setObjectName(QStringLiteral("progressoLeitura"));
    auto* lay = new QHBoxLayout(box);
    lay->setContentsMargins(0, 0, 0, 0);
    auto* bar = new QProgressBar;
    bar->setMaximumWidth(220);
    bar->setMaximumHeight(16);
    bar->setRange(0, 0);
    bar->setFormat(QStringLiteral("Lendo %v de %m"));
    bar->setTextVisible(true);
    auto* stop = new QToolButton;
    stop->setText(QStringLiteral("Cancelar"));
    stop->setAutoRaise(true);
    lay->addWidget(bar);
    lay->addWidget(stop);
    statusBar()->addPermanentWidget(box);
    connect(stop, &QToolButton::clicked, box, [cancel]() { cancel->store(true); });
    auto* timer = new QTimer(box);
    connect(timer, &QTimer::timeout, box, [bar, progress, total]() {
        if (total->load() > 0) {
            bar->setMaximum(total->load());
            bar->setValue(progress->load());
        }
    });
    timer->start(100);

    auto* watcher = new QFutureWatcher<IndexResult>(this);
    connect(watcher, &QFutureWatcher<IndexResult>::finished, this, [this, watcher, box, paths]() {
        const IndexResult r = watcher->result();
        watcher->deleteLater();
        box->deleteLater();
        m_loading = false;
        statusBar()->showMessage(QStringLiteral("%1 arquivos lidos, %2 imagens em %3 estudo(s)")
                                     .arg(r.filesScanned).arg(r.dicomImages).arg(r.studies.size()), 8000);
        const bool shown = m_partialShown;
        m_partialShown = false;
        if (r.studies.empty())
            QMessageBox::information(this, QStringLiteral("Natila Dicom Viewer"),
                                     QStringLiteral("Nenhuma imagem DICOM encontrada.")
                                         + (r.warnings.isEmpty() ? QString()
                                                                 : QStringLiteral("\n\n") + r.warnings.mid(0, 5).join(QLatin1Char('\n'))));
        else if (shown) {
            mergeStudies(r.studies);   // completa o que já está na tela
            refreshViewProtocol();     // séries do protocolo que chegaram depois da 1ª parte
            if (!finishRestoredLayout())   // idem para a distribuição gravada do exame
                fillEmptyViewports();
        } else
            onIndexed(r.studies);
        if (!r.studies.empty() && !r.warnings.isEmpty())
            statusBar()->showMessage(r.warnings.first(), 15000);
        if (!m_compareAfterLoad.isEmpty()) {   // anterior aberto da biblioteca para comparar
            const QString prior = m_compareAfterLoad, cur = m_compareCurrent;
            m_compareAfterLoad.clear();
            QTimer::singleShot(0, this, [this, prior, cur]() {
                for (Viewport* v : visibleViewports())   // volta o foco ao exame atual
                    if (v->study() && v->study()->studyUid == cur) {
                        setActive(v);
                        break;
                    }
                compareWithPrior(prior);
            });
        }
        for (const StudyPtr& st : r.studies)   // para reabrir depois de um travamento
            for (const QString& p : paths)
                if (!m_studyPaths[st->studyUid].contains(p))
                    m_studyPaths[st->studyUid] << p;
        saveSession();
        const bool wasPrior = m_loadingPrior;
        m_loadingPrior = false;
        if (!wasPrior && !r.studies.empty() && !m_secondary) {   // exames recentes (tela inicial)
            const StudyPtr& st = r.studies.front();
            recent::Entry e;
            e.paths = recent::compactPaths(paths);
            e.studyUid = st->studyUid;
            e.patientName = st->patientName;
            e.modalities = st->modalities.join(QLatin1Char('/'));
            e.description = st->studyDescription;
            if (r.studies.size() > 1)
                e.description += QStringLiteral(" (+%1 estudo(s))").arg(r.studies.size() - 1);
            e.studyDate = st->studyDate;
            e.images = r.dicomImages;
            recent::add(e);
            if (m_welcome)
                m_welcome->refresh();
        }
        emit loadFinished();
        if (!wasPrior && !r.studies.empty())
            fetchPriorFor(r.studies.front()); // o indexador ordena do mais recente para o mais antigo
    });
    QPointer<MainWindow> self(this);
    auto onPartial = [self, busy](std::vector<StudyPtr> snap) {
        if (busy->exchange(true))
            return;   // a interface ainda não mostrou a anterior: pula esta
        QMetaObject::invokeMethod(
            qApp,
            [self, busy, snap = std::move(snap)]() {
                if (self && self->m_loading)
                    self->applyPartial(snap);
                busy->store(false);
            },
            Qt::QueuedConnection);
    };
    const int interval = s_partialIntervalMs;
    watcher->setFuture(QtConcurrent::run([paths, progress, cancel, total, onPartial, interval]() {
        // Produtor (varre pastas e extrai zips) e leitor de cabeçalhos em paralelo: as primeiras imagens aparecem
        // enquanto o resto do exame ainda está sendo extraído do disco ou do CD
        struct Queue {
            std::mutex m;
            std::condition_variable cv;
            std::deque<QString> files;
            bool done = false;
        };
        auto q = std::make_shared<Queue>();
        auto warnings = std::make_shared<QStringList>();
        std::thread producer([q, paths, cancel, total, warnings]() {
            DicomIndexer::collectFiles(paths, warnings.get(), nullptr, cancel.get(), [&](const QString& f) {
                {
                    std::lock_guard<std::mutex> lk(q->m);
                    q->files.push_back(f);
                }
                ++(*total);
                q->cv.notify_one();
            });
            {
                std::lock_guard<std::mutex> lk(q->m);
                q->done = true;
            }
            q->cv.notify_all();
        });
        auto next = [q](QString* path) {
            std::unique_lock<std::mutex> lk(q->m);
            q->cv.wait(lk, [&]() { return q->done || !q->files.empty(); });
            if (q->files.empty())
                return false;
            *path = q->files.front();
            q->files.pop_front();
            return true;
        };
        IndexResult r = DicomIndexer::index(next, progress.get(), cancel.get(), onPartial, interval);
        if (cancel->load()) {   // esvazia a fila para o produtor terminar
            std::unique_lock<std::mutex> lk(q->m);
            q->files.clear();
        }
        producer.join();
        r.warnings = *warnings;
        return r;
    }));
}

void MainWindow::applyPartial(const std::vector<StudyPtr>& studies)
{
    if (studies.empty())
        return;
    showWelcome(false);
    if (!m_partialShown) {
        m_partialShown = true;
        onIndexed(studies);   // primeira parte: mostra como se fosse o exame inteiro
        statusBar()->showMessage(QStringLiteral("Lendo o restante do exame..."));
    } else {
        mergeStudies(studies);
        placeRestoredCells(false);
    }
    emit partialLoaded();
}

void MainWindow::mergeStudies(const std::vector<StudyPtr>& studies)
{
    QSet<QString> changed;
    for (const StudyPtr& st : studies) {
        StudyPtr existing;
        for (const StudyPtr& e : m_studies)
            if (e->studyUid == st->studyUid)
                existing = e;
        if (!existing) {
            m_studies.push_back(st);
            continue;
        }
        // séries lidas substituem as versões parciais; as calculadas (MPR, mapas: uid com ':') ficam
        std::vector<SeriesPtr> merged = st->series;
        for (const SeriesPtr& s : existing->series) {
            bool inNew = false;
            for (const SeriesPtr& n : st->series)
                inNew |= n->seriesUid == s->seriesUid;
            if (!inNew)
                merged.push_back(s);
            else
                changed.insert(s->seriesUid);
        }
        existing->series = merged;
        for (const QString& m : st->modalities)
            if (!existing->modalities.contains(m))
                existing->modalities << m;
    }
    // volumes montados com a série incompleta são refeitos quando pedidos de novo
    for (const QString& uid : changed)
        m_volumes.remove(uid);
    for (MainWindow* w : s_windows) {
        w->m_browser->setStudies(w->m_studies);
        for (Viewport* v : w->m_viewports) {
            if (!v->series() || !changed.contains(v->series()->seriesUid))
                continue;
            for (const StudyPtr& st : m_studies)
                for (const SeriesPtr& s : st->series)
                    if (s->seriesUid == v->series()->seriesUid && s != v->series())
                        v->updateSeries(st, s);
        }
    }
}

void MainWindow::fillEmptyViewports(const QList<Viewport*>* only)
{
    const StudyPtr study = m_active && m_active->study() ? m_active->study() : (m_studies.empty() ? nullptr : m_studies.front());
    if (!study)
        return;
    QSet<QString> shown;
    for (Viewport* v : visibleViewports())
        if (v->series())
            shown.insert(v->series()->seriesUid);
    auto next = study->series.begin();
    for (Viewport* v : visibleViewports()) {
        if (v->series() || (only && !only->contains(v)))
            continue;
        while (next != study->series.end()
               && (shown.contains((*next)->seriesUid) || (*next)->seriesUid.contains(QLatin1Char(':'))))
            ++next;   // pula as já exibidas e as calculadas (MPR, mapas)
        if (next == study->series.end())
            break;
        v->setSeries(study, *next, int((*next)->images.size()) / 2);
        shown.insert((*next)->seriesUid);
    }
    rebuildLinks();
}

void MainWindow::onIndexed(const std::vector<StudyPtr>& studies)
{
    showWelcome(false);
    // Já há na tela um exame mais recente do mesmo paciente? Então o novo é um "anterior"
    const StudyPtr& first = studies.front();
    StudyPtr newerOpen;
    for (const StudyPtr& e : m_studies)
        if (e->studyUid != first->studyUid && hanging::samePatient(e, first)
            && e->studyDate + e->studyTime > first->studyDate + first->studyTime)
            newerOpen = e;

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

    updateWindowTitle();

    if (newerOpen) {
        statusBar()->showMessage(QStringLiteral("Exame anterior de %1 carregado. Pressione K para comparar.")
                                     .arg(dicomutil::formatDate(first->studyDate)), 10000);
        if (!m_loading)
            finishRestoredLayout();   // a distribuição do exame atual pode ter quadros com este anterior
        return;
    }

    m_protocolStudy.clear();
    // Exame já aberto antes: volta à mesma distribuição dos quadros
    if (!restoreStudyLayout(first))
        showNewStudy(first);
}

void MainWindow::showNewStudy(const StudyPtr& first)
{
    // Protocolo de visualização do usuário para este tipo de exame
    // (só com 2 séries ou mais, ou com reconstruções: uma série única fica melhor no quadro inteiro)
    const auto primaryCount = std::count_if(first->series.begin(), first->series.end(),
                                            [](const SeriesPtr& s) { return !s->seriesUid.contains(QLatin1Char(':')); });
    if (appSettings().autoViewProtocol) {
        const int i = protocol::bestFor(appSettings().viewProtocols, *first);
        // série única só quando o protocolo a reaproveita (ex.: TC axial + coronal e sagital reconstruídos)
        bool reuses = false;
        if (i >= 0)
            for (const ProtocolSlot& c : appSettings().viewProtocols[size_t(i)].cells)
                reuses = reuses || c.reconPlane >= 0 || c.repeatOf >= 0;
        if (i >= 0 && (primaryCount >= 2 || reuses) && applyViewProtocol(i, first))
            return;
    }

    // Mamografia: aplica o protocolo de 4 incidências automaticamente
    if (appSettings().autoMammoProtocol && first->modalities == QStringList{QStringLiteral("MG")}
        && applyMammoProtocol(first))
        return;

    // Distribui as séries do primeiro estudo aberto pelos viewports visíveis
    m_pages.clear();
    m_pageIndex = -1;
    m_links.clear();
    const auto vps = visibleViewports();
    for (int i = 0; i < vps.size() && i < int(first->series.size()); ++i)
        vps[i]->setSeries(first, first->series[i]);
    for (Viewport* v : vps)
        v->setCaption(QString());
    if (!vps.isEmpty())
        setActive(vps[0]);
    rebuildLinks();
}

// ---------------------------------------------------------------- hanging protocols

bool MainWindow::applyViewProtocol(int index, StudyPtr study)
{
    const auto& list = appSettings().viewProtocols;
    if (index < 0 || index >= int(list.size()))
        return false;
    if (!study)
        study = m_active && m_active->study() ? m_active->study() : (m_studies.empty() ? nullptr : m_studies.front());
    if (!study)
        return false;
    const ViewProtocol& p = list[size_t(index)];
    const std::vector<SeriesPtr> chosen = protocol::assign(p, *study);
    HangingPage page;
    page.name = QStringLiteral("Protocolo: ") + p.name;
    page.rows = p.rows;
    page.cols = p.cols;
    m_protocolUids.clear();
    for (const SeriesPtr& s : chosen) {
        ViewSlot slot;
        slot.study = study;
        slot.series = s;
        page.views.push_back(slot);
        m_protocolUids << (s ? s->seriesUid : QString());
    }
    m_pages = {page};
    m_pageIndex = 0;
    applyPage(page);
    // janela própria e reconstrução de cada quadro
    const auto vps = visibleViewports();
    for (int i = 0; i < vps.size() && i < int(chosen.size()) && i < int(p.cells.size()); ++i)
        if (chosen[size_t(i)] && vps[i]->series() == chosen[size_t(i)])
            applySlotExtras(vps[i], p.cells[size_t(i)]);
    rebuildLinks();
    m_protocolStudy = study->studyUid;
    m_protocolIndex = index;
    return true;
}

void MainWindow::applySlotExtras(Viewport* v, const ProtocolSlot& slot)
{
    if (!v || !v->series())
        return;
    if (slot.hasWindow)
        v->setWindow(slot.windowCenter, slot.windowWidth);
    if (slot.reconPlane < 0 || (slot.reconPlane == int(mpr::Plane::Original) && slot.reconThickness <= 0))
        return;
    const SeriesPtr source = v->series();
    QPointer<Viewport> vp(v);
    const ProtocolSlot sl = slot;
    withVolume(source, [this, vp, source, sl](int id) {
        if (!vp || vp->series() != source)   // o quadro mudou enquanto o volume era montado
            return;
        replaceSeries(vp, mpr::makeSeries(id, mpr::Plane(sl.reconPlane), mpr::Mode(sl.reconMode), sl.reconThickness));
        if (sl.hasWindow)
            vp->setWindow(sl.windowCenter, sl.windowWidth);
        rebuildLinks();
        emit mprReady(true, {});
    });
}

void MainWindow::refreshViewProtocol()
{
    if (m_protocolStudy.isEmpty())
        return;
    const auto& list = appSettings().viewProtocols;
    StudyPtr study;
    for (const StudyPtr& s : m_studies)
        if (s->studyUid == m_protocolStudy)
            study = s;
    if (!study || m_protocolIndex < 0 || m_protocolIndex >= int(list.size()))
        return;
    const ViewProtocol& p = list[size_t(m_protocolIndex)];
    if (m_rows != p.rows || m_cols != p.cols)
        return;   // o usuário mudou o layout: não mexe
    const std::vector<SeriesPtr> chosen = protocol::assign(p, *study);
    const auto vps = visibleViewports();
    for (int i = 0; i < vps.size() && i < int(chosen.size()); ++i) {
        if (!chosen[size_t(i)])
            continue;
        const QString now = vps[i]->series() ? vps[i]->series()->seriesUid : QString();
        const QString before = i < m_protocolUids.size() ? m_protocolUids[i] : QString();
        // só troca o que o próprio protocolo pôs (ou quadro vazio), e se a escolha mudou
        if ((now.isEmpty() || now == before) && now != chosen[size_t(i)]->seriesUid) {
            vps[i]->setSeries(study, chosen[size_t(i)]);
            if (i < int(p.cells.size()))
                applySlotExtras(vps[i], p.cells[size_t(i)]);
        }
        if (i < m_protocolUids.size())
            m_protocolUids[i] = chosen[size_t(i)]->seriesUid;
    }
    rebuildLinks();
}

void MainWindow::editViewProtocols()
{
    auto fromScreen = [this]() {
        const StudyPtr st = m_active && m_active->study() ? m_active->study() : (m_studies.empty() ? nullptr : m_studies.front());
        StudyInfo empty;
        const bool ct = st && st->modalities.contains(QStringLiteral("CT"));
        return protocol::fromScreen(st && !st->studyDescription.isEmpty() ? st->studyDescription : QStringLiteral("Novo protocolo"),
                                    st ? *st : empty, m_maximized ? m_savedRows : m_rows, m_maximized ? m_savedCols : m_cols,
                                    screenCells(st, ct));
    };
    ProtocolDialog dlg(appSettings().viewProtocols, m_studies.empty() ? std::function<ViewProtocol()>() : fromScreen, this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    appSettings().viewProtocols = dlg.protocols();
    appSettings().save();
    statusBar()->showMessage(QStringLiteral("Protocolos salvos (%1).").arg(appSettings().viewProtocols.size()), 5000);
}

void MainWindow::applyPage(const HangingPage& page)
{
    m_links.clear();
    m_maximized = false;
    setLayoutGrid(page.rows, page.cols);
    const auto vps = visibleViewports();
    for (int i = 0; i < vps.size(); ++i) {
        Viewport* v = vps[i];
        const ViewSlot slot = i < int(page.views.size()) ? page.views[i] : ViewSlot{};
        if (slot.series) {
            v->setSeries(slot.study, slot.series);
            v->setDisplayDefaults(slot.flipH, slot.flipV, slot.alignH);
        } else {
            v->clear();
        }
        v->setCaption(slot.caption);
    }
    // ativo: o primeiro quadro com série (o protocolo pode deixar quadros vazios)
    Viewport* first = nullptr;
    for (Viewport* v : vps)
        if (v->series()) {
            first = v;
            break;
        }
    if (first || !vps.isEmpty())
        setActive(first ? first : vps[0]);
    QString msg = page.name;
    if (m_pages.size() > 1)
        msg = QStringLiteral("Página %1/%2: %3  (N = próxima)").arg(m_pageIndex + 1).arg(m_pages.size()).arg(page.name);
    statusBar()->showMessage(msg, 6000);
}

void MainWindow::showPage(int index)
{
    if (m_pages.empty())
        return;
    const int n = int(m_pages.size());
    m_pageIndex = ((index % n) + n) % n;
    applyPage(m_pages[m_pageIndex]);
    rebuildLinks();
}

bool MainWindow::applyMammoProtocol(const StudyPtr& study, int startPage)
{
    if (!hanging::isMammoStudy(study))
        return false;
    auto pages = hanging::mammoPages(study, hanging::findPrior(study, m_studies, QStringLiteral("MG")));
    if (pages.empty())
        return false;
    m_pages = std::move(pages);
    showPage(std::min(startPage, int(m_pages.size()) - 1));
    return true;
}

QVector<MainWindow::PriorEntry> MainWindow::priorCandidates() const
{
    QVector<PriorEntry> out;
    const StudyPtr current = m_active && m_active->study() ? m_active->study() : (m_studies.empty() ? nullptr : m_studies.front());
    if (!current)
        return out;
    QSet<QString> seen{current->studyUid};
    const QString curKey = current->studyDate + current->studyTime;
    for (const StudyPtr& s : m_studies)
        if (!seen.contains(s->studyUid) && hanging::samePatient(s, current) && s->studyDate + s->studyTime <= curKey) {
            seen.insert(s->studyUid);
            out.push_back({s->studyUid, s->studyDate, s->studyDescription, s->modalities.join(QLatin1Char('/')), true});
        }
    if (m_db && !current->patientId.trimmed().isEmpty()) {
        StudyQuery q;
        q.patientId = current->patientId.trimmed();
        for (const StudyRow& r : m_db->search(q))
            if (!seen.contains(r.studyUid) && r.patientId.trimmed() == q.patientId
                && r.studyDate + r.studyTime <= curKey) {
                seen.insert(r.studyUid);
                out.push_back({r.studyUid, r.studyDate, r.description, r.modalities, false});
            }
    }
    std::sort(out.begin(), out.end(), [](const PriorEntry& a, const PriorEntry& b) { return a.date > b.date; });
    return out;
}

bool MainWindow::compareWithPrior(const QString& priorUid)
{
    if (!m_active || !m_active->study()) {
        QMessageBox::information(this, QStringLiteral("Comparar"), QStringLiteral("Abra um exame primeiro."));
        return false;
    }
    const StudyPtr current = m_active->study();
    const SeriesPtr series = m_active->series();
    StudyPtr prior;
    if (!priorUid.isEmpty()) {
        for (const StudyPtr& s : m_studies)
            if (s->studyUid == priorUid)
                prior = s;
    }
    // anterior escolhido (ou nenhum aberto) que está só na biblioteca: abre e compara quando terminar
    if (!prior) {
        const bool anyOpen = priorUid.isEmpty() && (hanging::isMammoStudy(current) ? bool(hanging::findPrior(current, m_studies, QStringLiteral("MG")))
                                                                                     : series && hanging::findPrior(current, m_studies, series->modality));
        if (!anyOpen && m_db) {
            QString uid = priorUid;
            if (uid.isEmpty())
                for (const PriorEntry& e : priorCandidates())
                    if (!e.open && (!series || e.modalities.contains(series->modality))) {
                        uid = e.studyUid;
                        break;
                    }
            const QStringList files = uid.isEmpty() ? QStringList() : m_db->studyFiles(uid);
            if (!files.isEmpty() && !m_loading) {
                m_compareAfterLoad = uid;
                m_compareCurrent = current->studyUid;
                statusBar()->showMessage(QStringLiteral("Abrindo o exame anterior da biblioteca para comparar..."), 8000);
                loadPaths(files);
                return true;
            }
        }
    }
    if (hanging::isMammoStudy(current) && series && series->modality == QLatin1String("MG")) {
        if (hanging::findPrior(current, m_studies, QStringLiteral("MG")))
            return applyMammoProtocol(current, 1);
    } else if (series) {
        if (!prior)
            prior = hanging::findPrior(current, m_studies, series->modality);
        if (prior) {
            const int index = m_active->index();
            const int count = m_active->imageCount();
            m_pages = {hanging::comparePage(current, series, prior)};
            m_pageIndex = 0;
            applyPage(m_pages[0]);
            const auto vps = visibleViewports();
            vps[0]->setIndex(index);
            // Posição relativa equivalente no anterior (estimativa até o alinhamento pela anatomia terminar)
            if (vps.size() > 1 && vps[1]->imageCount() > 0 && count > 1)
                vps[1]->setIndex(int(std::lround(double(index) / (count - 1) * (vps[1]->imageCount() - 1))));
            rebuildLinks();
            if (vps.size() > 1 && vps[1]->series())
                alignComparison(vps[0], vps[1]);
            return true;
        }
    }
    QMessageBox::information(this, QStringLiteral("Comparar"),
                             QStringLiteral("Nenhum exame anterior deste paciente está aberto nem na biblioteca.\n"
                                            "Abra também a pasta do exame anterior (Ctrl+O) ou baixe do PACS."));
    return false;
}

void MainWindow::alignComparison(Viewport* cur, Viewport* prior)
{
    if (!cur || !prior || !cur->series() || !prior->series() || !cur->series()->hasOrientation || !prior->series()->hasOrientation)
        return;
    const Vec3 n = cur->series()->normal.normalized();
    if (std::abs(prior->series()->normal.normalized().dot(n)) < 0.99)
        return;
    const SeriesPtr a = cur->series(), b = prior->series();
    statusBar()->showMessage(QStringLiteral("Alinhando o exame anterior pela anatomia..."));
    auto* watcher = new QFutureWatcher<align::Shift>(this);
    QPointer<Viewport> pc(cur), pp(prior);
    connect(watcher, &QFutureWatcher<align::Shift>::finished, this, [this, watcher, pc, pp, a, b, n]() {
        const align::Shift s = watcher->result();
        watcher->deleteLater();
        if (!pc || !pp || pc->series() != a || pp->series() != b)
            return;   // o usuário trocou as séries enquanto calculava
        const QLocale br(QLocale::Portuguese, QLocale::Brazil);
        if (s.ok && a->studyUid != b->studyUid)
            m_alignShifts.insert(a->studyUid + QLatin1Char('|') + b->studyUid, n * s.mm);
        if (s.ok) {
            double key = 0;
            if (pc->currentKey(n, key))
                pp->scrollToKey(n, key + s.mm);
            pinnedOffsets().remove(syncPair(pc, pp));   // o alinhamento novo substitui um ajuste anterior
            pinnedOffsets().remove(syncPair(pp, pc));
            rebuildLinks();
            statusBar()->showMessage(QStringLiteral("Anterior alinhado pela anatomia (deslocamento de %1 mm, encaixe de %2%). "
                                                    "Ctrl+Alt+K para ajustar à mão.")
                                         .arg(br.toString(s.mm, 'f', 0), br.toString(s.score * 100, 'f', 0)), 10000);
        } else {
            statusBar()->showMessage(QStringLiteral("Alinhamento automático incerto: role até a mesma anatomia usando "
                                                    "Ctrl+Alt+K (desliga e religa o vínculo)."), 12000);
        }
        emit comparisonAligned(s.ok, s.mm);
    });
    watcher->setFuture(QtConcurrent::run([a, b, n]() {
        const align::Profile pa = align::seriesProfile(*a, n), pb = align::seriesProfile(*b, n);
        return align::bestShift(pa, pb);
    }));
}

void MainWindow::toggleManualAlign()
{
    if (!m_manualAlign || m_sync) {
        m_manualAlign = true;
        setSync(false);
        statusBar()->showMessage(QStringLiteral("Vínculo desligado: role um dos quadros até a mesma anatomia do outro e "
                                                "pressione Ctrl+Alt+K de novo."), 30000);
    } else {
        syncFromCurrentSlices();
    }
}

// ---------------------------------------------------------------- fechar exame e layouts gravados

// Série separada à mão ("<uid>.sb2") que não está no exame: devolve o critério e a série de origem; -1 = não é o caso
static int splitBase(const StudyInfo& study, const QString& uid, SeriesPtr* base)
{
    static const QRegularExpression re(QStringLiteral("^(.+)\\.s([obtefr])\\d+$"));
    const QRegularExpressionMatch m = re.match(uid);
    if (!m.hasMatch())
        return -1;
    for (const SeriesPtr& s : study.series) {
        if (s->seriesUid == uid)
            return -1;
        if (s->seriesUid == m.captured(1))
            *base = s;
    }
    return *base ? int(QStringLiteral("obtefr").indexOf(m.captured(2))) + 1 : -1;
}

studylayout::Layout MainWindow::captureLayout(const QString& studyUid) const
{
    studylayout::Layout l;
    l.studyUid = studyUid;
    l.rows = m_maximized ? m_savedRows : m_rows;
    l.cols = m_maximized ? m_savedCols : m_cols;
    const bool restoring = m_restoring.studyUid == studyUid && m_restoring.rows == l.rows && m_restoring.cols == l.cols;
    for (int i = 0; i < l.rows * l.cols && i < m_viewports.size(); ++i) {
        const Viewport* v = m_viewports[i];
        studylayout::Cell c;
        if (v == m_active)
            l.active = i;
        if (!v->study() || !v->series()) {
            // quadro à espera de outro exame (ex.: o anterior que ainda não foi aberto): continua gravado
            if (restoring && !m_restoring.cells[size_t(i)].studyUid.isEmpty())
                c = m_restoring.cells[size_t(i)];
            l.cells.push_back(c);
            continue;
        }
        // reconstrução gravada que ainda está sendo montada: continua como estava
        const auto pending = std::find_if(m_pendingRecon.begin(), m_pendingRecon.end(), [&](const PendingRecon& p) {
            return p.viewport == v && p.source == v->series();
        });
        if (pending != m_pendingRecon.end())
            c = pending->cell;
        else {
            SeriesPtr s = v->series();
            mpr::Spec spec;
            if (mpr::parseSeries(s, &spec)) {   // grava a série de origem e o plano
                const VolumePtr vol = mpr::volume(spec.volumeId);
                Vec3 step;
                if (vol && mpr::planeAxes(spec.plane, &c.u, &c.v, &step)) {
                    c.reconPlane = mpr::isOblique(spec.plane) ? studylayout::kObliquePlane : int(spec.plane);
                    c.reverse = step.dot(c.u.cross(c.v)) < 0;
                } else if (vol) {
                    c.reconPlane = int(spec.plane);
                }
                c.reconMode = int(spec.mode);
                c.reconThickness = spec.thickness;
                s = vol ? vol->source : s;
            }
            // séries calculadas (mapa ADC, MPR curvo...) não existem ao reabrir: o quadro fica para as outras séries
            if (s->seriesUid.contains(QLatin1Char(':')) && !s->seriesUid.startsWith(QLatin1String("SEM-UID-SERIE:"))) {
                c = {};
                c.lost = true;
            } else {
                c.seriesUid = s->seriesUid;
                c.description = s->description;
                c.index = v->index();
                c.flipH = v->defaultFlipH();
                c.flipV = v->defaultFlipV();
                c.alignH = v->defaultAlignH();
            }
        }
        if (v->study()->studyUid != studyUid)
            c.studyUid = v->study()->studyUid;
        else
            c.studyUid.clear();
        l.cells.push_back(c);
    }
    return l;
}

StudyPtr MainWindow::studyByUid(const QString& studyUid) const
{
    for (const StudyPtr& s : m_studies)
        if (s->studyUid == studyUid)
            return s;
    return nullptr;
}

void MainWindow::saveLayoutOf(const QString& studyUid)
{
    // exame ainda em leitura e com quadros por restaurar: a tela está incompleta, não grava por cima
    if (m_secondary || m_closingAll || (m_loading && m_restoring.studyUid == studyUid))
        return;
    studylayout::save(captureLayout(studyUid));
}

void MainWindow::saveStudyLayouts()
{
    if (m_secondary)
        return;
    for (const StudyPtr& s : m_studies)
        saveLayoutOf(s->studyUid);
    studylayout::saveLastGrid(m_maximized ? m_savedRows : m_rows, m_maximized ? m_savedCols : m_cols);
}

bool MainWindow::restoreStudyLayout(const StudyPtr& study)
{
    studylayout::Layout l;
    if (m_secondary || !study || !studylayout::load(study->studyUid, &l))
        return false;
    if (!m_loading) {   // exame inteiro: se nada do que estava na tela existe, abre como exame novo
        const std::vector<SeriesPtr> found = studylayout::resolve(l, *study);
        const bool split = std::any_of(l.cells.begin(), l.cells.end(), [&](const studylayout::Cell& c) {
            SeriesPtr base;
            return c.studyUid.isEmpty() && splitBase(*study, c.seriesUid, &base) >= 0;
        });
        if (!split && std::none_of(found.begin(), found.end(), [](const SeriesPtr& s) { return bool(s); }))
            return false;
    }
    m_pages.clear();
    m_pageIndex = -1;
    m_links.clear();
    m_maximized = false;
    setLayoutGrid(l.rows, l.cols);
    const auto vps = visibleViewports();
    for (Viewport* v : vps) {
        v->setSeries(nullptr, nullptr);
        v->setCaption(QString());
    }
    m_restoring = l;
    m_restoredKeys.clear();
    m_pendingRecon.clear();
    if (!vps.isEmpty())
        setActive(vps[std::clamp(l.active, 0, int(vps.size()) - 1)]);
    if (m_loading) {   // as séries entram nos seus quadros conforme são lidas
        placeRestoredCells(false);
        return true;
    }
    return finishRestoredLayout();
}

void MainWindow::placeRestoredCells(bool complete)
{
    if (m_restoring.studyUid.isEmpty())
        return;
    const int rows = m_maximized ? m_savedRows : m_rows, cols = m_maximized ? m_savedCols : m_cols;
    if (rows != m_restoring.rows || cols != m_restoring.cols) {   // o usuário escolheu outro layout
        m_restoring = {};
        m_restoredKeys.clear();
        return;
    }
    QHash<QString, std::vector<SeriesPtr>> resolved;
    const bool wasSyncing = m_syncing;
    m_syncing = true;   // cada quadro volta à sua imagem, sem arrastar os outros
    for (int i = 0; i < int(m_restoring.cells.size()) && i < m_viewports.size(); ++i) {
        const studylayout::Cell& c = m_restoring.cells[size_t(i)];
        const QString owner = m_restoring.owner(c);
        const StudyPtr study = c.seriesUid.isEmpty() ? nullptr : studyByUid(owner);
        if (!study)
            continue;
        if (!resolved.contains(owner))
            resolved.insert(owner, studylayout::resolve(m_restoring, *study, !complete));
        const SeriesPtr s = resolved[owner][size_t(i)];
        if (!s)
            continue;
        Viewport* v = m_viewports[i];
        const bool recon = c.reconPlane >= 0;
        if (!v->series() && !m_restoredKeys.contains(i)) {
            v->setSeries(study, s, recon ? int(s->images.size()) / 2 : c.index);
            if (c.flipH || c.flipV || c.alignH)
                v->setDisplayDefaults(c.flipH, c.flipV, c.alignH);
            v->setCaption(QString());
        } else if (!recon && v->series() == s && v->index() != c.index && v->currentRef()
                   && v->currentRef()->key() == m_restoredKeys.value(i)) {
            v->setIndex(std::min(c.index, v->imageCount() - 1));   // a série tinha chegado incompleta
        } else {
            continue;   // já no lugar, ou o usuário trocou a série ou rolou
        }
        m_restoredKeys.insert(i, v->currentRef() ? v->currentRef()->key() : QString());
    }
    m_syncing = wasSyncing;
    rebuildLinks();
}

bool MainWindow::finishRestoredLayout()
{
    const StudyPtr study = m_restoring.studyUid.isEmpty() ? nullptr : studyByUid(m_restoring.studyUid);
    if (!study) {
        m_restoring = {};
        return false;
    }
    // sequências separadas à mão (Ctrl+F5): separa de novo pelo mesmo critério
    bool listChanged = false;
    for (const studylayout::Cell& c : m_restoring.cells) {
        const StudyPtr st = studyByUid(m_restoring.owner(c));
        SeriesPtr base;
        const int criterion = st ? splitBase(*st, c.seriesUid, &base) : -1;
        if (criterion < 0)
            continue;
        const std::vector<SeriesPtr> subs = seriessplit::split(*base, seriessplit::Criterion(criterion));
        auto pos = std::find(st->series.begin(), st->series.end(), base);
        st->series.insert(pos + 1, subs.begin(), subs.end());
        listChanged = listChanged || !subs.empty();
    }
    if (listChanged)
        m_browser->setStudies(m_studies);

    placeRestoredCells(true);
    if (m_restoring.studyUid.isEmpty())
        return false;   // o layout mudou durante a leitura
    const bool any = std::any_of(m_viewports.begin(), m_viewports.end(), [&](Viewport* v) { return v->study() == study && v->series(); });
    if (!any) {   // nada do que estava na tela existe mais (outro exame com o mesmo UID?)
        m_restoring = {};
        m_restoredKeys.clear();
        showNewStudy(study);
        return true;
    }
    QList<Viewport*> lost;
    bool waiting = false;
    for (int i = 0; i < int(m_restoring.cells.size()) && i < m_viewports.size(); ++i) {
        studylayout::Cell& c = m_restoring.cells[size_t(i)];
        Viewport* v = m_viewports[i];
        if (c.lost && c.studyUid.isEmpty())
            lost << v;
        const StudyPtr owner = studyByUid(m_restoring.owner(c));
        if (!owner) {
            waiting = waiting || !c.seriesUid.isEmpty();
            continue;
        }
        if (c.reconPlane >= 0 && v->series() && v->study() == owner && v->currentRef()
            && m_restoredKeys.value(i) == v->currentRef()->key())
            m_pendingRecon.push_back({v, owner, v->series(), c});
        c = {};   // resolvido
    }
    if (!lost.isEmpty())
        fillEmptyViewports(&lost);
    m_restoredKeys.clear();
    if (!waiting)
        m_restoring = {};
    statusBar()->showMessage(QStringLiteral("Distribuição dos quadros restaurada como estava ao fechar o exame"), 6000);
    restoreNextRecon();
    return true;
}

void MainWindow::restoreNextRecon()
{
    while (!m_pendingRecon.empty()) {
        const PendingRecon p = m_pendingRecon.front();
        if (!p.viewport || p.viewport->series() != p.source || !studyByUid(p.study->studyUid)) {
            m_pendingRecon.erase(m_pendingRecon.begin());   // o quadro mudou ou o exame foi fechado
            continue;
        }
        if (m_buildingVolume) {   // um volume por vez
            QTimer::singleShot(150, this, &MainWindow::restoreNextRecon);
            return;
        }
        const QString uid = p.source->seriesUid;
        withVolume(p.source, [this, p, uid](int id) {
            // todos os quadros desta série
            for (size_t i = 0; i < m_pendingRecon.size();) {
                const PendingRecon q = m_pendingRecon[i];
                if (q.source->seriesUid != uid) {
                    ++i;
                    continue;
                }
                m_pendingRecon.erase(m_pendingRecon.begin() + long(i));
                if (!q.viewport || q.viewport->series() != q.source)
                    continue;
                const mpr::Plane plane = q.cell.reconPlane == studylayout::kObliquePlane
                                             ? mpr::registerPlane(q.cell.u, q.cell.v, q.cell.reverse)
                                             : mpr::Plane(q.cell.reconPlane);
                const bool wasSyncing = m_syncing;
                m_syncing = true;
                replaceSeries(q.viewport, mpr::makeSeries(id, plane, mpr::Mode(q.cell.reconMode), q.cell.reconThickness));
                q.viewport->setIndex(std::clamp(q.cell.index, 0, std::max(0, q.viewport->imageCount() - 1)));
                m_syncing = wasSyncing;
            }
            rebuildLinks();
        });
        if (m_buildingVolume)   // continua quando este terminar (se falhar, o quadro fica com a série original)
            QTimer::singleShot(150, this, [this, uid]() { finishReconOf(uid); });
        else
            continue;
        return;
    }
}

void MainWindow::finishReconOf(const QString& seriesUid)
{
    if (m_buildingVolume) {
        QTimer::singleShot(150, this, [this, seriesUid]() { finishReconOf(seriesUid); });
        return;
    }
    m_pendingRecon.erase(std::remove_if(m_pendingRecon.begin(), m_pendingRecon.end(),
                                        [&](const PendingRecon& p) { return p.source->seriesUid == seriesUid; }),
                         m_pendingRecon.end());
    restoreNextRecon();
}

bool MainWindow::closeStudy(const QString& uidIn)
{
    QString uid = uidIn;
    if (uid.isEmpty() && m_active && m_active->study())
        uid = m_active->study()->studyUid;
    if (uid.isEmpty() && !m_studies.empty())
        uid = m_studies.front()->studyUid;
    const auto it = std::find_if(m_studies.begin(), m_studies.end(), [&](const StudyPtr& s) { return s->studyUid == uid; });
    if (it == m_studies.end())
        return false;
    const StudyPtr study = *it;
    if (m_maximized && m_active)
        toggleMaximize(m_active);
    if (!m_secondary) {
        saveLayoutOf(uid);
        studylayout::saveLastGrid(m_rows, m_cols);
    }
    if (m_report)
        m_report->saveDraft();
    if (!m_secondary)
        saveStudyMeasurements();
    for (MainWindow* w : s_windows) {
        for (Viewport* v : w->m_viewports)
            if (v->study() && v->study()->studyUid == uid) {
                v->setSeries(nullptr, nullptr);
                v->setCaption(QString());
            }
        w->m_studies.erase(std::remove_if(w->m_studies.begin(), w->m_studies.end(),
                                          [&](const StudyPtr& s) { return s->studyUid == uid; }),
                           w->m_studies.end());
        w->m_browser->setStudies(w->m_studies);
        w->m_pages.clear();
        w->m_pageIndex = -1;
        for (const SeriesPtr& s : study->series)   // memória das reconstruções deste exame
            if (w->m_volumes.contains(s->seriesUid))
                mpr::releaseVolume(w->m_volumes.take(s->seriesUid));
        if (w->m_protocolStudy == uid)
            w->m_protocolStudy.clear();
        if (w->m_restoring.studyUid == uid)
            w->m_restoring = {};
        w->m_pendingRecon.erase(std::remove_if(w->m_pendingRecon.begin(), w->m_pendingRecon.end(),
                                               [&](const PendingRecon& p) { return p.study->studyUid == uid; }),
                                w->m_pendingRecon.end());
        w->m_studyPaths.remove(uid);
        w->m_priorChecked.remove(uid);
        w->updateWindowTitle();
    }
    if (m_studies.empty()) {
        ImageCache::instance().clear();
        setActive(m_viewports[0]);
        showWelcome(true);
    } else {
        // o quadro ativo passa para um que ainda mostra exame
        for (Viewport* v : visibleViewports())
            if (v->study()) {
                setActive(v);
                break;
            }
    }
    rebuildLinks();
    if (m_report && m_report->isVisible())
        updateReportStudy();
    saveSession();
    statusBar()->showMessage(QStringLiteral("Exame fechado (a distribuição dos quadros fica gravada)"), 5000);
    return true;
}

void MainWindow::closeAllStudies()
{
    // grava tudo antes: ao fechar o primeiro, os quadros dele já sumiriam da distribuição dos outros
    saveStudyLayouts();
    m_closingAll = true;
    while (!m_studies.empty())
        if (!closeStudy(m_studies.front()->studyUid))
            break;
    m_closingAll = false;
}

std::vector<protocol::ScreenCell> MainWindow::screenCells(const StudyPtr& st, bool keepWindows) const
{
    const int rows = m_maximized ? m_savedRows : m_rows, cols = m_maximized ? m_savedCols : m_cols;
    std::vector<protocol::ScreenCell> cells;
    for (int i = 0; i < rows * cols && i < m_viewports.size(); ++i) {
        Viewport* v = m_viewports[i];
        protocol::ScreenCell c;
        if (v->study() == st && v->series()) {
            mpr::Spec spec;
            if (mpr::parseSeries(v->series(), &spec)) {   // reconstrução: grava a série de origem e como reconstruir
                const VolumePtr vol = mpr::volume(spec.volumeId);
                if (vol && vol->source) {
                    c.series = vol->source;
                    if (!mpr::isOblique(spec.plane)) {
                        c.reconPlane = int(spec.plane);
                        c.reconMode = int(spec.mode);
                        c.reconThickness = spec.thickness;
                    }
                }
            } else if (!v->series()->seriesUid.contains(QLatin1Char(':'))) {   // mapas calculados ficam de fora
                c.series = v->series();
            }
            if (c.series && keepWindows && v->windowAdjusted() && v->windowWidth() > 0) {
                c.hasWindow = true;
                c.windowCenter = v->windowCenter();
                c.windowWidth = v->windowWidth();
            }
        }
        cells.push_back(c);
    }
    return cells;
}

int MainWindow::saveLayoutAs(const QString& nameIn, bool autoApply, const QString& modality, const QString& studyTerms,
                             bool keepWindows)
{
    const StudyPtr st = m_active && m_active->study() ? m_active->study() : (m_studies.empty() ? nullptr : m_studies.front());
    if (!st)
        return -1;
    const int rows = m_maximized ? m_savedRows : m_rows, cols = m_maximized ? m_savedCols : m_cols;
    const QString name = nameIn.trimmed().isEmpty() ? QStringLiteral("Layout %1 × %2").arg(rows).arg(cols) : nameIn.trimmed();
    ViewProtocol p = protocol::fromScreen(name, *st, rows, cols, screenCells(st, keepWindows));
    p.autoApply = autoApply;
    if (!modality.isNull())
        p.modality = modality.trimmed().toUpper();
    if (!studyTerms.isNull())
        p.studyTerms = studyTerms.trimmed();
    auto& list = appSettings().viewProtocols;
    int index = -1;
    for (int i = 0; i < int(list.size()); ++i)
        if (list[size_t(i)].name.compare(name, Qt::CaseInsensitive) == 0)
            index = i;
    if (index >= 0) {
        list[size_t(index)] = p;
    } else {
        list.push_back(p);
        index = int(list.size()) - 1;
    }
    appSettings().save();
    return index;
}

std::function<bool(QDialog&)> MainWindow::s_saveProtocolHook;

void MainWindow::saveLayoutDialog()
{
    const QString title = QStringLiteral("Salvar a tela como protocolo de visualização");
    if (m_studies.empty()) {
        QMessageBox::information(this, title, QStringLiteral("Abra um exame e distribua as séries nos quadros primeiro."));
        return;
    }
    const StudyPtr st = m_active && m_active->study() ? m_active->study() : m_studies.front();
    const bool ct = st->modalities.contains(QStringLiteral("CT"));
    const int rows = m_maximized ? m_savedRows : m_rows, cols = m_maximized ? m_savedCols : m_cols;
    QDialog dlg(this);
    dlg.setObjectName(QStringLiteral("salvarProtocolo"));
    dlg.setWindowTitle(title);
    auto* form = new QFormLayout(&dlg);
    auto* name = new QLineEdit(st->studyDescription.trimmed().isEmpty() ? QStringLiteral("Meu protocolo") : st->studyDescription.trimmed());
    name->setObjectName(QStringLiteral("nomeLayout"));
    const ViewProtocol base = protocol::fromScreen(QString(), *st, rows, cols, screenCells(st, true));
    auto* modality = new QLineEdit(base.modality);
    modality->setObjectName(QStringLiteral("modalidade"));
    modality->setToolTip(QStringLiteral("CT, MR... Vazio = qualquer modalidade"));
    auto* terms = new QLineEdit(base.studyTerms);
    terms->setObjectName(QStringLiteral("termosEstudo"));
    terms->setPlaceholderText(QStringLiteral("ex.: cranio;encefalo (vazio = qualquer exame da modalidade)"));
    terms->setToolTip(QStringLiteral("Palavras da descrição do estudo ou da região, separadas por ponto e vírgula. "
                                     "Basta uma aparecer para o exame ser do mesmo tipo."));
    auto* aut = new QCheckBox(QStringLiteral("Aplicar sozinho ao abrir exames do mesmo tipo"));
    aut->setObjectName(QStringLiteral("automatico"));
    aut->setChecked(true);
    auto* windows = new QCheckBox(QStringLiteral("Guardar a janela ajustada de cada quadro"));
    windows->setObjectName(QStringLiteral("guardarJanela"));
    windows->setToolTip(QStringLiteral("Recomendado na TC (unidades Hounsfield). Na RM a janela varia de um exame para outro."));
    windows->setChecked(ct);
    auto* preview = new QLabel;
    preview->setObjectName(QStringLiteral("resumoQuadros"));
    preview->setWordWrap(true);
    preview->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto updatePreview = [this, st, rows, cols, windows, preview]() {
        const ViewProtocol p = protocol::fromScreen(QString(), *st, rows, cols, screenCells(st, windows->isChecked()));
        QStringList lines;
        for (size_t i = 0; i < p.cells.size(); ++i)
            lines << QStringLiteral("%1. %2").arg(i + 1).arg(p.cells[i].seriesTerms.isEmpty() && p.cells[i].plane.isEmpty()
                                                                ? QStringLiteral("(vazio: recebe outra série do exame)")
                                                                : protocol::describeSlot(p.cells[i]));
        preview->setText(QStringLiteral("Grade %1 × %2. Em cada quadro, a série de descrição igual ou parecida e do "
                                        "mesmo plano; reconstruções são refeitas na série equivalente:\n")
                             .arg(rows).arg(cols) + lines.join(QLatin1Char('\n')));
    };
    updatePreview();
    connect(windows, &QCheckBox::toggled, &dlg, updatePreview);
    auto* box = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    form->addRow(QStringLiteral("Nome:"), name);
    form->addRow(QStringLiteral("Modalidade:"), modality);
    form->addRow(QStringLiteral("Tipo de exame:"), terms);
    form->addRow(aut);
    form->addRow(windows);
    form->addRow(preview);
    form->addRow(new QLabel(QStringLiteral("Para aplicar à mão: Protocolos › Aplicar protocolo ao exame. Para editar: "
                                           "Protocolos › Protocolos de visualização.")));
    form->addRow(box);
    connect(box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    const bool ok = s_saveProtocolHook ? s_saveProtocolHook(dlg) : dlg.exec() == QDialog::Accepted;
    if (!ok)
        return;
    const auto& list = appSettings().viewProtocols;
    for (const ViewProtocol& p : list)
        if (p.name.compare(name->text().trimmed(), Qt::CaseInsensitive) == 0
            && QMessageBox::question(this, title, QStringLiteral("Já existe um protocolo chamado \"%1\". Substituir?").arg(p.name))
                   != QMessageBox::Yes)
            return;
    if (saveLayoutAs(name->text(), aut->isChecked(), modality->text(), terms->text(), windows->isChecked()) >= 0)
        statusBar()->showMessage(QStringLiteral("Protocolo \"%1\" salvo: será aplicado aos exames do mesmo tipo")
                                     .arg(name->text().trimmed()), 6000);
}

QStringList MainWindow::studyFilesForExport(bool activeSeriesOnly) const
{
    QStringList files;
    const StudyPtr st = m_active && m_active->study() ? m_active->study() : (m_studies.empty() ? nullptr : m_studies.front());
    if (!st)
        return files;
    QSet<QString> seen;
    for (const SeriesPtr& s : st->series) {
        if (s->seriesUid.contains(QLatin1Char(':')))   // calculadas (MPR, mapas): não são arquivos
            continue;
        if (activeSeriesOnly && (!m_active || m_active->series() != s))
            continue;
        for (const ImageRef& r : s->images)
            if (!seen.contains(r.filePath) && QFileInfo::exists(r.filePath)) {
                seen.insert(r.filePath);
                files << r.filePath;
            }
    }
    return files;
}

void MainWindow::exportAnonymizedDialog()
{
    const StudyPtr st = m_active && m_active->study() ? m_active->study() : (m_studies.empty() ? nullptr : m_studies.front());
    if (!st) {
        QMessageBox::information(this, QStringLiteral("Exportar anonimizado"), QStringLiteral("Abra um exame primeiro."));
        return;
    }
    QDialog dlg(this);
    dlg.setObjectName(QStringLiteral("exportarAnonimizado"));
    dlg.setWindowTitle(QStringLiteral("Exportar exame anonimizado"));
    auto* form = new QFormLayout(&dlg);
    auto* name = new QLineEdit(QStringLiteral("ANONIMO"));
    auto* id = new QLineEdit(QStringLiteral("ANON"));
    auto* onlySeries = new QCheckBox(QStringLiteral("Somente a série do quadro ativo"));
    auto* keepDates = new QCheckBox(QStringLiteral("Manter as datas do exame (a data de nascimento sempre sai)"));
    keepDates->setChecked(true);
    auto* privateTags = new QCheckBox(QStringLiteral("Remover campos privados do fabricante"));
    privateTags->setChecked(true);
    QSettings s;
    auto* dirEdit = new QLineEdit(s.value(QStringLiteral("anonimizado/pasta"),
                                          QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).toString());
    auto* browse = new QPushButton(QStringLiteral("Escolher..."));
    auto* dirRow = new QHBoxLayout;
    dirRow->addWidget(dirEdit);
    dirRow->addWidget(browse);
    connect(browse, &QPushButton::clicked, &dlg, [&]() {
        const QString d = QFileDialog::getExistingDirectory(&dlg, QStringLiteral("Pasta de destino"), dirEdit->text());
        if (!d.isEmpty())
            dirEdit->setText(d);
    });
    auto* warn = new QLabel(QStringLiteral("Nome, ID, nascimento, instituição e médicos são trocados ou apagados, e os UIDs são refeitos. "
                                           "Texto gravado na própria imagem (comum em ultrassom e capturas de tela) <b>não</b> é removido: "
                                           "confira antes de compartilhar."));
    warn->setWordWrap(true);
    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    box->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Exportar"));
    form->addRow(QStringLiteral("Nome no lugar do paciente:"), name);
    form->addRow(QStringLiteral("ID:"), id);
    form->addRow(onlySeries);
    form->addRow(keepDates);
    form->addRow(privateTags);
    form->addRow(QStringLiteral("Pasta:"), dirRow);
    form->addRow(warn);
    form->addRow(box);
    connect(box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted || dirEdit->text().trimmed().isEmpty())
        return;
    s.setValue(QStringLiteral("anonimizado/pasta"), dirEdit->text().trimmed());
    anonymize::Options opt;
    opt.patientName = name->text().trimmed().isEmpty() ? QStringLiteral("ANONIMO") : name->text().trimmed();
    opt.patientId = id->text().trimmed().isEmpty() ? opt.patientName.left(16) : id->text().trimmed();
    opt.keepDates = keepDates->isChecked();
    opt.removePrivateTags = privateTags->isChecked();
    const QStringList files = studyFilesForExport(onlySeries->isChecked());
    if (files.isEmpty()) {
        QMessageBox::information(this, dlg.windowTitle(), QStringLiteral("Nenhum arquivo DICOM para exportar."));
        return;
    }
    const QString outDir = QDir(dirEdit->text().trimmed())
                               .filePath(QStringLiteral("anonimo_") + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss")));
    auto progress = std::make_shared<std::atomic<int>>(0);
    auto* pd = new QProgressDialog(QStringLiteral("Exportando cópia anonimizada..."), QString(), 0, int(files.size()), this);
    pd->setWindowModality(Qt::WindowModal);
    pd->setMinimumDuration(300);
    auto* timer = new QTimer(pd);
    connect(timer, &QTimer::timeout, pd, [pd, progress]() { pd->setValue(progress->load()); });
    timer->start(100);
    auto* watcher = new QFutureWatcher<anonymize::Result>(this);
    connect(watcher, &QFutureWatcher<anonymize::Result>::finished, this, [this, watcher, pd, outDir]() {
        const anonymize::Result r = watcher->result();
        watcher->deleteLater();
        pd->deleteLater();
        statusBar()->showMessage(QStringLiteral("%1 arquivo(s) anonimizado(s) em %2").arg(r.written).arg(QDir::toNativeSeparators(outDir)), 15000);
        if (r.failed)
            QMessageBox::warning(this, QStringLiteral("Exportar anonimizado"), r.errors.mid(0, 10).join(QLatin1Char('\n')));
        emit anonymizedExported(outDir, r.written);
    });
    watcher->setFuture(QtConcurrent::run([files, outDir, opt, progress]() {
        return anonymize::anonymizeFiles(files, outDir, opt, progress.get());
    }));
}

void MainWindow::saveSession()
{
    if (m_secondary)
        return;
    QJsonArray studies;
    for (const StudyPtr& st : m_studies) {
        const QStringList paths = m_studyPaths.value(st->studyUid);
        if (paths.isEmpty())
            continue;
        studies.append(QJsonObject{{QStringLiteral("uid"), st->studyUid}, {QStringLiteral("caminhos"), QJsonArray::fromStringList(paths)}});
        saveLayoutOf(st->studyUid);   // a distribuição dos quadros volta junto
    }
    QJsonObject o;
    o[QStringLiteral("exames")] = studies;
    o[QStringLiteral("ativo")] = m_active && m_active->study() ? m_active->study()->studyUid : QString();
    o[QStringLiteral("medidas")] = measure::toJson(MeasurementStore::all());
    o[QStringLiteral("gravado")] = QDateTime::currentDateTime().toString(Qt::ISODate);
    session::write(o);
}

bool MainWindow::offerRecovery(bool ask)
{
    const bool crashed = session::wasRunning();
    const QJsonObject o = session::read();
    session::markRunning(true);
    if (!crashed || m_secondary)
        return false;
    QStringList paths;
    for (const QJsonValue& v : o.value(QStringLiteral("exames")).toArray())
        for (const QJsonValue& p : v.toObject().value(QStringLiteral("caminhos")).toArray())
            if (!paths.contains(p.toString()) && QFileInfo::exists(p.toString()))
                paths << p.toString();
    if (paths.isEmpty())
        return false;
    const QVector<Measurement> meas = measure::fromJson(o.value(QStringLiteral("medidas")).toArray());
    if (ask) {
        QMessageBox box(QMessageBox::Question, QStringLiteral("Recuperar"),
                        QStringLiteral("O Natila Dicom Viewer foi fechado de forma inesperada.\n\n"
                                       "Reabrir os %1 exame(s) que estavam abertos, com a distribuição dos quadros e as %2 medida(s)? "
                                       "O rascunho do laudo também volta ao abrir o laudo.")
                            .arg(o.value(QStringLiteral("exames")).toArray().size()).arg(meas.size()),
                        QMessageBox::Yes | QMessageBox::No, this);
        box.button(QMessageBox::Yes)->setText(QStringLiteral("Reabrir"));
        box.button(QMessageBox::No)->setText(QStringLiteral("Começar do zero"));
        if (box.exec() != QMessageBox::Yes) {
            session::clear();
            return false;
        }
    }
    for (const Measurement& m : meas)
        MeasurementStore::add(m.imageKey, m);
    loadPaths(paths);
    return true;
}

// ---------------------------------------------------------------- medidas com o mesmo nome entre exames

StudyPtr MainWindow::studyForKey(const QString& imageKey) const
{
    for (MainWindow* w : s_windows)
        for (const StudyPtr& st : w->m_studies)
            for (const SeriesPtr& s : st->series)
                for (const ImageRef& r : s->images)
                    if (r.key() == imageKey)
                        return st;
    return nullptr;
}

bool MainWindow::recordFor(const Measurement& m, mmatch::Record* rec, StudyPtr* study) const
{
    if (m.diametersMm.empty() || m.pts.isEmpty())
        return false;
    SeriesPtr series;
    StudyPtr st;
    const ImageRef* ref = nullptr;
    for (MainWindow* w : s_windows)
        for (const StudyPtr& s0 : w->m_studies)
            for (const SeriesPtr& s : s0->series)
                for (const ImageRef& r : s->images)
                    if (!ref && r.key() == m.imageKey) {
                        ref = &r;
                        series = s;
                        st = s0;
                    }
    if (!ref)
        return false;
    rec->seq = m.seq;
    rec->name = m.name;
    rec->type = int(m.type);
    rec->diametersMm = m.diametersMm;
    rec->summary = m.summary.join(QStringLiteral("; "));
    rec->context = m.context;
    rec->series = series->description;
    rec->hasCenter = false;
    if (const ImagePtr img = ImageCache::instance().get(*ref); img && img->hasPosition && img->hasOrientation) {
        QPointF c;
        for (const QPointF& p : m.pts)
            c += p;
        c /= m.pts.size();
        rec->center = img->position + img->rowDir * ((c.x() - 0.5) * img->spacingX) +
                      img->colDir * ((c.y() - 0.5) * img->spacingY);
        if (m.spatial)
            rec->center = (m.w0 + m.w1) * 0.5;
        rec->hasCenter = true;
    }
    if (study)
        *study = st;
    return true;
}

bool MainWindow::priorRecords(const StudyPtr& study, mmatch::StudyRecords* prior, Vec3* shift) const
{
    const QString key = mmatch::patientKey(study->patientId, study->patientName, study->patientBirthDate);
    const auto list = mmatch::priorStudies(key, study->studyDate, study->studyUid);
    if (list.isEmpty())
        return false;
    *prior = list.front();
    *shift = m_alignShifts.value(study->studyUid + QLatin1Char('|') + prior->studyUid);
    return true;
}

void MainWindow::matchNewMeasurements()
{
    m_matchQueued = false;
    bool changed = false;
    // o anterior aberto e medido nesta sessão precisa estar gravado antes de comparar
    const QVector<Measurement> pending = MeasurementStore::all();
    if (std::any_of(pending.begin(), pending.end(),
                    [&](const Measurement& m) { return !m.diametersMm.empty() && !m_matchedSeq.contains(m.seq); }))
        saveStudyMeasurements();
    for (const Measurement& m : pending) {
        if (m.diametersMm.empty() || m_matchedSeq.contains(m.seq))
            continue;
        m_matchedSeq.insert(m.seq);
        if (!m.name.isEmpty())
            continue;   // já tem nome (ex.: recuperada após travamento)
        mmatch::Record rec;
        StudyPtr study;
        if (!recordFor(m, &rec, &study) || !rec.hasCenter)
            continue;
        mmatch::StudyRecords prior;
        Vec3 shift;
        if (!priorRecords(study, &prior, &shift))
            continue;
        // nomes já usados neste exame não são sugeridos de novo
        QStringList used;
        for (const Measurement& o : MeasurementStore::all())
            if (!o.name.isEmpty() && studyForKey(o.imageKey) == study)
                used << o.name;
        for (const mmatch::Candidate& c : mmatch::candidates(rec, prior, shift)) {
            mmatch::Record pr = prior.records[c.index];
            if (!pr.name.isEmpty() && used.contains(pr.name))
                continue;
            if (pr.name.isEmpty()) {   // a medida do anterior ganha nome agora
                QStringList all = used;
                for (const mmatch::Record& r : prior.records)
                    all << r.name;
                pr.name = mmatch::nextName(all);
                mmatch::renameRecord(prior.studyUid, c.index, pr.name);
                // anterior aberto e medido nesta sessão: a medida dele também recebe o nome
                if (m_measuredStudies.contains(prior.studyUid))
                    if (Measurement* pm = MeasurementStore::bySeq(pr.seq);
                        pm && studyForKey(pm->imageKey) && studyForKey(pm->imageKey)->studyUid == prior.studyUid)
                        pm->name = pr.name;
            }
            if (Measurement* target = MeasurementStore::bySeq(m.seq)) {
                target->name = pr.name;
                target->priorText = mmatch::priorText(rec, pr, prior.studyDate);
                changed = true;
                statusBar()->showMessage(QStringLiteral("Medida ligada a \"%1\" do exame anterior (%2). "
                                                        "Botão direito na lista de medidas para trocar.")
                                             .arg(pr.name, target->priorText), 10000);
            }
            break;
        }
    }
    if (changed) {
        emit MeasurementNotifier::instance().changed();
        Viewport::updateAll();
    }
}

QStringList MainWindow::nameSuggestions(const Measurement& m) const
{
    QStringList out, used;
    mmatch::Record rec;
    StudyPtr study;
    if (!recordFor(m, &rec, &study))
        return {mmatch::nextName({})};
    for (const Measurement& o : MeasurementStore::all())
        if (!o.name.isEmpty() && o.seq != m.seq && studyForKey(o.imageKey) == study)
            used << o.name;
    mmatch::StudyRecords prior;
    Vec3 shift;
    QStringList priorNames;
    if (priorRecords(study, &prior, &shift)) {
        for (const mmatch::Candidate& c : mmatch::candidates(rec, prior, shift, 80))
            if (!prior.records[c.index].name.isEmpty() && !used.contains(prior.records[c.index].name))
                out << prior.records[c.index].name;
        for (const mmatch::Record& r : prior.records)   // os outros nomes do anterior
            if (!r.name.isEmpty() && !out.contains(r.name) && !used.contains(r.name))
                out << r.name;
        for (const mmatch::Record& r : prior.records)
            priorNames << r.name;
    }
    const QString fresh = mmatch::nextName(used + priorNames);
    if (!out.contains(fresh))
        out << fresh;
    out.removeDuplicates();
    return out;
}

bool MainWindow::nameMeasurement(quint64 seq, const QString& nameIn)
{
    Measurement* m = MeasurementStore::bySeq(seq);
    if (!m)
        return false;
    const QString name = nameIn.trimmed();
    m->name = name;
    m->priorText.clear();
    m_matchedSeq.insert(seq);
    mmatch::Record rec;
    StudyPtr study;
    if (!name.isEmpty() && recordFor(*m, &rec, &study)) {
        mmatch::StudyRecords prior;
        Vec3 shift;
        if (priorRecords(study, &prior, &shift))
            for (const mmatch::Record& r : prior.records)
                if (r.name.compare(name, Qt::CaseInsensitive) == 0) {
                    m->priorText = mmatch::priorText(rec, r, prior.studyDate);
                    break;
                }
    }
    emit MeasurementNotifier::instance().changed();
    Viewport::updateAll();
    return true;
}

void MainWindow::saveStudyMeasurements()
{
    if (m_secondary)
        return;
    const QVector<Measurement> all = MeasurementStore::all();
    for (const StudyPtr& st : m_studies) {
        mmatch::StudyRecords sr;
        sr.studyUid = st->studyUid;
        sr.patientKey = mmatch::patientKey(st->patientId, st->patientName, st->patientBirthDate);
        sr.studyDate = st->studyDate;
        sr.description = st->studyDescription;
        for (const Measurement& m : all) {
            mmatch::Record rec;
            StudyPtr owner;
            if (recordFor(m, &rec, &owner) && owner == st)
                sr.records << rec;
        }
        if (!sr.records.isEmpty())
            m_measuredStudies.insert(st->studyUid);
        else if (!m_measuredStudies.contains(st->studyUid))
            continue;   // não apaga o que foi gravado em outra vez que o exame foi aberto
        mmatch::save(sr);
    }
}

ImagePtr MainWindow::imageForKey(const QString& imageKey) const
{
    for (MainWindow* w : s_windows)
        for (const StudyPtr& st : w->m_studies)
            for (const SeriesPtr& s : st->series)
                for (const ImageRef& r : s->images)
                    if (r.key() == imageKey)
                        return ImageCache::instance().get(r);
    return nullptr;
}

void MainWindow::openRoiStats()
{
    if (!m_roiDialog) {
        m_roiDialog = new RoiDialog([this](const QString& key) { return imageForKey(key); },
                                    [this](const Measurement& m) { return propagateRoi(m); }, this);
        connect(m_roiDialog, &RoiDialog::insertIntoReport, this, [this](const QString& text) {
            openReport();
            if (m_report)
                m_report->insertText(text);
        });
        connect(m_roiDialog, &RoiDialog::washoutRequested, this, [this](double pre, double portal, double delayed) {
            openCalculators();
            if (m_calculators)
                m_calculators->setWashoutValues(pre, portal, delayed);
        });
    }
    m_roiDialog->refresh();
    m_roiDialog->show();
    m_roiDialog->raise();
}

int MainWindow::propagateRoi(const Measurement& roi)
{
    if (!measure::isRoi(roi.type) || roi.pts.size() < 2)
        return 0;
    // de onde a ROI veio
    StudyPtr study;
    SeriesPtr source;
    for (const StudyPtr& st : m_studies)
        for (const SeriesPtr& s : st->series)
            for (const ImageRef& r : s->images)
                if (r.key() == roi.imageKey) {
                    study = st;
                    source = s;
                }
    const ImagePtr src = imageForKey(roi.imageKey);
    if (!study || !src || !src->hasOrientation || !src->hasPosition || !src->hasSpacing)
        return 0;
    const Vec3 n = src->rowDir.cross(src->colDir).normalized();
    auto toWorld = [&](const QPointF& p) {
        return src->position + src->rowDir * (p.x() * src->spacingX) + src->colDir * (p.y() * src->spacingY);
    };
    QPointF center;
    for (const QPointF& p : roi.pts)
        center += p / double(roi.pts.size());
    const Vec3 c = toWorld(center);
    int added = 0;
    for (const SeriesPtr& s : study->series) {
        if (s == source || s->seriesUid.contains(QLatin1Char(':')) || !s->hasOrientation)
            continue;
        if (s->frameOfReferenceUid.isEmpty() || s->frameOfReferenceUid != source->frameOfReferenceUid)
            continue;
        if (std::abs(s->normal.normalized().dot(n)) < 0.99)   // outro plano
            continue;
        // imagem mais próxima do centro da ROI ao longo da normal
        int best = -1;
        double bestDist = 1e9;
        for (int i = 0; i < int(s->images.size()); ++i) {
            const ImageRef& r = s->images[size_t(i)];
            if (!r.hasPosition)
                continue;
            const double d = std::abs((r.position - c).dot(n));
            if (d < bestDist) {
                bestDist = d;
                best = i;
            }
        }
        if (best < 0 || bestDist > 10.0)
            continue;
        const ImageRef& ref = s->images[size_t(best)];
        const ImagePtr dst = ImageCache::instance().get(ref);
        if (!dst || !dst->hasOrientation || !dst->hasPosition || !dst->hasSpacing)
            continue;
        Measurement m(roi.type, {});
        for (const QPointF& p : roi.pts) {
            const Vec3 d = toWorld(p) - dst->position;
            m.pts << QPointF(d.dot(dst->rowDir) / dst->spacingX, d.dot(dst->colDir) / dst->spacingY);
        }
        // já existe a mesma ROI ali? (copiar duas vezes não duplica)
        bool dup = false;
        for (const Measurement& e : MeasurementStore::forImage(ref.key()))
            if (e.type == m.type && e.pts.size() == m.pts.size()
                && QLineF(e.pts[0], m.pts[0]).length() < 1.0 && QLineF(e.pts.last(), m.pts.last()).length() < 1.0)
                dup = true;
        if (dup)
            continue;
        m.context = QStringLiteral("S%1 Im %2").arg(s->seriesNumber).arg(best + 1);
        if (!s->description.isEmpty())
            m.context += QStringLiteral(" (") + s->description + QLatin1Char(')');
        m.summary = measure::describe(m, *dst);
        MeasurementStore::add(ref.key(), m);
        ++added;
    }
    for (Viewport* v : m_viewports)
        v->update();
    return added;
}

void MainWindow::openRecist()
{
    const StudyPtr st = m_active && m_active->study() ? m_active->study() : (m_studies.empty() ? nullptr : m_studies.front());
    if (!st) {
        QMessageBox::information(this, QStringLiteral("RECIST"), QStringLiteral("Abra um exame primeiro."));
        return;
    }
    if (!m_recist) {
        m_recist = new RecistDialog(this);
        m_recist->setLastMeasurementProvider([](bool node) {
            const QVector<Measurement> all = MeasurementStore::all();
            for (auto it = all.rbegin(); it != all.rend(); ++it) {
                if (it->diametersMm.empty())
                    continue;
                const auto [mn, mx] = std::minmax_element(it->diametersMm.begin(), it->diametersMm.end());
                // linfonodo: eixo curto (o menor dos eixos da bidimensional); lesão: maior diâmetro
                return node && it->diametersMm.size() >= 2 ? *mn : *mx;
            }
            return std::nan("");
        });
        connect(m_recist, &RecistDialog::insertIntoReport, this, [this](const QString& text) {
            openReport();
            if (m_report)
                m_report->insertText(text);
        });
    }
    const QString key = st->patientId.trimmed().isEmpty() ? st->patientName.trimmed() : st->patientId.trimmed();
    m_recist->setPatient(key, dicomutil::formatPersonName(st->patientName));
    m_recist->setCurrentStudy(st->studyUid, st->studyDate);
    m_recist->show();
    m_recist->raise();
}

void MainWindow::setSync(bool on)
{
    if (on && !m_sync)
        clearOffsets(true);   // entre exames sem referência comum, religar fixa a posição atual
    m_sync = on;
    if (m_syncAction && m_syncAction->isChecked() != on)
        m_syncAction->setChecked(on);
    for (MainWindow* w : s_windows)   // vale para todas as janelas
        if (w != this && w->m_sync != on)
            w->setSync(on);
    rebuildLinks();
    statusBar()->showMessage(on ? QStringLiteral("Sincronização ligada") : QStringLiteral("Sincronização desligada"), 2000);
}

QVector<Viewport*> MainWindow::syncViewports() const
{
    QVector<Viewport*> out = visibleViewports();
    for (MainWindow* w : s_windows)
        if (w != this && w->isVisible())
            out += w->visibleViewports();
    return out;
}

void MainWindow::rebuildLinks()
{
    for (MainWindow* w : s_windows)
        w->rebuildLinksLocal();
    updateSyncNotes();
}

void MainWindow::rebuildLinksLocal()
{
    m_links.clear();
    if (!m_sync)
        return;
    const auto own = visibleViewports();
    const auto vps = syncViewports();
    for (Viewport* a : own) {
        for (Viewport* b : vps) {
            if (a == b || !a->series() || !b->series() || !a->series()->hasOrientation || !b->series()->hasOrientation)
                continue;
            const QString& fa = a->series()->frameOfReferenceUid;
            const QString& fb = b->series()->frameOfReferenceUid;
            if (!fa.isEmpty() && fa == fb)
                continue; // mesma referência: sincronismo por posição absoluta
            const Vec3 n = b->series()->normal;
            if (std::abs(a->series()->normal.dot(n)) < 0.99 || a->imageCount() < 2 || b->imageCount() < 2)
                continue;
            double ka, kb;
            if (a->currentKey(n, ka) && b->currentKey(n, kb)) {
                const auto pin = pinnedOffsets().constFind(syncPair(a, b));   // ajuste à mão vale mesmo se o layout mudou
                m_links.push_back({a, b, n, pin != pinnedOffsets().constEnd() ? pin->dot(n) : kb - ka});
            }
        }
    }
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

MainWindow* MainWindow::openNewWindow()
{
    auto* w = new MainWindow(nullptr, true);
    w->m_sync = m_sync;
    w->m_syncWindow = m_syncWindow;
    w->m_syncZoom = m_syncZoom;
    if (w->m_syncAction)
        w->m_syncAction->setChecked(m_sync);
    if (w->m_syncWindowAction)
        w->m_syncWindowAction->setChecked(m_syncWindow);
    if (w->m_syncZoomAction)
        w->m_syncZoomAction->setChecked(m_syncZoom);
    w->setButtonTool(Qt::LeftButton, m_tool);
    // Em outra tela, se houver
    const QList<QScreen*> screens = QGuiApplication::screens();
    QScreen* here = screen();
    for (QScreen* sc : screens)
        if (sc != here) {
            w->setGeometry(sc->availableGeometry());
            break;
        }
    if (!m_studies.empty()) {
        w->onIndexed(m_studies);
        // Mostra a próxima série (a primeira costuma estar nesta janela)
        const StudyPtr st = m_active && m_active->study() ? m_active->study() : m_studies.front();
        const SeriesPtr cur = m_active ? m_active->series() : nullptr;
        for (const SeriesPtr& s : st->series)
            if (s != cur && !s->seriesUid.contains(QLatin1Char(':'))) {
                w->activeViewport()->setSeries(st, s, int(s->images.size()) / 2);
                break;
            }
    }
    w->show();
    if (screens.size() > 1)
        w->showMaximized();
    rebuildLinks();
    w->statusBar()->showMessage(QStringLiteral("Nova janela: arraste-a para a outra tela. Com a sincronização ligada, "
                                               "rolagem, janela e zoom acompanham as outras janelas."), 8000);
    return w;
}

void MainWindow::closeEvent(QCloseEvent* e)
{
    if (m_secondary) {
        QMainWindow::closeEvent(e);
        return;
    }
    saveStudyLayouts();
    saveStudyMeasurements();
    QSettings s;
    s.setValue(QStringLiteral("geometry"), saveGeometry());
    s.setValue(QStringLiteral("windowState"), saveState());
    if (m_studyBrowser)
        m_studyBrowser->close();
    for (MainWindow* w : s_windows)   // fechar a janela principal fecha as extras
        if (w != this && w->m_secondary)
            w->close();
    QMainWindow::closeEvent(e);
    launchInstaller();   // atualização baixada: instala ao fechar
}

// ---------------------------------------------------------------- atualização automática

update::Updater* MainWindow::updater()
{
    if (!m_updater) {
        m_updater = new update::Updater(this);
        m_updater->setCurrentVersion(QCoreApplication::applicationVersion());
    }
    return m_updater;
}

void MainWindow::checkForUpdates(bool manual)
{
    update::Updater* u = updater();
    if (u->busy()) {
        if (manual)
            statusBar()->showMessage(QStringLiteral("Atualização em andamento..."), 5000);
        return;
    }
    if (!m_pendingInstaller.isEmpty() && QFile::exists(m_pendingInstaller)) {
        if (manual)
            emit updateReady(m_pendingInstaller, QStringLiteral("A versão %1 já foi baixada.").arg(m_pendingVersion));
        return;
    }
    statusBar()->showMessage(QStringLiteral("Procurando atualizações..."), 5000);
    auto conn = std::make_shared<QMetaObject::Connection>();
    *conn = connect(u, &update::Updater::checked, this, [this, u, manual, conn](bool newer, const update::Release& r, const QString& err) {
        disconnect(*conn);
        QSettings().setValue(QStringLiteral("atualizacao/ultimaVerificacao"), QDateTime::currentDateTime());
        if (!err.isEmpty() || !newer) {
            const QString msg = !err.isEmpty() ? QStringLiteral("Não foi possível procurar atualizações: %1").arg(err)
                                               : QStringLiteral("O Natila Dicom Viewer está atualizado (versão %1).").arg(u->currentVersion());
            statusBar()->showMessage(msg, 8000);
            if (manual && QGuiApplication::platformName() != QLatin1String("offscreen"))
                QMessageBox::information(this, QStringLiteral("Atualizações"), msg);
            emit updateReady({}, msg);
            return;
        }
#ifndef Q_OS_WIN
        if (!u->property("permitirSemWindows").toBool()) {   // o instalador é só para Windows
            const QString msg = QStringLiteral("Há uma versão nova (%1) em %2").arg(r.version, r.pageUrl);
            statusBar()->showMessage(msg, 10000);
            emit updateReady({}, msg);
            return;
        }
#endif
        statusBar()->showMessage(QStringLiteral("Baixando a versão %1 do Natila Dicom Viewer...").arg(r.version));
        auto c2 = std::make_shared<QMetaObject::Connection>();
        auto c3 = std::make_shared<QMetaObject::Connection>();
        *c3 = connect(u, &update::Updater::progress, this, [this, r](qint64 got, qint64 total) {
            if (total > 0)
                statusBar()->showMessage(QStringLiteral("Baixando a versão %1 do Natila Dicom Viewer... %2%").arg(r.version).arg(100 * got / total));
        });
        *c2 = connect(u, &update::Updater::downloaded, this, [this, r, manual, c2, c3](const QString& path, const QString& derr) {
            disconnect(*c2);
            disconnect(*c3);
            if (!derr.isEmpty()) {
                statusBar()->showMessage(derr, 10000);
                if (manual && QGuiApplication::platformName() != QLatin1String("offscreen"))
                    QMessageBox::warning(this, QStringLiteral("Atualizações"), derr);
                emit updateReady({}, derr);
                return;
            }
            m_pendingInstaller = path;
            m_pendingVersion = r.version;
            statusBar()->showMessage(QStringLiteral("Versão %1 pronta: será instalada ao fechar o programa.").arg(r.version), 15000);
            QString notes = r.notes.trimmed();
            if (notes.size() > 1500)
                notes = notes.left(1500) + QStringLiteral("\n...");
            if (QGuiApplication::platformName() != QLatin1String("offscreen")) {
                auto* box = new QMessageBox(QMessageBox::Information, QStringLiteral("Atualização do Natila Dicom Viewer"),
                                            QStringLiteral("A versão %1 do Natila Dicom Viewer foi baixada e conferida (você usa a %2).\n\n"
                                                           "Ela será instalada automaticamente ao fechar o programa. Licença, "
                                                           "configurações, protocolos e exames são mantidos.")
                                                .arg(r.version, QCoreApplication::applicationVersion()),
                                            QMessageBox::NoButton, this);
                box->setObjectName(QStringLiteral("avisoAtualizacao"));
                box->setDetailedText(notes);
                QPushButton* now = box->addButton(QStringLiteral("Instalar agora (reabre o programa)"), QMessageBox::AcceptRole);
                box->addButton(QStringLiteral("Instalar ao fechar"), QMessageBox::RejectRole);
                box->setAttribute(Qt::WA_DeleteOnClose);
                box->setWindowModality(Qt::NonModal);
                connect(box, &QMessageBox::buttonClicked, this, [this, now](QAbstractButton* b) {
                    if (b == now)
                        installUpdateNow();
                });
                box->show();
            }
            emit updateReady(path, QStringLiteral("Versão %1 pronta para instalar.").arg(r.version));
        });
        u->download(r);
    });
    u->check();
}

void MainWindow::installUpdateNow()
{
    if (m_pendingInstaller.isEmpty())
        return;
    m_updateRelaunch = true;
    close();   // grava sessão, medidas e layout; o instalador abre o programa de novo ao terminar
}

void MainWindow::launchInstaller()
{
    if (m_installerLaunched || m_pendingInstaller.isEmpty() || !QFile::exists(m_pendingInstaller))
        return;
    m_installerLaunched = true;
#ifdef Q_OS_WIN
    // instalação para todos os usuários (Arquivos de Programas) continua assim; senão, por usuário, sem administrador
    const QString appDir = QDir::cleanPath(QCoreApplication::applicationDirPath()).toLower();
    bool allUsers = false;
    for (const char* var : {"ProgramFiles", "ProgramW6432", "ProgramFiles(x86)"}) {
        const QString pf = QDir::cleanPath(qEnvironmentVariable(var)).toLower();
        if (!pf.isEmpty() && appDir.startsWith(pf))
            allUsers = true;
    }
    QProcess::startDetached(m_pendingInstaller, update::installerArguments(allUsers, m_updateRelaunch));
#endif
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

QString MainWindow::labelVertebraAt(Viewport* v, const Vec3& p, const QString& name)
{
    if (!v || !v->study())
        return {};
    const QString uid = v->study()->studyUid;
    const vertebra::Label l = name.isEmpty()
                                  ? vertebra::add(uid, p, appSettings().vertebraStart, appSettings().vertebraDirection)
                                  : vertebra::addNamed(uid, p, name);
    Viewport::updateAll();
    const QString nextName = vertebra::next(l.name, appSettings().vertebraDirection);
    statusBar()->showMessage(QStringLiteral("Vértebra %1 marcada.%2 Ctrl+clique apaga um rótulo.")
                                 .arg(l.name, nextName.isEmpty() ? QString() : QStringLiteral(" Próximo clique: ") + nextName + QLatin1Char('.')),
                             6000);
    return l.name;
}

void MainWindow::editVertebraOptions()
{
    bool ok = false;
    const QStringList dirs{QStringLiteral("descendo (para os pés)"), QStringLiteral("subindo (para a cabeça)")};
    const QString start = QInputDialog::getItem(this, QStringLiteral("Contador de vértebras"),
                                                QStringLiteral("Rótulo do 1º clique em cada exame:"), vertebra::sequence(),
                                                std::max(0, vertebra::indexOf(appSettings().vertebraStart)), false, &ok);
    if (!ok)
        return;
    const QString dir = QInputDialog::getItem(this, QStringLiteral("Contador de vértebras"),
                                              QStringLiteral("Sentido dos próximos cliques:"), dirs,
                                              appSettings().vertebraDirection >= 0 ? 0 : 1, false, &ok);
    if (!ok)
        return;
    appSettings().vertebraStart = start;
    appSettings().vertebraDirection = dir == dirs[0] ? 1 : -1;
    appSettings().save();
}

bool MainWindow::addKeyImage(Viewport* v)
{
    if (!v)
        v = m_active;
    if (!v || !v->currentImage()) {
        statusBar()->showMessage(QStringLiteral("Nenhuma imagem no quadro ativo."), 4000);
        return false;
    }
    KeyImage k;
    k.image = v->grab().toImage();
    if (const ImageRef* ref = v->currentRef())
        k.imageKey = ref->key();
    const SeriesPtr se = v->series();
    k.context = QStringLiteral("S%1 Im %2").arg(se ? se->seriesNumber : 0).arg(v->index() + 1);
    if (se && !se->description.isEmpty())
        k.context += QStringLiteral(" (") + se->description + QLatin1Char(')');
    if (const StudyPtr st = v->study())
        k.studyInfo = dicomutil::formatDate(st->studyDate) +
                      (st->studyDescription.isEmpty() ? QString() : QStringLiteral(" · ") + st->studyDescription);
    KeyImageStore::instance().add(k);
    statusBar()->showMessage(QStringLiteral("Imagem-chave %1 guardada (%2). Copie na coluna de medidas.")
                                 .arg(KeyImageStore::instance().all().size())
                                 .arg(k.context),
                             5000);
    return true;
}

bool MainWindow::exportSeriesVideo(const QString& path, video::Format format, double fps, int first, int last,
                                   bool pingPong, QString* error)
{
    Viewport* v = m_active;
    if (!v || v->imageCount() == 0) {
        if (error)
            *error = QStringLiteral("Nenhuma série no quadro ativo.");
        return false;
    }
    first = std::clamp(first, 0, v->imageCount() - 1);
    last = std::clamp(last, 0, v->imageCount() - 1);
    if (last < first)
        std::swap(first, last);
    std::vector<int> order;
    for (int i = first; i <= last; ++i)
        order.push_back(i);
    if (pingPong)
        for (int i = last - 1; i > first; --i)
            order.push_back(i);
    const bool playing = v->isPlaying();
    if (playing)
        v->toggleCine();
    const int keep = v->index();
    video::Writer writer;
    QString err;
    bool ok = writer.open(path, format, v->size(), fps, &err);
    QProgressDialog progress(QStringLiteral("Gravando o vídeo..."), QStringLiteral("Cancelar"), 0, int(order.size()), this);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(500);
    for (size_t k = 0; ok && k < order.size(); ++k) {
        v->setIndex(order[k]);
        ok = writer.addFrame(v->grab().toImage());
        if (!ok)
            err = QStringLiteral("Falha ao gravar o quadro %1.").arg(k + 1);
        progress.setValue(int(k + 1));
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        if (progress.wasCanceled()) {
            ok = false;
            err = QStringLiteral("Cancelado.");
        }
    }
    if (writer.isOpen()) {
        QString closeErr;
        if (!writer.close(&closeErr) && ok) {
            ok = false;
            err = closeErr;
        }
    }
    v->setIndex(keep);
    if (playing)
        v->toggleCine();
    if (!ok) {
        QFile::remove(path);
        if (error)
            *error = err;
    }
    return ok;
}

void MainWindow::exportVideoDialog()
{
    if (!m_active || m_active->imageCount() == 0) {
        QMessageBox::information(this, QStringLiteral("Exportar vídeo"), QStringLiteral("Abra uma série no quadro ativo."));
        return;
    }
    const SeriesPtr s = m_active->series();
    QString base = s && !s->description.isEmpty() ? s->description : QStringLiteral("serie");
    base.replace(QRegularExpression(QStringLiteral("[^\\w\\- ]")), QStringLiteral("_"));
    VideoExportDialog dlg(VideoExportDialog::Source::Series, m_active->imageCount(), m_active->index(),
                          m_active->cineFps(), base.trimmed(), this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    const VideoOptions o = dlg.options();
    QString err;
    if (exportSeriesVideo(o.path, o.format, o.fps, o.first, o.last, o.pingPong, &err))
        statusBar()->showMessage(QStringLiteral("Vídeo gravado: %1").arg(QDir::toNativeSeparators(o.path)), 10000);
    else if (err != QStringLiteral("Cancelado."))
        QMessageBox::warning(this, QStringLiteral("Exportar vídeo"), err);
}

void MainWindow::copySelection()
{
    if (m_active && m_active->copySelectedMeasurement()) {
        // a imagem também vai, para colar fora do programa
        copyImage();
        statusBar()->showMessage(QStringLiteral("Imagem do quadro copiada (cole no Word, e-mail...). Medida copiada: "
                                                "Ctrl+V cola em outra imagem ou quadro"), 6000);
        return;
    }
    copyImage();
}

bool MainWindow::pasteMeasurement()
{
    if (!MeasurementStore::clipboard()) {
        statusBar()->showMessage(QStringLiteral("Nenhuma medida copiada: selecione uma medida e use Ctrl+C"), 4000);
        return false;
    }
    if (!m_active || !m_active->pasteMeasurement()) {
        statusBar()->showMessage(QStringLiteral("Colar medida: abra uma imagem no quadro (distância 3D: só em cortes com posição)"), 4000);
        return false;
    }
    statusBar()->showMessage(QStringLiteral("Medida colada"), 3000);
    return true;
}

void MainWindow::copyImage()
{
    if (m_active && m_active->currentImage()) {
        QApplication::clipboard()->setImage(m_active->snapshot());
        statusBar()->showMessage(QStringLiteral("Imagem do quadro copiada: cole (Ctrl+V) no Word, e-mail ou outro programa"), 5000);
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

// Data de compilação (__DATE__ = "Dec  4 2026") em DD/MM/AAAA
QString MainWindow::buildDate()
{
#ifdef LV_BUILD_DATE
    return QStringLiteral(LV_BUILD_DATE);
#else
    const QDate d = QLocale::c().toDate(QString::fromLatin1(__DATE__).simplified(), QStringLiteral("MMM d yyyy"));
    return d.isValid() ? d.toString(QStringLiteral("dd/MM/yyyy")) : QString::fromLatin1(__DATE__);
#endif
}

QString MainWindow::aboutText()
{
    const QString version = QCoreApplication::applicationVersion().isEmpty() ? QStringLiteral("(desenvolvimento)")
                                                                              : QCoreApplication::applicationVersion();
    return QStringLiteral(
               "<h2 style='margin-bottom:2px'>Natila Dicom Viewer</h2>"
               "<p style='margin-top:0'>Visualizador DICOM para laudo</p>"
               "<p><b>Versão:</b> %1<br><b>Data da versão:</b> %2</p>"
               "<p><b>Desenvolvedor:</b> %3<br>"
               "<b>Código-fonte:</b> <a href='https://github.com/paulosecundo/laudoviewer'>github.com/paulosecundo/laudoviewer</a></p>"
               "<p>Feito com Qt %4, DCMTK e OpenJPEG.</p>"
               "<p><b>Licença:</b> %5</p>"
               "<p style='color:#e0a040'>Uso não médico: o programa não é dispositivo médico e não tem registro na "
               "ANVISA. Não use para diagnóstico ou laudo; confira medidas e valores.</p>")
        .arg(version, buildDate(), QString::fromUtf8(kDeveloperCredit), QString::fromLatin1(qVersion()),
             license::current().message().toHtmlEscaped());
}

void MainWindow::showAbout()
{
    QMessageBox box(this);
    box.setWindowTitle(QStringLiteral("Sobre o Natila Dicom Viewer"));
    box.setTextFormat(Qt::RichText);
    box.setText(aboutText());
    box.setIconPixmap(QApplication::windowIcon().pixmap(96, 96));
    box.setTextInteractionFlags(Qt::TextBrowserInteraction);
    box.exec();
}

void MainWindow::showShortcuts()
{
    QMessageBox::information(this, QStringLiteral("Atalhos"), QStringLiteral(
        "<b>Mouse</b><br>"
        "Esquerdo: ferramenta ativa (padrão: janela/nível)<br>"
        "Shift + esquerdo: janela/nível<br>"
        "Meio: mover &nbsp;|&nbsp; Direito: zoom (clique direito num ícone da barra troca a ferramenta do botão direito)<br>"
        "Roda: rolar cortes &nbsp;|&nbsp; Ctrl + roda: zoom<br>"
        "Duplo clique: só este quadro, ajustado e centralizado / volta ao layout · clique direito simples: trocar a série<br>"
        "Arrastar a ponta de uma medida: ajustar<br><br>"
        "<b>Ferramentas</b> (atalhos padrão; troque em Arquivo › Atalhos de teclado)<br>"
        "W janela/nível · G rolar imagens · P mover · Z zoom · D distância · A ângulo · C Cobb<br>"
        "E elipse · B retângulo · X sonda · S seta · Q bidimensional · L lupa · Y polígono · U polilinha · Shift+V vértebras<br>"
        "Del apaga medida sob o cursor · Ctrl+Del apaga todas · Esc cancela<br><br>"
        "<b>Protocolos</b><br>"
        "M mamografia 4 incidências · K comparar com anterior · N / Shift+N página seguinte / anterior<br><br>"
        "<b>Imagem</b><br>"
        "0 janela original · 1–9 presets de TC<br>"
        "I inverter · R restaurar · H/V espelhar · . , girar<br>"
        "↑↓ PgUp PgDn Home End navegar · Espaço cine · + − velocidade<br>"
        "F maximizar · F11 tela cheia · Ctrl+Shift+N nova janela (segunda tela) · T tags DICOM · O textos<br>"
        "Ctrl+L sincronizar rolagem · Ctrl+Alt+D a partir dos cortes atuais · Alt+roda só este quadro · Ctrl+Shift+W janela · Ctrl+Shift+Z zoom · Ctrl+, configurações<br>"
        "Ctrl+F pesquisar séries · Ctrl+C copiar a imagem do quadro (e a medida selecionada) · Ctrl+V colar medida · Shift+arrastar zoom · Ctrl+arrastar mover · Ctrl+E exportar · Ctrl+K imagem-chave<br><br>"
        "<b>Reconstrução:</b> Shift+A/C/S axial, coronal, sagital no quadro · Shift+O original · Ctrl+M / Ctrl+Shift+M MPR em 3 planos · J cruz (arrastar uma linha colorida: oblíquo; Alt+0 restaura) · Shift+B pivotar o plano do quadro em torno de um ponto · Ctrl+R volume 3D · Ctrl+Shift+A mapa ADC · Ctrl+Shift+C curva de realce da ROI · Ctrl+Shift+S subtração · Ctrl+Shift+D mapas do dinâmico · Alt+1 fino · Alt+2 MIP · Alt+3 MinIP · "
        "Alt+4 média · [ ] espessura · Ctrl+Shift+V volumetria hepática · Shift+L medir lesão (automático) · Ctrl+Shift+L ajustar a lesão<br><br>"
        "<b>Banco e rede:</b> Ctrl+B banco de exames · Ctrl+I importar pasta/CD · Ctrl+Shift+F consultar PACS"));
}

// ---------------------------------------------------------------- sincronismo de janela e zoom

void MainWindow::setSyncWindow(bool on)
{
    m_syncWindow = on;
    if (m_syncWindowAction && m_syncWindowAction->isChecked() != on)
        m_syncWindowAction->setChecked(on);
    for (MainWindow* w : s_windows)
        if (w != this && w->m_syncWindow != on)
            w->setSyncWindow(on);
}

void MainWindow::setSyncZoom(bool on)
{
    m_syncZoom = on;
    if (m_syncZoomAction && m_syncZoomAction->isChecked() != on)
        m_syncZoomAction->setChecked(on);
    for (MainWindow* w : s_windows)
        if (w != this && w->m_syncZoom != on)
            w->setSyncZoom(on);
}

void MainWindow::onWindowChanged(Viewport* v)
{
    if (!m_syncWindow || m_syncing || !v->series() || !v->currentImage() || v->currentImage()->isColor)
        return;
    m_syncing = true;
    for (Viewport* o : syncViewports()) {
        if (o == v || !o->series() || !o->currentImage() || o->currentImage()->isColor)
            continue;
        if (o->series()->modality == v->series()->modality)
            o->setWindow(v->windowCenter(), v->windowWidth());
    }
    m_syncing = false;
}

void MainWindow::onViewChanged(Viewport* v)
{
    if (!m_syncZoom || m_syncing || !v->currentImage())
        return;
    m_syncing = true;
    const ImagePtr vi = v->currentImage();
    for (Viewport* o : syncViewports()) {
        if (o == v || !o->currentImage())
            continue;
        // Só entre séries do mesmo plano (axial com axial, coronal com coronal...): zoom de um axial não vale
        // para um sagital, que tem outro campo de visão
        const ImagePtr oi = o->currentImage();
        if (!orient::samePlane(vi->hasOrientation, vi->rowDir, vi->colDir, oi->hasOrientation, oi->rowDir, oi->colDir))
            continue;
        // Mesmo ponto da imagem no centro, qualquer que seja o tamanho do quadro; espelhado entre mamas direita/esquerda
        o->followView(*v, v->alignH() * o->alignH() < 0);
    }
    m_syncing = false;
}

// ---------------------------------------------------------------- configurações e medidas

void MainWindow::rebuildWindowMenu()
{
    m_windowMenu->clear();
    m_windowMenu->addAction(QStringLiteral("Original do DICOM (0)"), this, [this]() { applyPreset(-1); });
    const auto& presets = appSettings().ctPresets;
    for (int i = 0; i < int(presets.size()); ++i) {
        const auto& p = presets[i];
        m_windowMenu->addAction(QStringLiteral("%1  (W %2 / L %3)  [%4]").arg(p.name).arg(p.width).arg(p.center).arg(i + 1),
                                this, [this, i]() { applyPreset(i); });
    }
    // painéis da janela (também em Visualizar)
    m_windowMenu->addSection(QStringLiteral("Painéis"));
    for (QAction* a : {m_toggleToolbarAction, m_toggleSeriesAction, m_toggleMeasAction})
        if (a)
            m_windowMenu->addAction(a);
}

void MainWindow::openSettings()
{
    SettingsDialog dlg(appSettings(), this, m_active ? m_active->currentImage() : nullptr);
    if (dlg.exec() != QDialog::Accepted)
        return;
    const AppSettings before = appSettings();
    appSettings() = dlg.result();
    appSettings().save();
    if (before.effectiveLibraryDir() != appSettings().effectiveLibraryDir()) {
        openDatabase();
    } else if (m_server && m_server->isListening()
               && (before.localAeTitle != appSettings().localAeTitle || before.localPort != appSettings().localPort)) {
        QString err;
        if (!m_server->startServer(appSettings().localAeTitle, appSettings().localPort, &err))
            QMessageBox::warning(this, QStringLiteral("Recebimento DICOM"), err);
        updateServerIndicator();
    } else if (m_server && !m_server->isListening() && appSettings().serverAutoStart && !before.serverAutoStart) {
        QString err;
        if (!m_server->startServer(appSettings().localAeTitle, appSettings().localPort, &err))
            QMessageBox::warning(this, QStringLiteral("Recebimento DICOM"), err);
        updateServerIndicator();
    }
    if (m_studyBrowser)
        m_studyBrowser->updateServerStatus();
    ImageCache::instance().setBudgetBytes(size_t(appSettings().cacheMb) * 1024 * 1024);
    setSyncWindow(appSettings().syncWindowDefault);
    setSyncZoom(appSettings().syncZoomDefault);
    rebuildWindowMenu();
    for (MainWindow* w : s_windows)
        for (Viewport* v : w->m_viewports)
            v->update();
    statusBar()->showMessage(QStringLiteral("Configurações salvas"), 3000);
}

void MainWindow::goToImage(const QString& imageKey)
{
    QVector<Viewport*> order = visibleViewports();
    if (m_active)
        order.prepend(m_active);
    for (Viewport* v : order) {
        if (!v->series())
            continue;
        for (int i = 0; i < v->imageCount(); ++i)
            if (v->series()->images[i].key() == imageKey) {
                setActive(v);
                v->setIndex(i);
                return;
            }
    }
    // Série não está na tela: abre no viewport ativo
    for (const StudyPtr& st : m_studies)
        for (const SeriesPtr& s : st->series)
            for (int i = 0; i < int(s->images.size()); ++i)
                if (s->images[i].key() == imageKey && m_active) {
                    m_active->setSeries(st, s, i);
                    return;
                }
}

void MainWindow::openCalculators(const QString& name)
{
    if (!m_calculators) {
        m_calculators = new CalculatorDialog(this);
        connect(m_calculators, &CalculatorDialog::insertIntoReport, this, [this](const QString& text) {
            openReport();
            m_report->insertText(text);
        });
    }
    // medida mais recente com diâmetros (distância ou bidimensional)
    std::vector<double> last;
    const QVector<Measurement> all = MeasurementStore::all();
    for (auto it = all.crbegin(); it != all.crend(); ++it)
        if (!it->diametersMm.empty()) {
            last = it->diametersMm;
            break;
        }
    m_calculators->setLastMeasurement(last);
    if (!name.isEmpty())
        m_calculators->showCalculator(name);
    m_calculators->show();
    m_calculators->raise();
    m_calculators->activateWindow();
}

bool MainWindow::openCurvedMpr()
{
    Viewport* v = m_active;
    const ImagePtr img = v ? v->currentImage() : nullptr;
    if (!v || !img || !v->series()) {
        statusBar()->showMessage(QStringLiteral("MPR curvo: abra uma série de TC ou RM."), 8000);
        return false;
    }
    // último polígono aberto da imagem mostrada no quadro ativo
    const Measurement* path = nullptr;
    const QVector<Measurement>& list = MeasurementStore::forImage(v->currentImageKey());
    for (auto it = list.crbegin(); it != list.crend(); ++it)
        if (it->type == Tool::Polyline && it->pts.size() >= 2) {
            path = &*it;
            break;
        }
    if (!path || !img->hasOrientation || !img->hasPosition || !img->hasSpacing) {
        const QString msg = QStringLiteral("Desenhe o trajeto (vaso, ureter, colédoco, coluna) com o Polígono aberto "
                                           "(tecla U) numa imagem axial, coronal, sagital ou de reconstrução, e use "
                                           "Reconstrução › MPR curvo (Ctrl+Shift+U) de novo.");
        statusBar()->showMessage(msg, 12000);
        if (!qEnvironmentVariableIsSet("LV_SEM_DIALOGOS"))
            QMessageBox::information(this, QStringLiteral("MPR curvo"), msg);
        return false;
    }
    // trajeto em mm: a mesma curva suave desenhada na tela
    std::vector<Vec3> world;
    for (const QPointF& q : measure::smoothPath(path->pts, false, 8))
        world.push_back(img->position + img->rowDir * (q.x() * img->spacingX) + img->colDir * (q.y() * img->spacingY));
    const Vec3 normal = img->rowDir.cross(img->colDir).normalized();
    const StudyPtr study = v->study();
    const double wc = v->windowCenter(), ww = v->windowWidth();
    auto show = [this, v, world, normal, study, wc, ww](int volumeId) {
        const int cid = cpr::registerCurve(volumeId, world, normal, 40.0);
        const SeriesPtr s = cid > 0 ? cpr::makeSeries(cid) : nullptr;
        if (!s) {
            statusBar()->showMessage(QStringLiteral("MPR curvo: trajeto curto demais (mínimo de 5 mm)."), 8000);
            return;
        }
        if (study) {
            study->series.push_back(s);
            m_browser->setStudies(m_studies);
        }
        // mostra ao lado do quadro do desenho
        QVector<Viewport*> vps = visibleViewports();
        if (vps.size() < 2) {
            chooseLayout(1, 2);
            vps = visibleViewports();
        }
        Viewport* target = nullptr;
        for (Viewport* x : vps)
            if (x != v) {
                target = x;
                break;
            }
        if (!target)
            target = v;
        target->setDisplayDefaults(false, false, 0);
        target->setCaption(QString());
        target->setSeries(study, s, 0);
        target->setWindow(wc, ww);
        setActive(target);
        statusBar()->showMessage(QStringLiteral("MPR curvo: role as imagens para girar o corte em torno do trajeto "
                                                "(10° por imagem). Distâncias ao longo e através do trajeto são reais."),
                                 15000);
        emit curvedMprReady(s->seriesUid);
    };
    mpr::Spec spec;
    if (mpr::parseSeries(v->series(), &spec)) {
        show(spec.volumeId);
        return true;
    }
    withVolume(v->series(), show);
    return true;
}

void MainWindow::updateReportStudy()
{
    if (!m_report)
        return;
    const StudyPtr st = m_active ? m_active->study() : nullptr;
    report::Context c;
    if (st) {
        c.patientName = st->patientName;
        c.patientId = st->patientId;
        c.age = dicomutil::formatAge(st->patientBirthDate, st->studyDate);
        c.sex = st->patientSex;
        c.birthDate = dicomutil::formatDate(st->patientBirthDate);
        c.studyDate = dicomutil::formatDate(st->studyDate);
        c.studyDescription = st->studyDescription;
        c.institution = st->institution;
        c.modality = m_active->series() ? m_active->series()->modality : st->modalities.value(0);
        if (c.modality == QLatin1String("CR") || c.modality == QLatin1String("DX"))
            c.modality = QStringLiteral("DX");
    }
    m_report->setStudy(st ? st->studyUid : QString(), c);
}

void MainWindow::openReport()
{
    if (!m_report) {
        m_report = new ReportEditor(this);
        m_report->setMeasurementsProvider([this]() { return m_measPanel ? m_measPanel->reportText() : QString(); });
        m_report->setKeyImagesProvider([]() {
            QVector<QPair<QString, QImage>> out;
            for (const KeyImage& k : KeyImageStore::instance().all())
                out.push_back({k.context, k.image});
            return out;
        });
    }
    updateReportStudy();
    m_report->show();
    m_report->raise();
    m_report->activateWindow();
}
