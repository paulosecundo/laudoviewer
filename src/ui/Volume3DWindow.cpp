#include "Volume3DWindow.h"
#include "core/GpuVolumeRender.h"
#include "core/Settings.h"
#include "Icons.h"
#include "VideoDialog.h"
#include <QClipboard>
#include <QFile>
#include <QMessageBox>
#include <QProgressDialog>
#include <QThread>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QSlider>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QShortcut>
#include <QTimer>
#include <QToolButton>
#include <QDateTime>
#include <QVBoxLayout>
#include <QWheelEvent>

static constexpr double kPi = 3.14159265358979;

Volume3DCanvas::Volume3DCanvas(QWidget* parent)
    : QWidget(parent), m_fullTimer(new QTimer(this)), m_spinTimer(new QTimer(this))
{
    m_spinTimer->setInterval(33);
    connect(m_spinTimer, &QTimer::timeout, this, [this]() {
        if (!m_grid || m_button != Qt::NoButton)
            return;
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        const double dt = std::clamp((now - m_lastSpin) / 1000.0, 0.0, 0.2);   // mesma velocidade com GPU ou CPU
        m_lastSpin = now;
        m_cam.rotate(m_spinSpeed * dt * kPi / 180, 0);
        rerender(true);
    });
    setMinimumSize(320, 320);
    setMouseTracking(false);
    setFocusPolicy(Qt::StrongFocus);
    m_fullTimer->setSingleShot(true);
    m_fullTimer->setInterval(120);
    connect(m_fullTimer, &QTimer::timeout, this, [this]() { rerender(false); });
}

void Volume3DCanvas::setGrid(const GridPtr& grid)
{
    m_grid = grid;
    m_preset = grid ? vr::defaultPreset(grid->modality) : 0;
    m_hasView = false; // o enquadramento é feito quando o widget tiver o tamanho final (resizeEvent)
    if (isVisible())
        setView(vr::View::Anterior);
}

void Volume3DCanvas::replaceGrid(const GridPtr& grid)
{
    m_grid = grid;
    rerender(false);
}

void Volume3DCanvas::setCrop(const Vec3& min, const Vec3& max)
{
    m_cropMin = min;
    m_cropMax = max;
    rerender(true);
}

void Volume3DCanvas::setClip(bool on, double fraction)
{
    m_clip = on;
    m_clipFraction = std::clamp(fraction, 0.0, 1.0);
    rerender(true);
}

vr::RenderOptions Volume3DCanvas::options() const
{
    vr::RenderOptions o;
    o.shift = m_shift;
    o.widthScale = m_scale;
    o.cropMin = m_cropMin;
    o.cropMax = m_cropMax;
    if (m_clip && m_grid) {
        double lo = 0, hi = 0;
        vr::depthRange(*m_grid, m_cam, &lo, &hi);
        o.clip = true;
        o.clipDepth = lo + (hi - lo) * m_clipFraction;
    }
    return o;
}

void Volume3DCanvas::setPreset(int index)
{
    if (index < 0 || index >= int(vr::presets().size()))
        return;
    m_preset = index;
    m_shift = 0;
    m_scale = 1;
    emit shiftChanged(m_shift);
    rerender(false);
}

void Volume3DCanvas::setView(vr::View v)
{
    if (!m_grid)
        return;
    if (!isVisible()) { // ainda sem tamanho: enquadra ao aparecer
        m_cam = vr::standardView(v, *m_grid, 1, 1);
        m_pendingView = int(v);
        m_hasView = false;
        return;
    }
    m_cam = vr::standardView(v, *m_grid, std::max(1, width()), std::max(1, height()));
    m_hasView = true;
    rerender(false);
}

void Volume3DCanvas::setWidthScale(double s)
{
    m_scale = std::clamp(s, 0.1, 5.0);
    emit shiftChanged(m_shift);
    rerender(false);
}

void Volume3DCanvas::setWindowMode(bool on)
{
    m_windowMode = on;
    setCursor(on ? Qt::SizeAllCursor : Qt::ArrowCursor);
}

void Volume3DCanvas::setShift(double s)
{
    m_shift = s;
    emit shiftChanged(s);
    rerender(false);
}

void Volume3DCanvas::setCamera(const vr::Camera& c)
{
    m_cam = c;
    m_hasView = true;
    rerender(false);
}

Volume3DCanvas::~Volume3DCanvas()
{
    vr::gpu::releaseGrid(m_grid.get());
}

QImage Volume3DCanvas::renderImage(int downscale, bool* gpu) const
{
    const vr::Preset& p = vr::presets()[size_t(m_preset)];
    const int w = std::max(1, width()), h = std::max(1, height());
    vr::RenderOptions o = options();
    if (appSettings().useGpu) {
        QImage img = vr::gpu::render(m_grid, m_cam, p, w, h, o);
        if (!img.isNull()) {
            if (gpu)
                *gpu = true;
            return img;
        }
    }
    if (gpu)
        *gpu = false;
    o.downscale = downscale;
    return vr::render(*m_grid, m_cam, p, w, h, o);
}

QString Volume3DCanvas::backend() const
{
    if (m_usedGpu)
        return QStringLiteral("GPU: %1").arg(vr::gpu::rendererName());
    return QStringLiteral("CPU: %1 núcleos").arg(QThread::idealThreadCount());
}

QImage Volume3DCanvas::renderFull() const
{
    if (!m_grid)
        return {};
    return renderImage(1, nullptr);
}

void Volume3DCanvas::rerender(bool interactive)
{
    if (!m_grid || width() <= 0 || height() <= 0)
        return;
    // Durante o arrasto, resolução reduzida; ao soltar, a imagem final
    // Na GPU a imagem já sai na resolução final; na CPU, resolução reduzida durante o arrasto e a final ao soltar
    const bool wasGpu = m_usedGpu;
    m_image = renderImage(interactive ? 3 : 1, &m_usedGpu);
    update();
    if (interactive && !m_usedGpu)
        m_fullTimer->start();
    if (wasGpu != m_usedGpu || !m_backendKnown) {
        m_backendKnown = true;
        emit backendChanged(backend());
    }
}

void Volume3DCanvas::showEvent(QShowEvent*)
{
    if (m_grid && !m_hasView)
        setView(vr::View(m_pendingView));
}

void Volume3DCanvas::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.fillRect(rect(), Qt::black);
    if (!m_image.isNull())
        p.drawImage(rect(), m_image);
    // Orientação: letras nas bordas pela direção da tela no paciente
    auto label = [](const Vec3& v) {
        QString s;
        const double ax[3] = {std::abs(v.x), std::abs(v.y), std::abs(v.z)};
        const char* pos[3] = {"L", "P", "H"}; // mesmas letras dos viewports
        const char* neg[3] = {"R", "A", "F"};
        const double comp[3] = {v.x, v.y, v.z};
        int order[3] = {0, 1, 2};
        std::sort(order, order + 3, [&](int a, int b) { return ax[a] > ax[b]; });
        for (int i = 0; i < 2; ++i)
            if (ax[order[i]] > 0.35)
                s += QLatin1String(comp[order[i]] > 0 ? pos[order[i]] : neg[order[i]]);
        return s;
    };
    p.setPen(QColor(255, 210, 60));
    QFont f = font();
    f.setBold(true);
    p.setFont(f);
    const Vec3 r = m_cam.right, u = m_cam.up;
    p.drawText(rect().adjusted(6, 0, -6, 0), Qt::AlignVCenter | Qt::AlignRight, label(r));
    p.drawText(rect().adjusted(6, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft, label(-r));
    p.drawText(rect().adjusted(0, 4, 0, -4), Qt::AlignHCenter | Qt::AlignTop, label(u));
    p.drawText(rect().adjusted(0, 4, 0, -4), Qt::AlignHCenter | Qt::AlignBottom, label(-u));
}

void Volume3DCanvas::resizeEvent(QResizeEvent*)
{
    if (m_grid && !m_hasView && isVisible())
        setView(vr::View(m_pendingView));
    else
        rerender(true);
}

void Volume3DCanvas::setSpinning(bool on)
{
    if (on == m_spinTimer->isActive())
        return;
    if (on) {
        m_lastSpin = QDateTime::currentMSecsSinceEpoch();
        m_spinTimer->start();
    } else {
        m_spinTimer->stop();
        rerender(false);   // imagem cheia ao parar
    }
    emit spinningChanged(on);
}

bool Volume3DCanvas::spinning() const
{
    return m_spinTimer->isActive();
}

void Volume3DCanvas::mousePressEvent(QMouseEvent* e)
{
    m_last = e->pos();
    m_button = e->button();
    m_shiftDrag = m_windowMode || (e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier));
}

void Volume3DCanvas::mouseMoveEvent(QMouseEvent* e)
{
    if (m_button == Qt::NoButton || !m_grid)
        return;
    const QPoint d = e->pos() - m_last;
    m_last = e->pos();
    if (m_button == Qt::LeftButton && m_shiftDrag) {
        // Janelamento: vertical = nível (para cima mostra mais tecido), horizontal = largura (direita alarga)
        const bool rel = vr::presets()[size_t(m_preset)].relative;
        m_shift += d.y() * (rel ? 0.004 : 4.0);
        m_scale = std::clamp(m_scale * std::pow(1.01, d.x()), 0.1, 5.0);
        emit shiftChanged(m_shift);
    } else if (m_button == Qt::LeftButton) {
        m_cam.rotate(d.x() * kPi / 360, d.y() * kPi / 360);
    } else if (m_button == Qt::RightButton) {
        m_cam.mmPerPixel *= std::pow(1.01, d.y());
    } else if (m_button == Qt::MiddleButton) {
        m_cam.center = m_cam.center - m_cam.right * (d.x() * m_cam.mmPerPixel) + m_cam.up * (d.y() * m_cam.mmPerPixel);
    }
    rerender(true);
}

void Volume3DCanvas::mouseReleaseEvent(QMouseEvent*)
{
    m_button = Qt::NoButton;
    m_fullTimer->stop();
    rerender(false);
}

void Volume3DCanvas::wheelEvent(QWheelEvent* e)
{
    m_cam.mmPerPixel *= std::pow(0.999, e->angleDelta().y());
    rerender(true);
}

// ---------------------------------------------------------------- janela

Volume3DWindow::Volume3DWindow(const GridPtr& grid, const QString& title, QWidget* parent)
    : QWidget(parent, Qt::Window), m_canvas(new Volume3DCanvas(this)), m_presets(new QComboBox(this)),
      m_info(new QLabel(this)), m_grid(grid)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(QStringLiteral("3D — %1").arg(title));
    resize(820, 860);

    auto* bar = new QHBoxLayout;
    bar->addWidget(new QLabel(QStringLiteral("Preset:"), this));
    for (const vr::Preset& p : vr::presets())
        m_presets->addItem(p.name);
    bar->addWidget(m_presets);
    bar->addSpacing(12);
    struct ViewDef { const char* text; const char* tip; vr::View v; const char* key; };
    const ViewDef views[] = {{"A", "Vista anterior", vr::View::Anterior, "1"},
                             {"P", "Vista posterior", vr::View::Posterior, "2"},
                             {"D", "Vista pela direita do paciente", vr::View::Right, "3"},
                             {"E", "Vista pela esquerda do paciente", vr::View::Left, "4"},
                             {"S", "Vista superior", vr::View::Superior, "5"},
                             {"I", "Vista inferior", vr::View::Inferior, "6"}};
    for (const ViewDef& d : views) {
        auto* b = new QToolButton(this);
        b->setText(QString::fromLatin1(d.text));
        b->setToolTip(QStringLiteral("%1 (%2)").arg(QString::fromUtf8(d.tip), QString::fromLatin1(d.key)));
        b->setMinimumWidth(28);
        const vr::View v = d.v;
        connect(b, &QToolButton::clicked, this, [this, v]() { m_canvas->setView(v); });
        auto* sc = new QShortcut(QKeySequence(QString::fromLatin1(d.key)), this);
        connect(sc, &QShortcut::activated, this, [this, v]() { m_canvas->setView(v); });
        bar->addWidget(b);
    }
    bar->addSpacing(12);
    m_windowTool = new QToolButton(this);
    m_windowTool->setText(QStringLiteral("Janela"));
    m_windowTool->setIcon(icons::get(QStringLiteral("wl")));
    m_windowTool->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_windowTool->setCheckable(true);
    m_windowTool->setToolTip(QStringLiteral("Arrastar ajusta a janela (W): vertical = nível, horizontal = largura. "
                                            "Sem o botão, Shift + arrastar faz o mesmo."));
    auto* winKey = new QShortcut(QKeySequence(QStringLiteral("W")), this);
    connect(winKey, &QShortcut::activated, m_windowTool, &QToolButton::toggle);
    connect(m_windowTool, &QToolButton::toggled, m_canvas, &Volume3DCanvas::setWindowMode);
    bar->addWidget(m_windowTool);
    m_spinTool = new QToolButton(this);
    m_spinTool->setText(QStringLiteral("Girar"));
    m_spinTool->setIcon(icons::get(QStringLiteral("rotate")));
    m_spinTool->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_spinTool->setCheckable(true);
    m_spinTool->setToolTip(QStringLiteral("Gira o volume sem parar em torno do eixo vertical (R). "
                                          "Clique de novo para parar."));
    auto* spinKey = new QShortcut(QKeySequence(QStringLiteral("R")), this);
    connect(spinKey, &QShortcut::activated, m_spinTool, &QToolButton::toggle);
    connect(m_spinTool, &QToolButton::toggled, m_canvas, &Volume3DCanvas::setSpinning);
    connect(m_canvas, &Volume3DCanvas::spinningChanged, m_spinTool, [this](bool on) {
        const QSignalBlocker b(m_spinTool);
        m_spinTool->setChecked(on);
    });
    bar->addWidget(m_spinTool);
    auto* copy = new QPushButton(QStringLiteral("Copiar"), this);
    copy->setObjectName(QStringLiteral("copiar3d"));
    copy->setShortcut(QKeySequence(QStringLiteral("Ctrl+C")));
    copy->setToolTip(QStringLiteral("Copia a imagem 3D para colar no Word, e-mail ou outro programa (Ctrl+C)"));
    connect(copy, &QPushButton::clicked, this, [this]() {
        const QImage img = m_canvas->renderFull();
        if (!img.isNull())
            QApplication::clipboard()->setImage(img);
    });
    bar->addWidget(copy);
    auto* save = new QPushButton(QStringLiteral("Salvar imagem..."), this);
    connect(save, &QPushButton::clicked, this, [this]() {
        const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Salvar imagem 3D"),
                                                          QStringLiteral("3D.png"), QStringLiteral("PNG (*.png)"));
        if (!path.isEmpty())
            saveImage(path);
    });
    bar->addWidget(save);
    auto* videoButton = new QPushButton(QStringLiteral("Vídeo..."), this);
    videoButton->setObjectName(QStringLiteral("video3d"));
    videoButton->setToolTip(QStringLiteral("Grava uma volta completa do 3D em MP4, GIF ou AVI"));
    connect(videoButton, &QPushButton::clicked, this, [this]() {
        VideoExportDialog dlg(VideoExportDialog::Source::Rotation, 0, 0, 24, QStringLiteral("rotacao_3d"), this);
        if (dlg.exec() != QDialog::Accepted)
            return;
        const VideoOptions o = dlg.options();
        QString err;
        if (!exportRotation(o.path, o.format, o.frames, o.fps, &err) && err != QStringLiteral("Cancelado."))
            QMessageBox::warning(this, QStringLiteral("Vídeo 3D"), err);
    });
    bar->addWidget(videoButton);
    bar->addStretch();

    // Janelamento: nível e largura da função de transferência
    auto* barW = new QHBoxLayout;
    barW->addWidget(new QLabel(QStringLiteral("Nível:"), this));
    m_level = new QSlider(Qt::Horizontal, this);
    m_level->setObjectName(QStringLiteral("nivel3d"));
    m_level->setRange(-1000, 1000);
    m_level->setMinimumWidth(160);
    m_level->setToolTip(QStringLiteral("Desloca a função de transferência (HU; nos presets de RM, % da faixa)"));
    barW->addWidget(m_level);
    m_levelLabel = new QLabel(this);
    m_levelLabel->setMinimumWidth(70);
    barW->addWidget(m_levelLabel);
    barW->addSpacing(8);
    barW->addWidget(new QLabel(QStringLiteral("Largura:"), this));
    m_width = new QSlider(Qt::Horizontal, this);
    m_width->setObjectName(QStringLiteral("largura3d"));
    m_width->setRange(10, 500);
    m_width->setValue(100);
    m_width->setMinimumWidth(160);
    m_width->setToolTip(QStringLiteral("Largura da transição: menos = mais contraste; mais = transições suaves"));
    barW->addWidget(m_width);
    m_widthLabel = new QLabel(this);
    m_widthLabel->setMinimumWidth(50);
    barW->addWidget(m_widthLabel);
    auto* reset = new QPushButton(QStringLiteral("Janela padrão"), this);
    connect(reset, &QPushButton::clicked, this, [this]() {
        m_canvas->setWidthScale(1);
        m_canvas->setShift(0);
    });
    barW->addWidget(reset);
    barW->addStretch();
    connect(m_level, &QSlider::valueChanged, this, [this](int v) {
        if (m_syncingWindow)
            return;
        const bool rel = vr::presets()[size_t(m_canvas->preset())].relative;
        m_canvas->setShift(rel ? v / 1000.0 : v);
    });
    connect(m_width, &QSlider::valueChanged, this, [this](int v) {
        if (!m_syncingWindow)
            m_canvas->setWidthScale(v / 100.0);
    });

    // Recorte
    auto* bar2 = new QHBoxLayout;
    m_removeTable = new QCheckBox(QStringLiteral("Remover mesa"), this);
    m_removeTable->setToolTip(QStringLiteral("TC: apaga a mesa e o que estiver fora do corpo"));
    m_removeTable->setEnabled(grid && grid->modality == QLatin1String("CT"));
    bar2->addWidget(m_removeTable);
    bar2->addSpacing(12);
    m_clipOn = new QCheckBox(QStringLiteral("Corte frontal"), this);
    m_clipOn->setToolTip(QStringLiteral("Remove a parte do volume mais próxima de quem olha, paralela à tela"));
    bar2->addWidget(m_clipOn);
    m_clipDepth = new QSlider(Qt::Horizontal, this);
    m_clipDepth->setRange(0, 1000);
    m_clipDepth->setValue(500);
    m_clipDepth->setEnabled(false);
    m_clipDepth->setMinimumWidth(160);
    bar2->addWidget(m_clipDepth);
    bar2->addSpacing(12);
    auto* cropButton = new QToolButton(this);
    cropButton->setText(QStringLiteral("Caixa de recorte"));
    cropButton->setCheckable(true);
    bar2->addWidget(cropButton);
    auto* cropReset = new QPushButton(QStringLiteral("Restaurar recorte"), this);
    bar2->addWidget(cropReset);
    bar2->addStretch();

    m_cropPanel = new QWidget(this);
    auto* grid2 = new QGridLayout(m_cropPanel);
    grid2->setContentsMargins(0, 0, 0, 0);
    const char* axes[3][3] = {{"Direita", "Esquerda", "D–E"}, {"Anterior", "Posterior", "A–P"}, {"Pés", "Cabeça", "Pés–cabeça"}};
    for (int a = 0; a < 3; ++a) {
        grid2->addWidget(new QLabel(QString::fromUtf8(axes[a][2]), m_cropPanel), a, 0);
        for (int w = 0; w < 2; ++w) {
            auto* sl = new QSlider(Qt::Horizontal, m_cropPanel);
            sl->setRange(0, 100);
            sl->setValue(w == 0 ? 0 : 100);
            sl->setToolTip(QStringLiteral("%1 %2").arg(w == 0 ? QStringLiteral("Recorta a partir de:")
                                                               : QStringLiteral("Recorta até:"),
                                                       QString::fromUtf8(axes[a][w])));
            connect(sl, &QSlider::valueChanged, this, &Volume3DWindow::applyCrop);
            m_crop[a][w] = sl;
            grid2->addWidget(sl, a, 1 + w);
        }
    }
    m_cropPanel->setVisible(false);
    connect(cropButton, &QToolButton::toggled, m_cropPanel, &QWidget::setVisible);
    connect(cropReset, &QPushButton::clicked, this, [this]() {
        for (auto& axis : m_crop) {
            axis[0]->setValue(0);
            axis[1]->setValue(100);
        }
        m_clipOn->setChecked(false);
    });
    auto clipChanged = [this]() {
        m_clipDepth->setEnabled(m_clipOn->isChecked());
        m_canvas->setClip(m_clipOn->isChecked(), m_clipDepth->value() / 1000.0);
    };
    connect(m_clipOn, &QCheckBox::toggled, this, clipChanged);
    connect(m_clipDepth, &QSlider::valueChanged, this, clipChanged);
    connect(m_clipDepth, &QSlider::sliderReleased, this, clipChanged);
    connect(m_removeTable, &QCheckBox::toggled, this, [this](bool on) {
        if (on && !m_tableless) {
            QApplication::setOverrideCursor(Qt::WaitCursor);
            m_tableless = vr::removeTable(*m_grid);
            QApplication::restoreOverrideCursor();
        }
        m_canvas->replaceGrid(on ? m_tableless : m_grid);
    });

    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(6, 6, 6, 6);
    lay->addLayout(bar);
    lay->addLayout(barW);
    lay->addLayout(bar2);
    lay->addWidget(m_cropPanel);
    lay->addWidget(m_canvas, 1);
    lay->addWidget(m_info);
    m_info->setStyleSheet(QStringLiteral("color: gray"));

    m_canvas->setGrid(grid);
    m_presets->setCurrentIndex(m_canvas->preset());
    connect(m_presets, &QComboBox::currentIndexChanged, m_canvas, &Volume3DCanvas::setPreset);
    connect(m_presets, &QComboBox::currentIndexChanged, this, &Volume3DWindow::updateInfo);
    connect(m_canvas, &Volume3DCanvas::shiftChanged, this, &Volume3DWindow::updateInfo);
    connect(m_canvas, &Volume3DCanvas::backendChanged, this, &Volume3DWindow::updateInfo);
    updateInfo();
}

void Volume3DWindow::applyCrop()
{
    Vec3 lo, hi;
    double* mins[3] = {&lo.x, &lo.y, &lo.z};
    double* maxs[3] = {&hi.x, &hi.y, &hi.z};
    for (int a = 0; a < 3; ++a) {
        *mins[a] = std::min(m_crop[a][0]->value(), m_crop[a][1]->value()) / 100.0;
        *maxs[a] = std::max(m_crop[a][0]->value(), m_crop[a][1]->value()) / 100.0;
    }
    m_canvas->setCrop(lo, hi);
}

void Volume3DWindow::updateInfo()
{
    const QLocale br(QLocale::Portuguese, QLocale::Brazil);
    const vr::Preset& p = vr::presets()[size_t(m_canvas->preset())];
    const double s = m_canvas->shift();
    const QString sign = s > 0 ? QStringLiteral("+") : QString();
    const QString level = p.relative ? QStringLiteral("%1%2 %").arg(sign, br.toString(s * 100, 'f', 0))
                                     : QStringLiteral("%1%2 HU").arg(sign, br.toString(s, 'f', 0));
    const QString width = QStringLiteral("%1 %").arg(br.toString(m_canvas->widthScale() * 100, 'f', 0));
    if (m_level) {   // controles acompanham o arraste com o mouse
        m_syncingWindow = true;
        m_level->setValue(int(std::lround(p.relative ? s * 1000 : s)));
        m_width->setValue(int(std::lround(m_canvas->widthScale() * 100)));
        m_levelLabel->setText(level);
        m_widthLabel->setText(width);
        m_syncingWindow = false;
    }
    m_info->setText(QStringLiteral("Arrastar: girar · Shift+arrastar ou W: janela (vertical nível, horizontal largura) · "
                                   "botão direito ou roda: zoom · meio: mover · 1–6: vistas · voxel %1 mm · %2")
                        .arg(br.toString(m_grid ? m_grid->spacing : 0, 'f', 2), m_canvas->backend()));
}

bool Volume3DWindow::exportRotation(const QString& path, video::Format format, int frames, double fps, QString* error)
{
    const bool spinning = m_canvas->spinning();
    m_canvas->setSpinning(false);
    const vr::Camera start = m_canvas->camera();
    const QImage first = m_canvas->renderFull();
    if (first.isNull()) {
        if (error)
            *error = QStringLiteral("Sem imagem 3D.");
        return false;
    }
    video::Writer writer;
    QString err;
    bool ok = writer.open(path, format, first.size(), fps, &err);
    QProgressDialog progress(QStringLiteral("Gravando a rotação..."), QStringLiteral("Cancelar"), 0, frames, this);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(500);
    constexpr double kTwoPi = 6.283185307179586;
    for (int i = 0; ok && i < frames; ++i) {
        vr::Camera c = start;
        c.rotate(kTwoPi * i / frames, 0);
        m_canvas->setCamera(c);
        ok = writer.addFrame(i == 0 ? first : m_canvas->renderFull());
        if (!ok)
            err = QStringLiteral("Falha ao gravar o quadro %1.").arg(i + 1);
        progress.setValue(i + 1);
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
    m_canvas->setCamera(start);
    m_canvas->setSpinning(spinning);
    if (!ok) {
        QFile::remove(path);
        if (error)
            *error = err;
    }
    return ok;
}

bool Volume3DWindow::saveImage(const QString& path) const
{
    return m_canvas->renderFull().save(path);
}
