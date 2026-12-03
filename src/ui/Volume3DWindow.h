#pragma once
#include <QWidget>
#include "core/VolumeRender.h"

class QComboBox;
class QLabel;
class QTimer;

// Área de desenho do 3D: arrastar gira, botão direito ou roda = zoom, botão do meio = mover,
// Shift + arrastar (ou Ctrl) = desloca o limiar da função de transferência.
class Volume3DCanvas : public QWidget {
    Q_OBJECT
public:
    explicit Volume3DCanvas(QWidget* parent = nullptr);
    void setGrid(const GridPtr& grid);
    void setPreset(int index);
    int preset() const { return m_preset; }
    void setView(vr::View v);
    void setShift(double s);
    double shift() const { return m_shift; }
    const vr::Camera& camera() const { return m_cam; }
    void setCamera(const vr::Camera& c);
    // Imagem na resolução final (para salvar)
    QImage renderFull() const;
    QImage lastImage() const { return m_image; }

signals:
    void shiftChanged(double shift);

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
    GridPtr m_grid;
    vr::Camera m_cam;
    int m_preset = 0;
    double m_shift = 0;
    bool m_hasView = false;
    int m_pendingView = 0;
    QImage m_image;
    QPoint m_last;
    Qt::MouseButton m_button = Qt::NoButton;
    bool m_shiftDrag = false;
    QTimer* m_fullTimer;
};

class Volume3DWindow : public QWidget {
    Q_OBJECT
public:
    Volume3DWindow(const GridPtr& grid, const QString& title, QWidget* parent = nullptr);
    Volume3DCanvas* canvas() const { return m_canvas; }
    QComboBox* presetBox() const { return m_presets; }
    bool saveImage(const QString& path) const;

private:
    void updateInfo();
    Volume3DCanvas* m_canvas;
    QComboBox* m_presets;
    QLabel* m_info;
    GridPtr m_grid;
};
