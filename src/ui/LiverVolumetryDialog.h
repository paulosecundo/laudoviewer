#pragma once
#include <QDialog>
#include <QHash>
#include <QImage>
#include <QPointer>
#include <atomic>
#include <functional>
#include <memory>
#include "core/LiverVolumetry.h"
#include "core/OrganVolumetry.h"
#include <map>

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QGroupBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QTimer;
class Viewport;

// Volumetria de órgãos (fígado, baço, rins). Fígado: ponto inicial com um clique, segmentação automática 3D, correção com pincel, plano de
// ressecção (última linha de Distância) e fígado remanescente futuro em relação ao volume total e ao padrão (Vauthey).
class LiverVolumetryDialog : public QDialog {
    Q_OBJECT
public:
    // Monta (ou reaproveita) o volume da série e chama 'done' (nullptr em caso de erro). Pode ser assíncrono.
    using VolumeProvider = std::function<void(const SeriesPtr&, std::function<void(VolumePtr)> done)>;
    using ActiveViewport = std::function<Viewport*()>;
    LiverVolumetryDialog(VolumeProvider provider, ActiveViewport active, QWidget* parent = nullptr);
    ~LiverVolumetryDialog() override;

    enum class Mode { Navigate, PickSeed, BrushAdd, BrushErase };
    void setMode(Mode m);
    Mode mode() const { return m_mode; }

    // Uso programático (testes)
    void setSeed(const VolumePtr& vol, const Vec3& seed);
    void compute();
    // Volta à segmentação anterior ao último "Calcular" (com as correções do pincel e os parâmetros de então)
    bool undoCompute();
    bool canUndoCompute() const { return !m_computeHistory.empty(); }
    bool isBusy() const { return m_busy; }
    liver::SegPtr segmentation() const { return m_seg; }
    bool setPlaneFromLastLine();
    void setPlane(const liver::Plane& plane);
    void clearPlane();
    void setBody(double weightKg, double heightCm);
    void setRemnantSideA(bool sideA);
    bool brushAt(Viewport& v, const QPointF& screenPos, bool add, bool newStroke);
    void undo();
    void setBrushRadius(double mm);
    // Alcance do pincel nos cortes acima (direção da cabeça) e abaixo, em mm (0 = só o corte atual)
    void setBrushDepth(double aboveMm, double belowMm);
    QString reportText() const;
    // Órgão em segmentação: cada órgão guarda a própria máscara, ponto e parâmetros; o texto reúne todos
    void setOrgan(organ::Kind k);
    organ::Kind organ() const { return m_organ; }
    liver::SegPtr segmentationFor(organ::Kind k) const;
    // Ajuste por cortes-chave (ex.: a cada 10 mm): corrige-se só neles; o resto é interpolado
    void setKeyMode(bool on, double spacingMm = 10);
    bool keyMode() const;
    const std::vector<int>& keySlices() const { return m_keys; }
    bool goToKey(int direction);     // +1 próximo, -1 anterior, no viewport ativo
    double cavalieriMl() const;
    double rangeLow() const;
    double rangeHigh() const;

signals:
    void computed(bool ok, const QString& error);

protected:
    void closeEvent(QCloseEvent* e) override;
    void showEvent(QShowEvent* e) override;

private:
    bool onMouse(Viewport& v, QMouseEvent* e);
    void paintOverlay(QPainter& p, const Viewport& v);
    void installHooks();
    void removeHooks();
    void updateResults();
    void setLimit(bool top);
    void invalidateOverlay();

    QString organText(organ::Kind k, const liver::SegPtr& seg, const liver::Plane& plane, bool current) const;
    struct OrganState;
    void storeOrgan(OrganState& st) const;
    void restoreOrgan(const OrganState& st);
    void applyOrganTexts();

    VolumeProvider m_provider;
    organ::Kind m_organ = organ::Kind::Liver;
    ActiveViewport m_active;
    VolumePtr m_vol;
    liver::SegPtr m_seg;
    liver::Plane m_plane;
    Vec3 m_seed;
    bool m_hasSeed = false;
    int m_limitTop = -1, m_limitBottom = -1;   // índices de corte do volume
    Mode m_mode = Mode::Navigate;
    bool m_busy = false;
    bool m_painting = false;
    std::shared_ptr<std::atomic<int>> m_progressValue;

    struct Undo {
        int first;                                // primeiro corte guardado
        std::vector<std::vector<uint8_t>> masks;  // cortes first, first+1, ...
    };
    void pushUndo(int k, int last = -1);   // guarda os cortes k..last (ou o trecho de k entre chaves)
    // Ajuste por cortes-chave
    std::vector<int> m_keys;
    void refreshKeys();
    int keyIndex(int slice) const;   // posição em m_keys, -1 se não for chave
    std::vector<Undo> m_undo;
    // Estados anteriores a cada "Calcular", para "Desfazer cálculo"
    struct ComputeState {
        liver::SegPtr seg;
        std::vector<Undo> undo;
        Vec3 seed;
        int limitTop, limitBottom;
        int lo, hi;
        double separation;
        bool vessels;
    };
    std::vector<ComputeState> m_computeHistory;
    void updateLimitsText(bool pending);
    struct OrganState {
        liver::SegPtr seg;
        std::vector<Undo> undo;
        std::vector<ComputeState> history;
        Vec3 seed;
        bool hasSeed = false;
        int limitTop = -1, limitBottom = -1;
        int lo = 60, hi = 200;
        double separation = 5;
        bool vessels = true;
        liver::Plane plane;
    };
    std::map<int, OrganState> m_organs;   // órgãos fora do atual

    struct Cached {
        ImagePtr image;
        int version = -1;
        QImage overlay;
    };
    QHash<const LoadedImage*, Cached> m_cache;
    int m_overlayVersion = 0;
    QPointer<Viewport> m_hover;
    QPointF m_hoverPos;

    QLabel* m_series = nullptr;
    QLabel* m_status = nullptr;
    QLabel* m_results = nullptr;
    QLabel* m_limits = nullptr;
    QSpinBox* m_lo = nullptr;
    QSpinBox* m_hi = nullptr;
    QDoubleSpinBox* m_separation = nullptr;
    QCheckBox* m_vessels = nullptr;
    QDoubleSpinBox* m_brush = nullptr;
    QDoubleSpinBox* m_brushAbove = nullptr;
    QDoubleSpinBox* m_brushBelow = nullptr;
    QDoubleSpinBox* m_weight = nullptr;
    QDoubleSpinBox* m_height = nullptr;
    QComboBox* m_remnant = nullptr;
    QComboBox* m_organBox = nullptr;
    QGroupBox* m_resBox = nullptr;
    QCheckBox* m_showMask = nullptr;
    QCheckBox* m_keyMode = nullptr;
    QDoubleSpinBox* m_keySpacing = nullptr;
    QLabel* m_keyInfo = nullptr;
    QProgressBar* m_progress = nullptr;
    QPushButton* m_pick = nullptr;
    QPushButton* m_compute = nullptr;
    QPushButton* m_undoButton = nullptr;
    QPushButton* m_undoCompute = nullptr;
    QButtonGroup* m_modes = nullptr;
    QTimer* m_timer = nullptr;
};
