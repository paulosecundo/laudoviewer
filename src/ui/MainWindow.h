#pragma once
#include <QMainWindow>
#include <QHash>
#include <QSet>
#include <functional>
#include <QVector>
#include <atomic>
#include <memory>
#include "Measurement.h"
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
class QAction;
class SeriesBrowser;
class StoreServer;
class StudyBrowser;
class StudyDatabase;
class Viewport;
class Volume3DWindow;
class EnhancementCurveDialog;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    void loadPaths(const QStringList& paths);
    void setLayoutGrid(int rows, int cols);
    // Layout escolhido pelo usuário: também preenche os quadros novos com as séries que não estão na tela
    void chooseLayout(int rows, int cols);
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
    bool compareWithPrior();
    void showPage(int index);
    int pageIndex() const { return m_pageIndex; }
    int pageCount() const { return int(m_pages.size()); }
    MeasurementPanel* measurementPanel() const { return m_measPanel; }
    void setSyncWindow(bool on);
    void setSyncZoom(bool on);

    // Reconstrução (MPR / MIP)
    // Monta o volume da série do viewport ativo e mostra axial, coronal e sagital. Assíncrono: emite mprReady.
    void openMpr();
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
    QToolBar* toolbar() const { return m_toolbar; }

    // Banco de exames e rede
    StudyDatabase* studyDatabase() const { return m_db.get(); }
    StoreServer* storeServer() const { return m_server; }
    StudyBrowser* openStudyBrowser(int tab = 0);
    void openDatabase();

signals:
    void loadFinished();
    // Busca automática do exame anterior no PACS terminou (studyUid vazio = nada baixado)
    void priorFetchFinished(const QString& studyUid, const QString& message);
    void mprReady(bool ok, const QString& error);
    void volume3DReady(Volume3DWindow* window, const QString& error);
    void adcReady(bool ok, const QString& error);
    void curveReady(EnhancementCurveDialog* dialog, const QString& error);
    void dceSeriesReady(int count, const QString& error);

protected:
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
    QToolBar* m_toolbar = nullptr;
    class LayoutPicker* m_layoutPicker = nullptr;
    void buildUi();
    void buildActions();
    void setActive(Viewport* v);
    void onIndexed(const std::vector<StudyPtr>& studies);
    void onImageChanged(Viewport* v);
    void toggleMaximize(Viewport* v);
    void openFolder();
    void openFiles();
    void exportImage();
    void copyImage();
    void showTags();
    void showShortcuts();
    void applyPreset(int i);
    void applyPage(const HangingPage& page);
    void rebuildLinks();
    void setSync(bool on);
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
    QWidget* m_gridHost = nullptr;
    QGridLayout* m_grid = nullptr;
    QVector<Viewport*> m_viewports;
    Viewport* m_active = nullptr;
    int m_rows = 1, m_cols = 1;
    int m_savedRows = 1, m_savedCols = 1;
    bool m_maximized = false;
    Tool m_tool = Tool::WindowLevel;
    bool m_sync = true;
    bool m_syncing = false;
    bool m_loading = false;
    QLabel* m_cursorLabel = nullptr;
    QActionGroup* m_toolGroup = nullptr;
    QAction* m_syncAction = nullptr;
    QAction* m_syncWindowAction = nullptr;
    QAction* m_syncZoomAction = nullptr;
    QMenu* m_windowMenu = nullptr;
    MeasurementPanel* m_measPanel = nullptr;
    bool m_syncWindow = true;
    bool m_syncZoom = false;

    std::unique_ptr<StudyDatabase> m_db;
    StoreServer* m_server = nullptr;
    StudyBrowser* m_studyBrowser = nullptr;
    QLabel* m_serverIndicator = nullptr;
    QSet<QString> m_priorChecked;   // estudos cujo anterior já foi procurado nesta sessão
    bool m_fetchingPrior = false;
    bool m_loadingPrior = false;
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
};
