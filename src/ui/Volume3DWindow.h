#pragma once
#include <QWidget>
#include "core/VolumeRender.h"

#include "core/VideoWriter.h"
class QCheckBox;
class QComboBox;
class QSlider;
class QLabel;
class QTimer;
class QToolButton;

// Área de desenho do 3D: arrastar gira, botão direito ou roda = zoom, botão do meio = mover,
// Shift + arrastar (ou Ctrl) = desloca o limiar da função de transferência.
class Volume3DCanvas : public QWidget {
    Q_OBJECT
public:
    explicit Volume3DCanvas(QWidget* parent = nullptr);
    ~Volume3DCanvas() override;
    // Onde a última imagem foi calculada: "GPU: <placa>" ou "CPU: n núcleos"
    QString backend() const;
    bool usedGpu() const { return m_usedGpu; }
    void setGrid(const GridPtr& grid);
    void replaceGrid(const GridPtr& grid);   // mantém câmera, preset e recorte (ex.: remover mesa)
    // Caixa de recorte (frações de cada eixo) e corte frontal (0 = frente do volume, 1 = fundo)
    void setCrop(const Vec3& min, const Vec3& max);
    void setClip(bool on, double fraction);
    vr::RenderOptions options() const;
    void setPreset(int index);
    int preset() const { return m_preset; }
    void setView(vr::View v);
    void setShift(double s);
    double shift() const { return m_shift; }
    void setWidthScale(double s);           // largura da janela (1 = do preset)
    double widthScale() const { return m_scale; }
    void setWindowMode(bool on);            // arrastar com o botão esquerdo faz janela em vez de girar
    // Rotação automática contínua em torno do eixo vertical da tela (graus por segundo; negativo = outro sentido)
    void setSpinning(bool on);
    bool spinning() const;
    void setSpinSpeed(double degPerSec) { m_spinSpeed = degPerSec; }
    const vr::Camera& camera() const { return m_cam; }
    void setCamera(const vr::Camera& c);
    // Imagem na resolução final (para salvar)
    QImage renderFull() const;
    QImage lastImage() const { return m_image; }

signals:
    void shiftChanged(double shift);
    void spinningChanged(bool on);
    void backendChanged(const QString& backend);

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void showEvent(QShowEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;

private:
    void rerender(bool interactive);
    QImage renderImage(int downscale, bool* gpu) const;
    bool m_usedGpu = false;
    bool m_backendKnown = false;
    GridPtr m_grid;
    vr::Camera m_cam;
    int m_preset = 0;
    double m_shift = 0;
    double m_scale = 1;
    bool m_windowMode = false;
    Vec3 m_cropMin{0, 0, 0}, m_cropMax{1, 1, 1};
    bool m_clip = false;
    double m_clipFraction = 0.5;
    bool m_hasView = false;
    int m_pendingView = 0;
    QImage m_image;
    QPoint m_last;
    Qt::MouseButton m_button = Qt::NoButton;
    bool m_shiftDrag = false;
    QTimer* m_fullTimer;
    QTimer* m_spinTimer;
    double m_spinSpeed = 30;
    qint64 m_lastSpin = 0;
};

class Volume3DWindow : public QWidget {
    Q_OBJECT
public:
    Volume3DWindow(const GridPtr& grid, const QString& title, QWidget* parent = nullptr);
    Volume3DCanvas* canvas() const { return m_canvas; }
    QComboBox* presetBox() const { return m_presets; }
    bool saveImage(const QString& path) const;
    // Vídeo de uma volta completa em torno do eixo vertical da tela (a câmera volta à posição inicial)
    bool exportRotation(const QString& path, video::Format format, int frames, double fps, QString* error = nullptr);
    QCheckBox* removeTableBox() const { return m_removeTable; }
    QSlider* levelSlider() const { return m_level; }
    QSlider* widthSlider() const { return m_width; }
    QToolButton* windowTool() const { return m_windowTool; }
    QToolButton* spinTool() const { return m_spinTool; }
    QCheckBox* clipBox() const { return m_clipOn; }
    QSlider* clipSlider() const { return m_clipDepth; }
    // Sliders de recorte: [eixo][0 = mínimo, 1 = máximo], de 0 a 100
    QSlider* cropSlider(int axis, int which) const { return m_crop[axis][which]; }

private:
    void updateInfo();
    void applyCrop();
    QCheckBox* m_removeTable;
    QSlider* m_level = nullptr;
    QSlider* m_width = nullptr;
    QLabel* m_levelLabel = nullptr;
    QLabel* m_widthLabel = nullptr;
    QToolButton* m_windowTool = nullptr;
    QToolButton* m_spinTool = nullptr;
    bool m_syncingWindow = false;
    QCheckBox* m_clipOn;
    QSlider* m_clipDepth;
    QSlider* m_crop[3][2];
    QWidget* m_cropPanel;
    GridPtr m_tableless;
    Volume3DCanvas* m_canvas;
    QComboBox* m_presets;
    QLabel* m_info;
    GridPtr m_grid;
};
