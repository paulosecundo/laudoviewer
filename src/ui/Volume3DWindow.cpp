#include "Volume3DWindow.h"

#include <QComboBox>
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
#include <QVBoxLayout>
#include <QWheelEvent>

static constexpr double kPi = 3.14159265358979;

Volume3DCanvas::Volume3DCanvas(QWidget* parent) : QWidget(parent), m_fullTimer(new QTimer(this))
{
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

void Volume3DCanvas::setPreset(int index)
{
    if (index < 0 || index >= int(vr::presets().size()))
        return;
    m_preset = index;
    m_shift = 0;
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

QImage Volume3DCanvas::renderFull() const
{
    if (!m_grid)
        return {};
    return vr::render(*m_grid, m_cam, vr::presets()[size_t(m_preset)], std::max(1, width()), std::max(1, height()),
                      m_shift, 1);
}

void Volume3DCanvas::rerender(bool interactive)
{
    if (!m_grid || width() <= 0 || height() <= 0)
        return;
    // Durante o arrasto, resolução reduzida; ao soltar, a imagem final
    m_image = vr::render(*m_grid, m_cam, vr::presets()[size_t(m_preset)], width(), height(), m_shift,
                         interactive ? 3 : 1);
    update();
    if (interactive)
        m_fullTimer->start();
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

void Volume3DCanvas::mousePressEvent(QMouseEvent* e)
{
    m_last = e->pos();
    m_button = e->button();
    m_shiftDrag = e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier);
}

void Volume3DCanvas::mouseMoveEvent(QMouseEvent* e)
{
    if (m_button == Qt::NoButton || !m_grid)
        return;
    const QPoint d = e->pos() - m_last;
    m_last = e->pos();
    if (m_button == Qt::LeftButton && m_shiftDrag) {
        // Para cima/direita: limiar mais baixo (mostra mais); faixa relativa nos presets de RM
        const bool rel = vr::presets()[size_t(m_preset)].relative;
        m_shift += (d.y() - d.x()) * (rel ? 0.004 : 4.0);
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
    auto* reset = new QPushButton(QStringLiteral("Limiar padrão"), this);
    connect(reset, &QPushButton::clicked, this, [this]() { m_canvas->setShift(0); });
    bar->addWidget(reset);
    auto* save = new QPushButton(QStringLiteral("Salvar imagem..."), this);
    connect(save, &QPushButton::clicked, this, [this]() {
        const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Salvar imagem 3D"),
                                                          QStringLiteral("3D.png"), QStringLiteral("PNG (*.png)"));
        if (!path.isEmpty())
            saveImage(path);
    });
    bar->addWidget(save);
    bar->addStretch();

    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(6, 6, 6, 6);
    lay->addLayout(bar);
    lay->addWidget(m_canvas, 1);
    lay->addWidget(m_info);
    m_info->setStyleSheet(QStringLiteral("color: gray"));

    m_canvas->setGrid(grid);
    m_presets->setCurrentIndex(m_canvas->preset());
    connect(m_presets, &QComboBox::currentIndexChanged, m_canvas, &Volume3DCanvas::setPreset);
    connect(m_presets, &QComboBox::currentIndexChanged, this, &Volume3DWindow::updateInfo);
    connect(m_canvas, &Volume3DCanvas::shiftChanged, this, &Volume3DWindow::updateInfo);
    updateInfo();
}

void Volume3DWindow::updateInfo()
{
    const QLocale br(QLocale::Portuguese, QLocale::Brazil);
    const vr::Preset& p = vr::presets()[size_t(m_canvas->preset())];
    QString shift;
    if (std::abs(m_canvas->shift()) > 1e-9)
        shift = p.relative ? QStringLiteral(" · limiar %1%2 %")
                                 .arg(m_canvas->shift() > 0 ? QStringLiteral("+") : QString())
                                 .arg(br.toString(m_canvas->shift() * 100, 'f', 0))
                           : QStringLiteral(" · limiar %1%2 HU")
                                 .arg(m_canvas->shift() > 0 ? QStringLiteral("+") : QString())
                                 .arg(br.toString(m_canvas->shift(), 'f', 0));
    m_info->setText(QStringLiteral("Arrastar: girar · Shift+arrastar: limiar · botão direito ou roda: zoom · "
                                   "meio: mover · 1–6: vistas · voxel %1 mm%2")
                        .arg(br.toString(m_grid ? m_grid->spacing : 0, 'f', 2), shift));
}

bool Volume3DWindow::saveImage(const QString& path) const
{
    return m_canvas->renderFull().save(path);
}
