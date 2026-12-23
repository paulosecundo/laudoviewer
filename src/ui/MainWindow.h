#pragma once
#include "core/HeadAlign.h"
#include "core/StudyLayout.h"
#include "core/MeasureMatch.h"
#include "core/VideoWriter.h"
#include "Viewport.h"
#include "core/GuidedMeasure.h"
#include "core/Updater.h"
#include "ToolbarDialog.h"
#include <QPointer>
#include <QFuture>
#include <limits>
#include <QMainWindow>
#include <QHash>
#include <QSet>
#include <functional>
#include <QVector>
#include <atomic>
#include <memory>
#include "Measurement.h"
#include "core/Mpr.h"
#include "core/ImageCache.h"
#include "core/DicomModel.h"
#include "core/HangingProtocol.h"
#include "core/Settings.h"
#include "ShortcutDialog.h"
#include <QKeySequence>
#include <map>
#include <vector>

class QGridLayout;
class QLabel;
class QActionGroup;
class MeasurementPanel;
class QMenu;
class QToolBar;
class QTabWidget;
class QToolButton;
class QDockWidget;
class QAction;
class SeriesBrowser;
class StoreServer;
class StudyBrowser;
class StudyDatabase;
class Viewport;
class Volume3DWindow;
class EnhancementCurveDialog;

#include <QDoubleSpinBox>
class QSlider;

class SlabSpinBox : public QDoubleSpinBox {
    Q_OBJECT
public:
    explicit SlabSpinBox(QWidget* parent = nullptr);
    void stepBy(int steps) override;
};

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    // secondary = janela extra (Janela › Nova janela): mostra os mesmos exames, sem banco nem servidor próprios
    explicit MainWindow(QWidget* parent = nullptr, bool secondary = false);
    MainWindow* mprWindow() const { return m_mprWindow; }   // janela separada do MPR (nullptr se fechada)
    bool isMprWindow() const { return m_isMprWindow; }
    // Abre outra janela com os exames desta (para a segunda tela). A rolagem, a janela/nível e o zoom
    // sincronizados valem entre todas as janelas.
    MainWindow* openNewWindow();
    static QList<MainWindow*> windows();
    bool isSecondary() const { return m_secondary; }
    ~MainWindow() override;

    void loadPaths(const QStringList& paths);
    void setLayoutGrid(int rows, int cols);
    // Layout escolhido pelo usuário: também preenche os quadros novos com as séries que não estão na tela
    void chooseLayout(int rows, int cols);
    // Ferramenta de cada botão do mouse (esquerdo = setTool). Também: clique direito num ícone de ferramenta.
    void setButtonTool(Qt::MouseButton button, Tool t);
    Tool buttonTool(Qt::MouseButton button) const;
    // Reconstrução do quadro ativo (botão da barra): plano, modo (fino, média, MIP, MinIP) e espessura
    QToolBar* reconToolbar() const { return m_reconBar; }
    void setReconPlane(int plane);          // mpr::Plane; Original volta à série adquirida quando fino
    // Separa as sequências agrupadas na série do quadro ativo (seriessplit::Criterion; 0 = automático) e abre cada
    // uma num quadro novo, acrescentado ao layout aberto. Devolve quantas séries foram abertas (0 = nada a separar).
    int separateSequences(int criterion = 0);
    void setReconMode(int mode);            // -1 = corte fino; senão mpr::Mode
    void setReconThickness(double mm);      // 0 = corte fino
    QMenu* reconMenu() const { return m_reconMenu; }
    int layoutRows() const { return m_rows; }
    int layoutCols() const { return m_cols; }
    class LayoutPicker* layoutPicker() const { return m_layoutPicker; }
    void setTool(Tool t);
    Viewport* activeViewport() const { return m_active; }
    QVector<Viewport*> visibleViewports() const;
    const std::vector<StudyPtr>& studies() const { return m_studies; }
    bool findSeries(const QString& uid, StudyPtr& study, SeriesPtr& series) const;

    // Hanging protocols
    bool applyMammoProtocol(const StudyPtr& study, int startPage = 0);
    // Comparação com o exame anterior (K): priorUid vazio = o mais recente. Se o anterior não estiver aberto, procura
    // na biblioteca (mesmo paciente) e abre. Alinha os cortes pela anatomia (perfil do corpo) e sincroniza a rolagem.
    bool compareWithPrior(const QString& priorUid = {});
    struct PriorEntry { QString studyUid, date, description, modalities; bool open = false; };
    QVector<PriorEntry> priorCandidates() const;   // exames anteriores do paciente (abertos e na biblioteca)
    void alignComparison(Viewport* current, Viewport* prior);
    // Rolagem sincronizada com ajuste manual: guarda a diferença atual entre os cortes dos quadros e liga a sincronização
    void syncFromCurrentSlices();
    void resetSyncOffsets();                       // volta à posição real (mesmo exame) nos quadros à vista
    // Troca dois quadros de lugar (arrastar pelo canto superior esquerdo); b pode ser de outra janela
    bool swapViewports(Viewport* a, Viewport* b);
    void toggleManualAlign();                      // Ctrl+Alt+K: desliga o vínculo; de novo, religa na posição atual
    // Fecha o exame (vazio = o do quadro ativo) sem fechar o programa; grava a distribuição dos quadros para reabrir
    // igual. Sem exames abertos, volta à tela inicial.
    bool closeStudy(const QString& studyUid = {});
    void closeAllStudies();
    // Layout salvo com nome (vários): grade e série de cada quadro, aplicável a outros exames. Devolve o índice.
    // Grava a tela (grade, série de cada quadro, reconstruções e, se keepWindows, a janela ajustada) como protocolo de
    // visualização. modality/studyTerms nulos = os do exame (modalidade e palavras-chave da descrição).
    int saveLayoutAs(const QString& name, bool autoApply, const QString& modality = QString(),
                     const QString& studyTerms = QString(), bool keepWindows = false);
    void saveLayoutDialog();
    // Testes: no lugar de exec() do diálogo "Salvar a tela como protocolo" (true = salvar)
    static std::function<bool(QDialog&)> s_saveProtocolHook;
    // Cópia anonimizada do exame do quadro ativo (ou só da série ativa) em outDir; os originais não mudam
    QStringList studyFilesForExport(bool activeSeriesOnly) const;
    void exportAnonymizedDialog();
    // Limpeza da biblioteca (Configurações › apagar exames com mais de N dias). Exames abertos ficam.
    int cleanLibraryNow();
    // Estatísticas das ROIs (Ctrl+Shift+R) e cópia de uma ROI para as outras séries do exame no mesmo lugar
    void openRoiStats();
    class RoiDialog* roiDialog() const { return m_roiDialog; }
    int propagateRoi(const Measurement& roi);
    // Acompanhamento de lesões por RECIST 1.1 / mRECIST do paciente do quadro ativo (Ctrl+Alt+R)
    void openRecist();
    class RecistDialog* recistDialog() const { return m_recist; }
    ImagePtr imageForKey(const QString& imageKey) const;
    // Recuperação após travamento: grava a sessão (exames, medidas, layout) e, se a última execução não terminou
    // normalmente, oferece reabrir. ask=false reabre sem perguntar. Devolve true se começou a reabrir.
    void saveSession();
    // Medidas com o mesmo nome entre exames: gravação por exame, sugestão da lesão correspondente do anterior
    void saveStudyMeasurements();
    // Vídeo do quadro ativo (imagens first..last como estão na tela); ida e volta repete de trás para frente
    bool exportSeriesVideo(const QString& path, video::Format format, double fps, int first, int last,
                           bool pingPong = false, QString* error = nullptr);
    void exportVideoDialog();
    void matchNewMeasurements();
    QStringList nameSuggestions(const Measurement& m) const;
    bool nameMeasurement(quint64 seq, const QString& name);
    bool offerRecovery(bool ask = true);
    void showPage(int index);
    int pageIndex() const { return m_pageIndex; }
    int pageCount() const { return int(m_pages.size()); }
    MeasurementPanel* measurementPanel() const { return m_measPanel; }
    class KeyImagePanel* keyImagePanel() const { return m_keyPanel; }
    // Imagem-chave: guarda a imagem do quadro (como está na tela) na lista da coluna de medidas
    bool addKeyImage(Viewport* v = nullptr);
    // Contador de vértebras: marca o próximo rótulo no ponto (name = rótulo escolhido; vazio = o seguinte).
    // Devolve o rótulo marcado (vazio se não marcou).
    QString labelVertebraAt(Viewport* v, const Vec3& p, const QString& name = QString());
    void editVertebraOptions();
    // Oculta nome, ID, nascimento e instituição em todas as janelas (imagens, lista, título, cópias)
    void setHidePatientData(bool hide);
    void setSync(bool on);   // rolagem sincronizada (vale para todas as janelas)
    void setSyncWindow(bool on);
    void setSyncZoom(bool on);

    // Reconstrução (MPR / MIP)
    // Monta o volume da série do viewport ativo e mostra axial, coronal e sagital. Assíncrono: emite mprReady.
    void openMpr();
    // Volumetria hepática (TC): janela não modal com segmentação, pincel e plano de ressecção
    void openLiverVolumetry();
    void openGuidedMeasure(guided::Kind kind);
    // Alinha a TC de crânio (plano médio sagital e eixo CA-CP) e abre axial, coronal e sagital alinhados
    void alignHeadCt();
    // Procura versão nova; manual = pelo menu (avisa também quando já está atualizado ou deu erro)
    void checkForUpdates(bool manual);
    class update::Updater* updater();
    QString pendingInstaller() const { return m_pendingInstaller; }
    void installUpdateNow();
    class GuidedMeasureDialog* guidedDialog() const;
    // Subtração manual do dinâmico, com correção do movimento no plano
    void openManualSubtraction();
    class SubtractionDialog* subtractionDialog() const;
    class LiverVolumetryDialog* liverDialog() const;
    // Apaga a posição gravada da janela e das barras (usado quando a inicialização anterior falhou)
    static void forgetWindowState();
    // Ajuda › Sobre: versão, data da versão e créditos
    void showAbout();
    static QString aboutText();
    static QString buildDate();
    bool isMaximizedViewport() const;
    // Protocolos de visualização (configuráveis por tipo de exame)
    void editViewProtocols();
    bool applyViewProtocol(int index, StudyPtr study = nullptr);   // índice em appSettings().viewProtocols
    QString appliedProtocolStudy() const { return m_protocolStudy; }
    // Pivotar (swivel) no quadro: arma a ferramenta (clique fixa o pivô; arrastar gira o plano em torno dele)
    void setObliqueToolArmed(bool on);
    bool obliqueToolArmed() const;
    // Pivotar: gira o plano do quadro (graus) em torno do pivô (padrão: centro do quadro), que fica parado na tela
    // em pivotScreen (padrão: onde está agora). Assíncrono na 1ª vez numa série original (monta o volume); emite mprReady.
    bool swivelPlane(Viewport* v, double yawDeg, double pitchDeg, double rollDeg = 0, const Vec3* pivot = nullptr,
                     const QPointF* pivotScreen = nullptr);
    // Pivô fixado pelo último clique da ferramenta (false se nenhum)
    bool swivelPivot(Viewport** view, Vec3* pivot) const;
    // Barra de ferramentas personalizável: ids dos comandos na ordem ("|" = separador; vazio = padrão)
    void customizeToolbar();
    // Ferramenta de Shift + arrastar ou Ctrl + arrastar (botão esquerdo); gravada nas configurações
    void setModifierTool(Qt::KeyboardModifier modifier, Tool t);
    Tool modifierTool(Qt::KeyboardModifier modifier) const;
    // Ctrl+C: copia a medida selecionada no quadro ativo (senão a imagem); Ctrl+V cola a medida no quadro ativo
    void copySelection();
    bool pasteMeasurement();
    void setToolbarItems(const QStringList& ids);
    QStringList toolbarItems() const;
    QStringList defaultToolbarItems() const { return m_defaultToolbar; }
    std::vector<struct ToolbarItem> toolbarCatalog() const;
    // Clique simples com o botão direito num quadro: menu com as séries para trocar
    void showSeriesMenu(Viewport* v, const QPoint& globalPos);
    QMenu* buildSeriesMenu(Viewport* v);   // série em tela inteira (duplo clique)
    // Medição automática de lesão: arma a ferramenta (o próximo clique numa imagem marca o centro da lesão)
    void setLesionToolArmed(bool on);
    bool lesionToolArmed() const;
    // Mede a lesão em torno de 'seed' na série do viewport v (assíncrono: emite lesionMeasured)
    // edgeFraction: borda em fração do contraste (padrão 0,5); replaceSeq: medida anterior a substituir (0 = nenhuma)
    // reference: sinal de referência da lesão (NaN = automático)
    void measureLesionAt(Viewport* v, const Vec3& seed, double edgeFraction = 0.5, quint64 replaceSeq = 0,
                         double reference = std::numeric_limits<double>::quiet_NaN());
    // Ajuste da última lesão medida: refaz a segmentação com outra borda/diâmetro máximo e troca a medida
    bool remeasureLastLesion(double edgeFraction, double maxDiameterMm,
                             double reference = std::numeric_limits<double>::quiet_NaN());
    double lastLesionCenter(bool* manual = nullptr) const;   // referência usada na última lesão
    void openLesionAdjust();   // janela de ajuste (borda, diâmetro máximo e sinal de referência)
    void refreshLesionAdjust();
    QDialog* lesionAdjustDialog() const { return m_lesionAdjust; }
    void setLesionMaxDiameter(double mm) { m_lesionMaxDiameter = mm; }
    // Espessura e modo da reconstrução no viewport ativo (converte a série original no "plano original").
    void setSlab(int mode, double thicknessMm);
    void stepSlabThickness(int direction);
    // MPR oblíquo: gira os outros planos do MPR em torno da cruz, no eixo normal ao plano do viewport v
    void rotateMprPlanes(Viewport* v, double angleRad);
    void resetMprPlanes();   // volta para axial, coronal e sagital
    // Renderização de volume 3D da série ativa (ou da série de origem do MPR). Assíncrono: emite volume3DReady.
    void open3D();
    // Difusão: mapa ADC a partir das séries com valores de b diferentes do estudo ativo. Emite adcReady.
    void openAdc();
    // Dinâmico: curva de realce da última ROI (elipse ou retângulo) da imagem atual, em todas as fases.
    // Emite curveReady com a janela (ou nullptr e a mensagem de erro).
    void showEnhancementCurve();
    // Dinâmico: subtração automática (cada fase − 1ª) e mapas coloridos (pico, wash-in, washout, tipo de curva).
    // Emitem dceSeriesReady com o número de séries criadas (0 e a mensagem em caso de erro).
    void openSubtraction() { computeDce(false); }
    void openDceMaps() { computeDce(true); }
    // Atalhos de teclado personalizáveis (Arquivo › Atalhos de teclado)
    void openShortcutDialog();
    std::vector<ShortcutEntry> shortcutEntries() const;
    void applyShortcutOverrides(const std::map<QString, QString>& overrides);   // grava nas configurações
    QAction* commandAction(const QString& id) const;
    QToolBar* toolbar() const { return m_toolbar; }   // barra de montagem (oculta); os botões ficam nas abas
    QTabWidget* toolbarTabs() const { return m_ribbon; }
    QToolBar* toolbarHost() const { return m_ribbonHost; }
    QToolBar* toolbarPage(const QString& tab) const;
    QToolBar* toolbarFor(QAction* action) const;     // aba que mostra o botão
    bool showToolbarTab(const QString& tab);
    SeriesBrowser* seriesBrowser() const { return m_browser; }

    // Banco de exames e rede
    StudyDatabase* studyDatabase() const { return m_db.get(); }
    StoreServer* storeServer() const { return m_server; }
    StudyBrowser* openStudyBrowser(int tab = 0);
    void openDatabase();

signals:
    void loadFinished();
    // Busca automática do exame anterior no PACS terminou (studyUid vazio = nada baixado)
    void priorFetchFinished(const QString& studyUid, const QString& message);
    void anonymizedExported(const QString& folder, int files);
    void comparisonAligned(bool ok, double shiftMm);
    void mprReady(bool ok, const QString& error);
    void headAligned(bool ok, const QString& error);
    // atualização baixada e conferida, pronta para instalar (path vazio = falhou ou não há versão nova)
    void updateReady(const QString& path, const QString& message);
    void curvedMprReady(const QString& seriesUid);
    void partialLoaded();   // parte do exame mostrada durante a leitura
    void volume3DReady(Volume3DWindow* window, const QString& error);
    void adcReady(bool ok, const QString& error);
    void curveReady(EnhancementCurveDialog* dialog, const QString& error);
    void dceSeriesReady(int count, const QString& error);
    void lesionMeasured(bool ok, const QString& text);

protected:
    QMenu* createPopupMenu() override;
    void dragEnterEvent(QDragEnterEvent*) override;
    void dropEvent(QDropEvent*) override;
    void closeEvent(QCloseEvent*) override;

private:
    void computeDce(bool maps);
    void collectCommands();
    void applyShortcuts();
    struct Command {
        QString id, group, tip;
        QAction* action = nullptr;
        QKeySequence defaultKey;
    };
    std::vector<Command> m_commands;
    QStringList m_defaultToolbar;
    QList<QAction*> m_defaultActions;   // ações da barra padrão (inclui os botões com menu)
    QString toolbarId(QAction* a) const;
    QAction* toolbarAction(const QString& id) const;
    void applyToolbarItems(const QStringList& ids);
    QToolBar* m_toolbar = nullptr;
    QToolBar* m_ribbonHost = nullptr;
    QTabWidget* m_ribbon = nullptr;
    bool m_applyingToolbar = false;
    QList<QAction*> m_extraBarActions;
    QList<QToolButton*> m_menuButtons;
    QAction* m_toggleToolbarAction = nullptr;
    QAction* m_toggleSeriesAction = nullptr;
    QAction* m_toggleMeasAction = nullptr;
    QDockWidget* m_seriesDock = nullptr;
    QDockWidget* m_measDock = nullptr;
    class update::Updater* m_updater = nullptr;
    QString m_pendingInstaller, m_pendingVersion;
    bool m_updateRelaunch = false, m_installerLaunched = false;
    void launchInstaller();
    void setToolbarTextStyle(bool on);
    Tool m_rightTool = Tool::Zoom, m_middleTool = Tool::Pan;
    Tool m_shiftTool = Tool::Zoom, m_ctrlTool = Tool::Pan;   // Shift / Ctrl + arrastar com o esquerdo
    QActionGroup* m_shiftGroup = nullptr;
    QActionGroup* m_ctrlGroup = nullptr;
    QActionGroup* m_rightGroup = nullptr;
    QActionGroup* m_middleGroup = nullptr;
    QLabel* m_mouseLabel = nullptr;
    QMenu* m_reconMenu = nullptr;
    QToolBar* m_reconBar = nullptr;
    QActionGroup* m_planeGroup = nullptr;
    QActionGroup* m_modeGroup = nullptr;
    QSlider* m_thickSlider = nullptr;
    SlabSpinBox* m_thickSpin = nullptr;
    bool m_updatingRecon = false;
    const void* m_reconSeries = nullptr;
    void updateReconControls();
    QAction* m_hideAction = nullptr;
    QAction* m_refLinesAction = nullptr;
    void updateWindowTitle();
    int m_slabMode = 1;   // último modo de placa escolhido (MIP)
    void updateReconMenu();
    void updateMouseIndicator();
    bool eventFilter(QObject* o, QEvent* e) override;
    class LayoutPicker* m_layoutPicker = nullptr;
    void buildUi();
    void buildActions();
    void setActive(Viewport* v);
    void onIndexed(const std::vector<StudyPtr>& studies);
    void onImageChanged(Viewport* v);
    void toggleMaximize(Viewport* v);
    void openFolder();
    void openFiles();
    void openZip();
    void openCd();     // procura um CD/DVD (ou pendrive) com DICOMDIR; senão, escolhe a pasta
public:
    // Tela inicial (sem exame aberto): mostrar ou voltar às imagens
    void showWelcome(bool show);
    bool welcomeVisible() const;
    class WelcomePage* welcomePage() const { return m_welcome; }
    void openCalculators(const QString& name = QString());   // Ferramentas › Calculadoras
    // Reconstrução › MPR curvo: usa o último polígono aberto da imagem do quadro ativo (false se não houver)
    bool openCurvedMpr();
    void openReport();   // Ferramentas › Laudo
    class ReportEditor* reportEditor() const { return m_report; }
    class CalculatorDialog* calculators() const { return m_calculators; }
private:
    void exportImage();
    void copyImage();
    void showTags();
    void showShortcuts();
    void applyPreset(int i);
    void applyPage(const HangingPage& page);
    void rebuildLinks();
    void onWindowChanged(Viewport* v);
    void onViewChanged(Viewport* v);
    void rebuildWindowMenu();
    void openSettings();
    void goToImage(const QString& imageKey);
    void importToDatabase();
    void updateServerIndicator();
    void onStudiesReceived(const QStringList& studyUids, int images, const QString& callingAe);
    void fetchPriorFor(const StudyPtr& study);
    bool ensureServerFor(const DicomNode& node, QString* error);
    void withVolume(const SeriesPtr& series, const std::function<void(int volumeId)>& then);
    void replaceSeries(Viewport* v, const SeriesPtr& series);
    void onCrosshair(Viewport* v, const Vec3& point);
    QList<Viewport*> mprViewports(int volumeId) const;
    void updateReferenceLines(int volumeId);

    std::vector<StudyPtr> m_studies;
    SeriesBrowser* m_browser = nullptr;
    class SeriesPanel* m_seriesPanel = nullptr;
    QWidget* m_gridHost = nullptr;
    class QStackedWidget* m_stack = nullptr;
    class WelcomePage* m_welcome = nullptr;
    class CalculatorDialog* m_calculators = nullptr;
    class ReportEditor* m_report = nullptr;
    void updateReportStudy();
    QGridLayout* m_grid = nullptr;
    QVector<Viewport*> m_viewports;
    Viewport* m_active = nullptr;
    int m_rows = 1, m_cols = 1;
    int m_savedRows = 1, m_savedCols = 1;
    bool m_maximized = false;
    struct SavedView {
        QPointer<Viewport> viewport;
        Viewport::ViewState state;
    };
    std::vector<SavedView> m_savedViews;   // zoom/posição dos quadros antes de maximizar
    Tool m_tool = Tool::WindowLevel;
    bool m_sync = true;
    static inline bool m_syncing = false;   // comum a todas as janelas (evita eco na sincronização)
    bool m_secondary = false;
    bool m_isMprWindow = false;           // janela aberta só para o MPR
    QPointer<MainWindow> m_mprWindow;     // janela do MPR aberta a partir desta
    MainWindow* ensureMprWindow();
    void showMpr(const StudyPtr& study, const SeriesPtr& src, int volumeId, double wc, double ww, bool hasWindow);
    QVector<Viewport*> syncViewports() const;   // quadros visíveis de todas as janelas
    void rebuildLinksLocal();
    bool m_loading = false;
    bool m_partialShown = false;
    static inline int s_partialIntervalMs = 400;
public:
    static void setPartialInterval(int ms) { s_partialIntervalMs = ms; }   // testes
private:   // leitura em andamento já mostrada na tela
    void applyPartial(const std::vector<StudyPtr>& studies);
    void mergeStudies(const std::vector<StudyPtr>& studies);
    void fillEmptyViewports(const QList<Viewport*>* only = nullptr);   // only: restringe a estes quadros
    void showNewStudy(const StudyPtr& study);      // protocolo automático ou séries na ordem da lista
    studylayout::Layout captureLayout(const QString& studyUid) const;
    void saveStudyLayouts();                       // de todos os exames abertos (ao fechar o programa)
    bool restoreStudyLayout(const StudyPtr& study);
    void placeRestoredCells(bool complete);        // põe nos quadros as séries gravadas que já chegaram
    bool finishRestoredLayout();                   // exame lido por inteiro: descrições, reconstruções; false = nada a restaurar
    void restoreNextRecon();
    void finishReconOf(const QString& seriesUid);
    void saveLayoutOf(const QString& studyUid);
    StudyPtr studyByUid(const QString& studyUid) const;
    studylayout::Layout m_restoring;               // distribuição sendo restaurada (enquanto faltar algo)
    QHash<int, QString> m_restoredKeys;            // quadro → imagem posta pela restauração (até chegar à gravada)
    struct PendingRecon {
        QPointer<Viewport> viewport;
        StudyPtr study;
        SeriesPtr source;
        studylayout::Cell cell;
    };
    std::vector<PendingRecon> m_pendingRecon;      // reconstruções da distribuição gravada ainda por montar
    bool m_closingAll = false;                     // fechando todos: as distribuições já foram gravadas
    void updateBrowserMarks();                     // séries que estão nos quadros, destacadas na lista
    bool m_marksQueued = false;
    QHash<int, headalign::Result> m_headAlign;     // volume → alinhamento do crânio já calculado
    QLabel* m_cursorLabel = nullptr;
    QActionGroup* m_toolGroup = nullptr;
    QAction* m_syncAction = nullptr;
    QAction* m_syncWindowAction = nullptr;
    QAction* m_syncZoomAction = nullptr;
    QMenu* m_windowMenu = nullptr;
    MeasurementPanel* m_measPanel = nullptr;
    class KeyImagePanel* m_keyPanel = nullptr;
    QAction* m_keyImageAction = nullptr;
    bool m_syncWindow = true;
    bool m_syncZoom = false;

    std::unique_ptr<StudyDatabase> m_db;
    QFuture<int> m_cleanup;
    QString m_compareAfterLoad, m_compareCurrent;   // anterior aberto da biblioteca: comparar quando terminar de ler
    bool m_manualAlign = false;
    class RoiDialog* m_roiDialog = nullptr;   // filho da janela
    class RecistDialog* m_recist = nullptr;
    QHash<QString, QStringList> m_studyPaths;   // exame → pastas/arquivos de onde foi aberto
    QTimer* m_sessionTimer = nullptr;
    QTimer* m_measureTimer = nullptr;
    bool m_matchQueued = false;
    QSet<quint64> m_matchedSeq;            // medidas já comparadas com o anterior
    QSet<QString> m_measuredStudies;       // exames que tiveram medidas nesta sessão (gravar mesmo se apagarem todas)
    QHash<QString, Vec3> m_alignShifts;    // "atual|anterior" → deslocamento do alinhamento pela anatomia (mm)
    StudyPtr studyForKey(const QString& imageKey) const;
    bool recordFor(const Measurement& m, mmatch::Record* rec, StudyPtr* study) const;
    bool priorRecords(const StudyPtr& study, mmatch::StudyRecords* prior, Vec3* shift) const;
    std::atomic<bool> m_cleanupCancel{false};
    void startLibraryCleanup();
    void waitLibraryCleanup();
    StoreServer* m_server = nullptr;
    StudyBrowser* m_studyBrowser = nullptr;
    QLabel* m_serverIndicator = nullptr;
    QSet<QString> m_priorChecked;   // estudos cujo anterior já foi procurado nesta sessão
    bool m_fetchingPrior = false;
    bool m_loadingPrior = false;
    QPointer<class LiverVolumetryDialog> m_liverDialog;
    QPointer<class GuidedMeasureDialog> m_guidedDialog;
    QPointer<class SubtractionDialog> m_subtractionDialog;
    QAction* m_lesionAction = nullptr;
    QMenu* m_applyProtocolMenu = nullptr;
    QString m_protocolStudy;          // estudo ao qual o protocolo foi aplicado automaticamente
    int m_protocolIndex = -1;
    QStringList m_protocolUids;       // série que o protocolo pôs em cada quadro
    void refreshViewProtocol();
    std::vector<protocol::ScreenCell> screenCells(const StudyPtr& study, bool keepWindows) const;
    void applySlotExtras(Viewport* v, const ProtocolSlot& slot);
    QAction* m_obliqueAction = nullptr;
    bool m_obliqueArmed = false;
    QPointer<Viewport> m_swivelView;       // quadro sendo girado (arraste em andamento)
    QPointer<Viewport> m_swivelPivotView;  // quadro onde está o pivô (marca desenhada)
    QPoint m_swivelLast;
    QPointF m_swivelPending;               // graus acumulados (horizontal, vertical) ainda não aplicados
    double m_swivelRollPending = 0;
    Vec3 m_swivelPivot;                    // ponto fixo do paciente (onde se clicou)
    QPointF m_swivelPivotScreen;           // onde o pivô fica na tela
    bool m_swivelBusy = false;
    QTimer* m_swivelTimer = nullptr;
    void flushSwivel();
    void withPlaneOf(Viewport* v, const std::function<void(int, Vec3, Vec3, bool, mpr::Spec)>& then);
    bool m_lesionArmed = false;
    double m_lesionMaxDiameter = 80;
    struct LastLesion {
        Vec3 seed;
        QPointer<Viewport> viewport;
        quint64 seq = 0;   // medida criada
        double edgeFraction = 0.5;
        double reference = std::numeric_limits<double>::quiet_NaN();   // escolhida pelo usuário (NaN = automática)
        double center = 0, measuredCenter = 0;
        QString unit;
    } m_lastLesion;
    QPointer<QDialog> m_lesionAdjust;
    QHash<QString, int> m_volumes;  // série de origem → volume registrado no MPR
    bool m_buildingVolume = false;

    std::vector<HangingPage> m_pages;
    int m_pageIndex = -1;
    // Sincronismo entre séries paralelas sem referência espacial comum (ex.: exame anterior)
    struct SyncLink {
        Viewport* from;
        Viewport* to;
        Vec3 normal;
        double offset;
    };
    QVector<SyncLink> m_links;
    int pinOffsets(Viewport* only = nullptr);      // guarda as diferenças atuais; devolve quantos pares ficaram ajustados
    void clearOffsets(bool otherFramesOnly);       // esquece as dos quadros à vista
    void updateSyncNotes();
};
