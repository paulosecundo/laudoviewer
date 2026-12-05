#pragma once
#include <QDialog>
#include "core/VideoWriter.h"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QSpinBox;

// Opções da exportação de vídeo: formato, velocidade e trecho (cine de uma série) ou número de quadros (rotação 3D)
struct VideoOptions {
    video::Format format = video::Format::Mp4;
    double fps = 10;
    int first = 0, last = 0;   // índices das imagens (série)
    bool pingPong = false;     // ida e volta (série)
    int frames = 72;           // quadros numa volta completa (3D)
    QString path;
};

class VideoExportDialog : public QDialog {
    Q_OBJECT
public:
    enum class Source { Series, Rotation };
    VideoExportDialog(Source source, int imageCount, int current, double fps, const QString& baseName,
                      QWidget* parent = nullptr);
    VideoOptions options() const;
    void accept() override;   // pergunta onde gravar

private:
    Source m_source;
    QString m_baseName;
    QString m_path;
    QComboBox* m_format = nullptr;
    QDoubleSpinBox* m_fps = nullptr;
    QSpinBox* m_first = nullptr;
    QSpinBox* m_last = nullptr;
    QCheckBox* m_pingPong = nullptr;
    QSpinBox* m_frames = nullptr;
};
