#include "VideoDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QFileInfo>
#include <algorithm>
#include <QSettings>
#include <QSpinBox>
#include <QStandardPaths>
#include <QVBoxLayout>

VideoExportDialog::VideoExportDialog(Source source, int imageCount, int current, double fps, const QString& baseName,
                                     QWidget* parent)
    : QDialog(parent), m_source(source), m_baseName(baseName)
{
    setWindowTitle(source == Source::Series ? QStringLiteral("Exportar vídeo da série") : QStringLiteral("Exportar vídeo da rotação 3D"));
    setObjectName(QStringLiteral("exportarVideo"));
    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout;
    m_format = new QComboBox;
    m_format->setObjectName(QStringLiteral("formatoVideo"));
    for (video::Format f : {video::Format::Mp4, video::Format::Gif, video::Format::Avi}) {
        if (f == video::Format::Mp4 && !video::mp4Available())
            continue;
        m_format->addItem(video::formatName(f), int(f));
    }
    const int last = QSettings().value(QStringLiteral("video/formato"), int(video::Format::Mp4)).toInt();
    if (const int i = m_format->findData(last); i >= 0)
        m_format->setCurrentIndex(i);
    form->addRow(QStringLiteral("Formato:"), m_format);
    m_fps = new QDoubleSpinBox;
    m_fps->setObjectName(QStringLiteral("quadrosPorSegundo"));
    m_fps->setRange(1, 60);
    m_fps->setDecimals(0);
    m_fps->setSuffix(QStringLiteral(" quadros/s"));
    m_fps->setValue(std::clamp(fps, 1.0, 60.0));
    form->addRow(QStringLiteral("Velocidade:"), m_fps);
    if (source == Source::Series) {
        auto* range = new QHBoxLayout;
        m_first = new QSpinBox;
        m_last = new QSpinBox;
        for (QSpinBox* s : {m_first, m_last})
            s->setRange(1, std::max(1, imageCount));
        m_first->setValue(1);
        m_last->setValue(std::max(1, imageCount));
        range->addWidget(m_first);
        range->addWidget(new QLabel(QStringLiteral("até")));
        range->addWidget(m_last);
        range->addWidget(new QLabel(QStringLiteral("de %1").arg(imageCount)));
        form->addRow(QStringLiteral("Imagens:"), range);
        m_pingPong = new QCheckBox(QStringLiteral("Ida e volta"));
        m_pingPong->setToolTip(QStringLiteral("Depois da última imagem volta até a primeira (bom para GIF em repetição)"));
        form->addRow(QString(), m_pingPong);
        Q_UNUSED(current);
    } else {
        m_frames = new QSpinBox;
        m_frames->setObjectName(QStringLiteral("quadrosVolta"));
        m_frames->setRange(12, 720);
        m_frames->setValue(72);
        m_frames->setSuffix(QStringLiteral(" quadros por volta"));
        form->addRow(QStringLiteral("Rotação:"), m_frames);
    }
    root->addLayout(form);
    auto* note = new QLabel(QStringLiteral("O vídeo sai como as imagens estão na tela (janela, zoom, medidas e "
                                           "anotações). Para enviar fora do serviço, oculte antes os dados do "
                                           "paciente (Ctrl+Shift+H)."));
    note->setWordWrap(true);
    note->setStyleSheet(QStringLiteral("color: #888"));
    root->addWidget(note);
    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    box->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Exportar..."));
    connect(box, &QDialogButtonBox::accepted, this, &VideoExportDialog::accept);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(box);
}

VideoOptions VideoExportDialog::options() const
{
    VideoOptions o;
    o.format = video::Format(m_format->currentData().toInt());
    o.fps = m_fps->value();
    if (m_first) {
        o.first = std::min(m_first->value(), m_last->value()) - 1;
        o.last = std::max(m_first->value(), m_last->value()) - 1;
        o.pingPong = m_pingPong->isChecked();
    }
    if (m_frames)
        o.frames = m_frames->value();
    o.path = m_path;
    return o;
}

void VideoExportDialog::accept()
{
    const video::Format f = video::Format(m_format->currentData().toInt());
    const QString ext = video::extension(f);
    QSettings s;
    QString dir = s.value(QStringLiteral("video/pasta")).toString();
    if (dir.isEmpty())
        dir = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    const QString path = QFileDialog::getSaveFileName(this, windowTitle(), QDir(dir).filePath(m_baseName + QLatin1Char('.') + ext),
                                                      QStringLiteral("%1 (*.%2)").arg(video::formatName(f), ext));
    if (path.isEmpty())
        return;
    m_path = path;
    s.setValue(QStringLiteral("video/pasta"), QFileInfo(path).absolutePath());
    s.setValue(QStringLiteral("video/formato"), int(f));
    QDialog::accept();
}
