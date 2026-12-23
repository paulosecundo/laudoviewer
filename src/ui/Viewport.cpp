#include "Viewport.h"
#include "core/DerivedImages.h"
#include "core/HangingProtocol.h"
#include <QPolygonF>
#include <QGuiApplication>
#include "core/DicomUtils.h"
#include "core/ImageCache.h"
#include "core/Render.h"
#include "core/Settings.h"
#include "core/Vertebrae.h"
#include "core/DisplayOrientation.h"
#include "Icons.h"

#include <QInputDialog>
#include <QApplication>
#include <QPointer>
#include <QtConcurrent/QtConcurrentRun>
#include <QDateTime>
#include <QDragEnterEvent>
#include <QLocale>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>
#include <algorithm>
#include <cmath>

namespace {
Viewport::PaintHook s_paintHook;
Viewport::MouseHook s_mouseHook;
QList<Viewport*> s_viewports;
} // namespace

static const char* kSeriesMime = "application/x-laudoviewer-series";

static QString num(double v, int prec = 1)
{
    return QLocale(QLocale::Portuguese, QLocale::Brazil).toString(v, 'f', prec);
}

Viewport::Viewport(QWidget* parent) : QWidget(parent)
{
    s_viewports.append(this);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setAcceptDrops(true);
    refreshCursor();
    setMinimumSize(120, 120);
    connect(&m_cine, &QTimer::timeout, this, [this]() {
        if (imageCount() > 1)
            setIndex((m_index + 1) % imageCount());
    });
}

// ---------------------------------------------------------------- dados

void Viewport::setSeries(const StudyPtr& study, const SeriesPtr& series, int index)
{
    m_cine.stop();
    m_study = study;
    m_series = series;
    m_windowSet = false;
    m_invert = false;
    m_hasDraft = false;
    m_defFlipH = m_defFlipV = false;
    m_alignH = 0;
    // cortes gravados fora da orientação padrão (ex.: RM de mamas) giram/espelham sozinhos
    m_autoRotation = 0;
    m_autoFlipH = false;
    if (appSettings().autoOrient && series && series->hasOrientation && series->modality != QLatin1String("MG")) {
        const orient::Transform t = orient::standardDisplay(series->rowDir, series->colDir);
        m_autoRotation = t.rotation;
        m_autoFlipH = t.flipH;
    }
    m_caption.clear();
    resetView();
    const int n = imageCount();
    m_index = index >= 0 ? std::min(index, n - 1) : 0;
    loadCurrent();
    if (m_series)
        ImageCache::instance().prefetch(m_series, m_index, this);
    emit imageChanged(this);
}

Viewport::Content Viewport::content() const
{
    Content c;
    c.study = m_study;
    c.series = m_series;
    c.index = m_index;
    c.caption = m_caption;
    c.view = viewState();
    c.center = m_wc;
    c.width = m_ww;
    c.windowSet = m_windowSet;
    c.invert = m_invert;
    c.flipH = m_flipH;
    c.flipV = m_flipV;
    c.defFlipH = m_defFlipH;
    c.defFlipV = m_defFlipV;
    c.autoFlipH = m_autoFlipH;
    c.rotation = m_rotation;
    c.autoRotation = m_autoRotation;
    c.alignH = m_alignH;
    return c;
}

void Viewport::setContent(const Content& c)
{
    setSeries(c.study, c.series, c.index);
    clearCrosshair();
    m_caption = c.caption;
    m_flipH = c.flipH;
    m_flipV = c.flipV;
    m_defFlipH = c.defFlipH;
    m_defFlipV = c.defFlipV;
    m_autoFlipH = c.autoFlipH;
    m_rotation = c.rotation;
    m_autoRotation = c.autoRotation;
    m_alignH = c.alignH;
    if (m_series) {
        m_invert = c.invert;
        if (c.windowSet)
            setWindow(c.center, c.width);
    }
    restoreViewState(c.view);
}

void Viewport::setSeriesKeepingDisplay(const StudyPtr& study, const SeriesPtr& series)
{
    const int autoRotation = m_autoRotation, rotation = m_rotation;
    const bool autoFlipH = m_autoFlipH, flipH = m_flipH, flipV = m_flipV, defFlipH = m_defFlipH,
               defFlipV = m_defFlipV, invert = m_invert, windowSet = m_windowSet;
    const int alignH = m_alignH;
    const double zoom = m_zoom, center = m_wc, width = m_ww;
    const QPointF pan = this->pan();
    setSeries(study, series);
    m_autoRotation = autoRotation;
    m_autoFlipH = autoFlipH;
    m_defFlipH = defFlipH;
    m_defFlipV = defFlipV;
    m_alignH = alignH;
    m_rotation = rotation;
    m_flipH = flipH;
    m_flipV = flipV;
    m_invert = invert;
    m_zoom = zoom;
    setPan(pan);
    setWindow(center, width);
    m_windowSet = windowSet;
    update();
}

void Viewport::updateSeries(const StudyPtr& study, const SeriesPtr& series)
{
    if (!series)
        return;
    const QString key = currentRef() ? currentRef()->key() : QString();
    const bool wasEmpty = imageCount() == 0;
    m_study = study;
    m_series = series;
    int idx = -1;
    if (!key.isEmpty())
        for (int i = 0; i < imageCount(); ++i)
            if (m_series->images[i].key() == key) {
                idx = i;
                break;
            }
    const bool found = idx >= 0;
    if (!found)
        idx = std::clamp(m_index, 0, std::max(0, imageCount() - 1));
    const bool changed = !found || wasEmpty;
    m_index = idx;
    if (changed || !m_image)
        loadCurrent();
    update();
    emit imageChanged(this);
}

void Viewport::clear()
{
    m_cine.stop();
    m_caption.clear();
    m_study.reset();
    m_series.reset();
    m_image.reset();
    m_rendered = QImage();
    update();
}

const ImageRef* Viewport::currentRef() const
{
    if (!m_series || m_index < 0 || m_index >= imageCount())
        return nullptr;
    return &m_series->images[m_index];
}

Viewport::~Viewport()
{
    ImageCache::instance().cancelPrefetch(this);
    s_viewports.removeAll(this);
}

void Viewport::setPaintHook(PaintHook hook)
{
    s_paintHook = std::move(hook);
    updateAll();
}

void Viewport::setMouseHook(MouseHook hook)
{
    s_mouseHook = std::move(hook);
}

void Viewport::updateAll()
{
    for (Viewport* v : s_viewports)
        v->update();
}

QList<Viewport*> Viewport::all()
{
    return s_viewports;
}

QString Viewport::imageKey() const
{
    const ImageRef* r = currentRef();
    return r ? r->key() : QString();
}

void Viewport::setIndex(int i)
{
    if (!m_series || imageCount() == 0)
        return;
    i = std::clamp(i, 0, imageCount() - 1);
    if (i == m_index && m_image)
        return;
    // imagem fora da memória (pulo grande ou o pré-carregamento ainda não chegou): recomeça o pré-carregamento daqui
    const bool miss = !ImageCache::instance().peek(m_series->images[i]);
    m_index = i;
    imageAboutToChange();
    loadCurrent();
    if (miss)
        ImageCache::instance().prefetch(m_series, i, this);
    emit imageChanged(this);
}

void Viewport::setIndexDeferred(int i)
{
    if (!m_series || imageCount() == 0)
        return;
    i = std::clamp(i, 0, imageCount() - 1);
    if (i == m_index && m_image && !m_loadPending)
        return;
    if (!m_image || ImageCache::instance().peek(m_series->images[i])) {
        setIndex(i);
        return;
    }
    m_index = i;
    imageAboutToChange();
    m_loadPending = true;
    startDeferredLoad();
    emit imageChanged(this);
    update();
}

void Viewport::startDeferredLoad()
{
    if (m_loadInFlight || !m_series)
        return;
    m_loadInFlight = true;
    const ImageRef ref = m_series->images[m_index];
    const SeriesInfo* s = m_series.get();
    QPointer<Viewport> self(this);
    (void)QtConcurrent::run([ref, self, s]() {
        ImageCache::instance().get(ref);
        QMetaObject::invokeMethod(qApp, [self, s]() {
            if (self)
                self->deferredLoaded(s);
        }, Qt::QueuedConnection);
    });
}

void Viewport::deferredLoaded(const SeriesInfo* s)
{
    m_loadInFlight = false;
    Q_UNUSED(s)   // série trocada no meio: o índice atual decide o que ler
    if (!m_loadPending || !currentRef())
        return;
    if (!ImageCache::instance().peek(*currentRef())) {   // a rolagem andou enquanto lia: lê a imagem atual
        startDeferredLoad();
        return;
    }
    loadCurrent();
    ImageCache::instance().prefetch(m_series, m_index, this);
    for (Viewport* v : s_viewports)   // linhas de referência dos outros quadros usam o plano desta imagem
        if (v != this)
            v->update();
}

void Viewport::loadCurrent()
{
    m_loadPending = false;
    m_error.clear();
    const ImageRef* ref = currentRef();
    if (!ref) {
        m_image.reset();
        update();
        return;
    }
    QString err;
    ImagePtr img = ImageCache::instance().get(*ref, &err);
    if (!img) {
        m_error = err;
        m_image.reset();
    } else {
        const bool sizeChanged = !m_image || m_image->width != img->width || m_image->height != img->height;
        m_image = img;
        if (!m_windowSet) {
            m_wc = img->hasWindow ? img->windowCenter : img->autoCenter;
            m_ww = img->hasWindow ? img->windowWidth : img->autoWidth;
        }
        if (img->frameTimeMs > 0 && !m_cine.isActive())
            m_fps = std::clamp(1000.0 / img->frameTimeMs, 1.0, 120.0);
        if (sizeChanged)
            m_pan = QPointF();
    }
    m_dirty = true;
    update();
}

// ---------------------------------------------------------------- estado de exibição

// Cursor de cada ferramenta: mira fina no ponto ativo e, ao lado, a figura da ferramenta (a mesma da barra) sobre um
// fundo escuro, para aparecer em imagens claras e escuras.
QCursor Viewport::toolCursor(Tool t)
{
    static QHash<int, QCursor> cache;
    const auto it = cache.find(int(t));
    if (it != cache.end())
        return *it;
    QString name;
    switch (t) {
    case Tool::WindowLevel: name = QStringLiteral("wl"); break;
    case Tool::Pan: name = QStringLiteral("pan"); break;
    case Tool::Zoom: name = QStringLiteral("zoom"); break;
    case Tool::Length: name = QStringLiteral("length"); break;
    case Tool::Angle: name = QStringLiteral("angle"); break;
    case Tool::Cobb: name = QStringLiteral("cobb"); break;
    case Tool::Ellipse: name = QStringLiteral("ellipse"); break;
    case Tool::Rectangle: name = QStringLiteral("rectangle"); break;
    case Tool::Probe: name = QStringLiteral("probe"); break;
    case Tool::Arrow: name = QStringLiteral("arrow"); break;
    case Tool::Magnifier: name = QStringLiteral("magnifier"); break;
    case Tool::Bidimensional: name = QStringLiteral("bidim"); break;
    case Tool::Crosshair: name = QStringLiteral("crosshair"); break;
    case Tool::Scroll: name = QStringLiteral("scroll"); break;
    case Tool::Polygon: name = QStringLiteral("polygon"); break;
    case Tool::Polyline: name = QStringLiteral("polyline"); break;
    case Tool::Vertebra: name = QStringLiteral("vertebra"); break;
    case Tool::Text: name = QStringLiteral("text"); break;
    case Tool::Freehand: name = QStringLiteral("freehand"); break;
    }
    const int size = 32;
    const QPoint hot(7, 7);
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    {
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        // mira: contorno preto e traço branco
        for (int pass = 0; pass < 2; ++pass) {
            p.setPen(QPen(pass == 0 ? QColor(0, 0, 0, 200) : QColor(255, 255, 255), pass == 0 ? 3 : 1, Qt::SolidLine,
                          Qt::FlatCap));
            p.drawLine(QPointF(hot.x() + 0.5, 0), QPointF(hot.x() + 0.5, hot.y() - 2));
            p.drawLine(QPointF(hot.x() + 0.5, hot.y() + 3), QPointF(hot.x() + 0.5, 2 * hot.y() + 1));
            p.drawLine(QPointF(0, hot.y() + 0.5), QPointF(hot.x() - 2, hot.y() + 0.5));
            p.drawLine(QPointF(hot.x() + 3, hot.y() + 0.5), QPointF(2 * hot.x() + 1, hot.y() + 0.5));
        }
        const QRectF badge(12, 12, 20, 20);
        p.setPen(QPen(QColor(255, 255, 255, 90), 1));
        p.setBrush(QColor(20, 20, 22, 215));
        p.drawRoundedRect(badge.adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
        p.drawPixmap(badge.adjusted(2, 2, -2, -2).toRect(), icons::get(name).pixmap(32, 32));
    }
    const QCursor c(pm, hot.x(), hot.y());
    cache.insert(int(t), c);
    return c;
}

void Viewport::refreshCursor()
{
    setCursor(toolCursor(m_tool));
}

void Viewport::setTool(Tool t)
{
    m_tool = t;
    m_hasDraft = false;
    refreshCursor();
    update();
}

void Viewport::setButtonTool(Qt::MouseButton button, Tool t)
{
    if (button == Qt::RightButton)
        m_rightTool = t;
    else if (button == Qt::MiddleButton)
        m_middleTool = t;
    else
        setTool(t);
}

void Viewport::setModifierTool(Qt::KeyboardModifier modifier, Tool t)
{
    (modifier == Qt::ShiftModifier ? m_shiftTool : m_ctrlTool) = t;
}

Tool Viewport::modifierTool(Qt::KeyboardModifier modifier) const
{
    return modifier == Qt::ShiftModifier ? m_shiftTool : m_ctrlTool;
}

Tool Viewport::buttonTool(Qt::MouseButton button) const
{
    return button == Qt::RightButton ? m_rightTool : button == Qt::MiddleButton ? m_middleTool : m_tool;
}

void Viewport::setActive(bool a)
{
    if (m_active == a)
        return;
    m_active = a;
    if (!a && floatingDraft())
        m_hasDraft = false;   // foi para outro quadro no meio da medida
    update();
    // as linhas de referência dos outros quadros mostram só a imagem ativa: redesenha-os
    for (Viewport* peer : m_peers)
        if (peer != this)
            peer->update();
}

void Viewport::setWindow(double center, double width)
{
    m_wc = center;
    m_ww = std::max(1.0, width);
    m_windowSet = true;
    m_dirty = true;
    update();
    emit windowChanged(this);
}

void Viewport::resetWindow()
{
    m_windowSet = false;
    if (m_image) {
        m_wc = m_image->hasWindow ? m_image->windowCenter : m_image->autoCenter;
        m_ww = m_image->hasWindow ? m_image->windowWidth : m_image->autoWidth;
    }
    m_dirty = true;
    update();
    emit windowChanged(this);
}

void Viewport::toggleInvert()
{
    m_invert = !m_invert;
    m_dirty = true;
    update();
}

void Viewport::resetView()
{
    m_zoom = 1.0;
    m_pan = QPointF();
    m_rotation = m_autoRotation;
    m_flipH = m_defFlipH != m_autoFlipH;
    m_flipV = m_defFlipV;
    update();
}

void Viewport::setDisplayDefaults(bool flipH, bool flipV, int alignH)
{
    m_defFlipH = flipH;
    m_defFlipV = flipV;
    m_alignH = alignH;
    resetView();
}

void Viewport::rotate(int degrees)
{
    m_rotation = ((m_rotation + degrees) % 360 + 360) % 360;
    update();
}

void Viewport::flipHorizontal()
{
    m_flipH = !m_flipH;
    update();
}

void Viewport::flipVertical()
{
    m_flipV = !m_flipV;
    update();
}

void Viewport::toggleCine()
{
    if (m_cine.isActive())
        m_cine.stop();
    else if (imageCount() > 1)
        m_cine.start(int(1000.0 / m_fps));
    update();
}

void Viewport::addMeasurement(const Measurement& m)
{
    storeMeasurement(m);
}

quint64 Viewport::labelAt(const QPoint& pos) const
{
    for (auto it = m_labelRects.constBegin(); it != m_labelRects.constEnd(); ++it)
        if (it.value().adjusted(-2, -2, 2, 2).contains(pos))
            return it.key();
    return 0;
}

void Viewport::imageAboutToChange()
{
    if (!floatingDraft() || !m_floatingHasWorld)
        m_hasDraft = false;
}

void Viewport::updateFloatingDraft()
{
    if (!floatingDraft() || !m_image || m_draft.pts.size() < 2)
        return;
    m_draft.spatial = false;
    if (!m_floatingHasWorld || !measure::hasGeometry(*m_image) || imageKey() == m_floatingKey)
        return;
    double depth = 0;
    m_draft.pts[0] = measure::fromWorld(m_floatingWorld, *m_image, &depth);
    if (std::abs(depth) < 0.01)
        return;   // mesma posição (ex.: outra fase do dinâmico): distância comum
    m_draft.spatial = true;
    m_draft.w0 = m_floatingWorld;
    m_draft.w1 = measure::toWorld(m_draft.pts[1], *m_image);
}

void Viewport::finishFloatingDraft(const QPointF& imagePoint)
{
    m_draft.pts[1] = imagePoint;
    updateFloatingDraft();
    m_floating = false;
    m_dragButton = Qt::NoButton;
    if (!m_draft.spatial && m_draft.pts[0] == m_draft.pts[1])
        m_hasDraft = false;
    finishDraft();
}

QVector<Measurement> Viewport::spatialHere() const
{
    QVector<Measurement> out;
    if (!m_image || !m_series || !measure::hasGeometry(*m_image))
        return out;
    const QString key = imageKey();
    for (Measurement m : MeasurementStore::spatialOf(m_series->seriesUid)) {
        if (m.imageKey == key)
            continue;
        double d0 = 0, d1 = 0;
        const QPointF a = measure::fromWorld(m.w0, *m_image, &d0), b = measure::fromWorld(m.w1, *m_image, &d1);
        if (std::min(d0, d1) > 0.1 || std::max(d0, d1) < -0.1)
            continue;
        m.pts = {a, b};
        out << m;
    }
    return out;
}

bool Viewport::handleAt(const QPoint& screenPos, int* measurement, int* point) const
{
    if (!m_image || imageKey().isEmpty())
        return false;
    const QVector<Measurement>& list = MeasurementStore::forImage(imageKey());
    const QTransform t = imageToScreen();
    double best = 7;   // px
    bool found = false;
    for (int i = list.size() - 1; i >= 0; --i) {
        const QVector<QPointF> h = measure::handles(list[i]);
        for (int j = 0; j < h.size(); ++j) {
            if (list[i].spatial && j != 1)
                continue;   // em 3D só o ponto que está neste corte pode ser ajustado aqui
            const double d = QLineF(t.map(h[j]), QPointF(screenPos)).length();
            if (d < best) {
                best = d;
                *measurement = i;
                *point = j;
                found = true;
            }
        }
    }
    return found;
}

void Viewport::storeMeasurement(Measurement m)
{
    if (imageKey().isEmpty() || !m_image)
        return;
    m.context = QStringLiteral("S%1 Im %2").arg(m_series ? m_series->seriesNumber : 0).arg(m_index + 1);
    if (m_series && !m_series->description.isEmpty())
        m.context += QStringLiteral(" (") + m_series->description + QLatin1Char(')');
    if (m.spatial && m_series) {   // "S2 Im 10→22": do corte do 1º ponto ao do 2º
        m.seriesUid = m_series->seriesUid;
        const Vec3 n = m_image->rowDir.cross(m_image->colDir).normalized();
        int first = m_index;
        double best = 1e18;
        for (int i = 0; i < imageCount(); ++i) {
            const ImageRef& r = m_series->images[size_t(i)];
            const double d = r.hasPosition ? std::abs((r.position - m.w0).dot(n)) : 1e18;
            if (d < best) {
                best = d;
                first = i;
            }
        }
        m.context = QStringLiteral("S%1 Im %2→%3").arg(m_series->seriesNumber).arg(first + 1).arg(m_index + 1);
        if (!m_series->description.isEmpty())
            m.context += QStringLiteral(" (") + m_series->description + QLatin1Char(')');
    }
    m.summary = measure::describe(m, *m_image);
    m.diametersMm = measure::diameters(m, *m_image);
    MeasurementStore::add(imageKey(), m);
    const auto& list = MeasurementStore::forImage(imageKey());
    if (!list.isEmpty())
        MeasurementStore::setSelected(list.last().seq);   // a recém-criada fica selecionada (Ctrl+C copia)
    updateAll();
}

void Viewport::setViewState(double zoom, const QPointF& pan)
{
    m_zoom = std::clamp(zoom, 0.05, 50.0);
    setPan(pan);
    update();
    emit viewChanged(this);
}

void Viewport::setPan(const QPointF& screenPixels)
{
    const double s = fitScale();
    if (s > 0)
        m_pan = screenPixels / s;
}

void Viewport::restoreViewState(const ViewState& s)
{
    m_zoom = std::clamp(s.zoom, 0.05, 50.0);
    m_pan = s.pan;
    update();
    emit viewChanged(this);
}

QSizeF Viewport::unitSize() const
{
    if (!m_image)
        return {1, 1};
    QSizeF s(m_image->width, m_image->height * aspectY());
    return m_rotation == 90 || m_rotation == 270 ? s.transposed() : s;
}

void Viewport::followView(const Viewport& other, bool mirrored)
{
    const QSizeF mine = unitSize(), theirs = other.unitSize();
    QPointF pan(other.m_pan.x() * mine.width() / theirs.width(), other.m_pan.y() * mine.height() / theirs.height());
    if (mirrored)
        pan.setX(-pan.x());
    // pelo menos um quarto da imagem (ou do quadro, se ele for menor) continua à vista
    const double s = fitScale();
    if (s > 0) {
        const auto limit = [&](double p, double image, double frame) {
            const double drawn = image * s * other.m_zoom, max = ((drawn + frame) / 2 - std::min(drawn, frame) / 4) / s;
            return std::clamp(p, -max, max);
        };
        pan = QPointF(limit(pan.x(), mine.width(), width()), limit(pan.y(), mine.height(), height()));
    }
    restoreViewState({other.m_zoom, pan});
}

static double distToSegment(const QPointF& p, const QPointF& a, const QPointF& b)
{
    const QPointF ab = b - a;
    const double len2 = ab.x() * ab.x() + ab.y() * ab.y();
    double t = len2 > 0 ? ((p - a).x() * ab.x() + (p - a).y() * ab.y()) / len2 : 0;
    t = std::clamp(t, 0.0, 1.0);
    const QPointF q = a + ab * t;
    return std::hypot(p.x() - q.x(), p.y() - q.y());
}

int Viewport::measurementAt(const QPoint& screenPos) const
{
    if (!m_image || imageKey().isEmpty())
        return -1;
    const auto& list = MeasurementStore::forImage(imageKey());
    if (const quint64 seq = labelAt(screenPos))
        for (int i = 0; i < list.size(); ++i)
            if (list[i].seq == seq)
                return i;
    int mi = -1, pi = -1;
    if (handleAt(screenPos, &mi, &pi))
        return mi;
    const QTransform t = imageToScreen();
    const QPointF ip = screenToImage(screenPos);
    int best = -1;
    double bestDist = 8.0;
    for (int i = list.size() - 1; i >= 0; --i) {
        const Measurement& m = list[i];
        if (m.pts.isEmpty())
            continue;
        QVector<QPointF> s;
        if (m.type == Tool::Ellipse || m.type == Tool::Rectangle) {
            const QRectF r = QRectF(m.pts[0], m.pts[1]).normalized();
            const bool inside = m.type == Tool::Rectangle ? r.contains(ip)
                                : r.width() > 0 && r.height() > 0
                                    && std::pow((ip.x() - r.center().x()) / (r.width() / 2), 2)
                                               + std::pow((ip.y() - r.center().y()) / (r.height() / 2), 2) <= 1;
            if (inside)
                return i;
            s = {r.topLeft(), r.topRight(), r.bottomRight(), r.bottomLeft(), r.topLeft()};
        } else {
            s = m.pts;
            if ((m.type == Tool::Polygon || m.type == Tool::Freehand) && m.pts.size() >= 3) {
                if (QPolygonF(m.pts).containsPoint(ip, Qt::OddEvenFill))
                    return i;
                s << m.pts.first();
            }
        }
        for (QPointF& p : s)
            p = t.map(p);
        double d = s.size() == 1 ? std::hypot(screenPos.x() - s[0].x(), screenPos.y() - s[0].y()) : 1e9;
        for (int k = 0; k + 1 < s.size(); ++k)
            d = std::min(d, distToSegment(screenPos, s[k], s[k + 1]));
        if (d < bestDist) {
            bestDist = d;
            best = i;
        }
    }
    return best;
}

bool Viewport::hasSelectedMeasurementHere() const
{
    const quint64 sel = MeasurementStore::selected();
    if (!sel || imageKey().isEmpty())
        return false;
    for (const Measurement& m : MeasurementStore::forImage(imageKey()))
        if (m.seq == sel)
            return true;
    return false;
}

QImage Viewport::snapshot()
{
    if (!m_image || width() <= 0 || height() <= 0)
        return {};
    // 2x em quadros pequenos; em quadros já grandes, até cerca de 2400 pixels, sem passar abaixo da tela
    const double scale = std::max(devicePixelRatioF(), std::min(2.0, 2400.0 / std::max(width(), height())));
    QImage img((QSizeF(size()) * scale).toSize(), QImage::Format_RGB32);
    if (img.isNull())
        return {};
    img.setDevicePixelRatio(scale);
    img.fill(Qt::black);
    m_capturing = true;
    render(&img);
    m_capturing = false;
    img.setDevicePixelRatio(1);
    const int dpm = qRound(96 * scale / 0.0254);   // o editor de texto insere no tamanho da tela
    img.setDotsPerMeterX(dpm);
    img.setDotsPerMeterY(dpm);
    return img;
}

bool Viewport::copySelectedMeasurement()
{
    if (!m_image || !hasSelectedMeasurementHere())
        return false;
    const Measurement* m = MeasurementStore::bySeq(MeasurementStore::selected());
    if (!m)
        return false;
    MeasurementStore::Clip c;
    c.m = *m;
    c.source = m_image;
    c.frameOfReference = m_series ? m_series->frameOfReferenceUid : QString();
    c.sourceKey = imageKey();
    MeasurementStore::setClipboard(c);
    return true;
}

bool Viewport::pasteMeasurement()
{
    const MeasurementStore::Clip* c = MeasurementStore::clipboard();
    if (!c || !c->source || !m_image || imageKey().isEmpty())
        return false;
    const QString frame = m_series ? m_series->frameOfReferenceUid : QString();
    const bool sameFrame = !frame.isEmpty() && frame == c->frameOfReference;
    if (c->m.spatial && !measure::hasGeometry(*m_image))
        return false;
    Measurement m = measure::transferTo(c->m, *c->source, *m_image, sameFrame, c->sourceKey == imageKey());
    storeMeasurement(m);
    return true;
}

void Viewport::deleteMeasurementNear(const QPoint& screenPos)
{
    auto& list = MeasurementStore::forImage(imageKey());
    const QTransform t = imageToScreen();
    int best = -1;
    double bestDist = 12.0;
    quint64 passing = 0;   // distância 3D que passa por aqui, mas foi concluída em outro corte
    for (const Measurement& m : spatialHere()) {
        const double d = distToSegment(screenPos, t.map(m.pts[0]), t.map(m.pts[1]));
        if (d < bestDist) {
            bestDist = d;
            passing = m.seq;
        }
    }
    if (list.isEmpty() && !passing)
        return;
    for (int i = 0; i < list.size(); ++i) {
        const Measurement& m = list[i];
        QVector<QPointF> s;
        if (m.type == Tool::Ellipse || m.type == Tool::Rectangle) {
            const QRectF r = QRectF(m.pts[0], m.pts[1]).normalized();
            s = {r.topLeft(), r.topRight(), r.bottomRight(), r.bottomLeft(), r.topLeft()};
        } else {
            s = m.pts;
        }
        for (QPointF& p : s)
            p = t.map(p);
        double d = s.size() == 1 ? std::hypot(screenPos.x() - s[0].x(), screenPos.y() - s[0].y()) : 1e9;
        for (int k = 0; k + 1 < s.size(); ++k)
            d = std::min(d, distToSegment(screenPos, s[k], s[k + 1]));
        if (d < bestDist) {
            bestDist = d;
            best = i;
        }
    }
    if (best < 0 && passing)
        MeasurementStore::removeBySeq(passing);
    else
        MeasurementStore::removeAt(imageKey(), best >= 0 ? best : int(list.size()) - 1);
    updateAll();
}

void Viewport::deleteAllMeasurements()
{
    MeasurementStore::clearImage(imageKey());
    update();
}

// ---------------------------------------------------------------- geometria

double Viewport::aspectY() const
{
    if (!m_image || !m_image->hasSpacing || m_image->spacingX <= 0)
        return 1.0;
    return m_image->spacingY / m_image->spacingX;
}

double Viewport::fitScale() const
{
    if (!m_image)
        return 1.0;
    double w = m_image->width, h = m_image->height * aspectY();
    if (m_rotation == 90 || m_rotation == 270)
        std::swap(w, h);
    return std::min(width() / w, height() / h);
}

QTransform Viewport::imageToScreen() const
{
    QTransform t;
    if (!m_image)
        return t;
    const double s = fitScale() * m_zoom;
    // Qt aplica as operações na ordem inversa da escrita
    const QPointF offset = pan();
    t.translate(width() / 2.0 + offset.x(), height() / 2.0 + offset.y());
    t.scale(m_flipH ? -1 : 1, m_flipV ? -1 : 1);
    t.rotate(m_rotation);
    t.scale(s, s * aspectY());
    t.translate(-m_image->width / 2.0, -m_image->height / 2.0);
    if (m_alignH != 0) {
        // Encosta a imagem na borda (mamografia: paredes torácicas no centro da tela)
        const QRectF r = t.mapRect(QRectF(0, 0, m_image->width, m_image->height));
        const double dx = m_alignH > 0 ? width() - r.right() : -r.left();
        if ((m_alignH > 0 && dx > 0) || (m_alignH < 0 && dx < 0))
            t = t * QTransform::fromTranslate(dx, 0);
    }
    return t;
}

QPointF Viewport::screenToImage(const QPointF& p) const
{
    return imageToScreen().inverted().map(p);
}

bool Viewport::planeInfo(Vec3& origin, Vec3& normal) const
{
    if (!m_image || !m_image->hasOrientation || !m_image->hasPosition)
        return false;
    origin = m_image->position;
    normal = m_image->rowDir.cross(m_image->colDir).normalized();
    return true;
}

bool Viewport::currentKey(const Vec3& normal, double& key) const
{
    const ImageRef* r = currentRef();
    if (!r || !r->hasPosition)
        return false;
    key = r->position.dot(normal);
    return true;
}

void Viewport::scrollToKey(const Vec3& normal, double key, bool deferred)
{
    if (!m_series)
        return;
    int best = -1;
    double bestDist = 1e18;
    for (int i = 0; i < imageCount(); ++i) {
        const ImageRef& r = m_series->images[i];
        if (!r.hasPosition)
            continue;
        const double d = std::abs(r.position.dot(normal) - key);
        if (d < bestDist) {
            bestDist = d;
            best = i;
        }
    }
    if (best >= 0)
        deferred ? setIndexDeferred(best) : setIndex(best);
}

int Viewport::indexNear(const Vec3& p) const
{
    if (!m_series || !m_series->hasOrientation)
        return -1;
    int best = -1;
    double bestDist = 1e18;
    for (int i = 0; i < imageCount(); ++i) {
        const ImageRef& r = m_series->images[i];
        if (!r.hasPosition)
            continue;
        const double d = std::abs((r.position - p).dot(m_series->normal));
        if (d < bestDist) {
            bestDist = d;
            best = i;
        }
    }
    return best;
}

void Viewport::scrollToPosition(const Vec3& p, bool deferred)
{
    const int best = indexNear(p);
    if (best >= 0)
        deferred ? setIndexDeferred(best) : setIndex(best);
}

void Viewport::drawVertebrae(QPainter& p)
{
    if (!m_study || !m_image || !m_image->hasOrientation || !m_image->hasPosition || !m_image->hasSpacing)
        return;
    const std::vector<vertebra::Label> list = vertebra::forStudy(m_study->studyUid);
    if (list.empty())
        return;
    const Vec3 n = m_image->rowDir.cross(m_image->colDir).normalized();
    const bool axial = std::abs(n.z) > 0.7;
    const QTransform t = imageToScreen();
    QFont f = p.font();
    f.setBold(true);
    f.setPixelSize(13);
    p.setFont(f);
    const QFontMetrics fm(f);
    // sagital/coronal: rótulos até 15 mm do corte (o corpo vertebral é largo); axial: só no próprio corte
    const double near = axial ? 3.0 : 15.0;
    for (const vertebra::Label& l : list) {
        const Vec3 d = l.pos - m_image->position;
        const double dist = std::abs(d.dot(n));
        if (dist > near)
            continue;
        const QPointF s = t.map(QPointF(d.dot(m_image->rowDir) / m_image->spacingX, d.dot(m_image->colDir) / m_image->spacingY));
        const int alpha = dist <= 3 ? 255 : 150;
        p.setPen(QPen(QColor(0, 0, 0, alpha), 3));
        p.setBrush(QColor(255, 200, 40, alpha));
        p.drawEllipse(s, 3.5, 3.5);
        const QRectF box(s.x() + 8, s.y() - fm.height() / 2.0, fm.horizontalAdvance(l.name) + 6, fm.height());
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, alpha * 160 / 255));
        p.drawRoundedRect(box, 3, 3);
        p.setPen(QColor(255, 210, 60, alpha));
        p.drawText(box, Qt::AlignCenter, l.name);
    }
    if (axial) {   // nível do corte axial: rótulo de altura mais próxima
        const Vec3 c = m_image->position + m_image->rowDir * (m_image->width * m_image->spacingX / 2) +
                       m_image->colDir * (m_image->height * m_image->spacingY / 2);
        const QString level = vertebra::levelAt(list, c);
        if (!level.isEmpty()) {
            const QString text = QStringLiteral("Nível: ") + level;
            const QRectF box(width() / 2.0 - (fm.horizontalAdvance(text) + 12) / 2.0, 6, fm.horizontalAdvance(text) + 12,
                             fm.height() + 4);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 0, 0, 150));
            p.drawRoundedRect(box, 4, 4);
            p.setPen(QColor(255, 210, 60));
            p.drawText(box, Qt::AlignCenter, text);
        }
    }
}

bool Viewport::centerOn(const Vec3& p)
{
    return placeAt(p, QPointF(width() / 2.0, height() / 2.0));
}

bool Viewport::screenOf(const Vec3& p, QPointF* screen, double* distToPlane) const
{
    if (!m_image || !m_image->hasOrientation || !m_image->hasPosition || !m_image->hasSpacing)
        return false;
    const Vec3 d = p - m_image->position;
    const QPointF ip(d.dot(m_image->rowDir) / m_image->spacingX, d.dot(m_image->colDir) / m_image->spacingY);
    if (screen)
        *screen = imageToScreen().map(ip);
    if (distToPlane)
        *distToPlane = std::abs(d.dot(m_image->rowDir.cross(m_image->colDir).normalized()));
    return true;
}

bool Viewport::placeAt(const Vec3& p, const QPointF& screen)
{
    QPointF s;
    if (!screenOf(p, &s))
        return false;
    setViewState(m_zoom, pan() + (screen - s));
    return true;
}

bool Viewport::worldAt(const QPoint& screenPos, Vec3& out) const
{
    if (!m_image || !m_image->hasOrientation || !m_image->hasPosition || !m_image->hasSpacing)
        return false;
    const QPointF ip = screenToImage(screenPos);
    out = m_image->position + m_image->rowDir * (ip.x() * m_image->spacingX) + m_image->colDir * (ip.y() * m_image->spacingY);
    return true;
}

bool Viewport::crosshairScreen(QPointF* center, QVector<QPointF>* dirs) const
{
    if (!m_hasCrosshair || !m_image || !m_image->hasOrientation || !m_image->hasPosition || !m_image->hasSpacing)
        return false;
    const Vec3 n = m_image->rowDir.cross(m_image->colDir).normalized();
    const Vec3 d = m_crosshair - m_image->position;
    if (std::abs(d.dot(n)) > std::max(m_image->sliceThickness, 1.0))
        return false;
    const QPointF ip(d.dot(m_image->rowDir) / m_image->spacingX, d.dot(m_image->colDir) / m_image->spacingY);
    const QTransform t = imageToScreen();
    *center = t.map(ip);
    dirs->clear();
    for (const RefLine& r : m_refLines) {
        const QPointF ip2(ip.x() + r.dir.dot(m_image->rowDir) / m_image->spacingX,
                          ip.y() + r.dir.dot(m_image->colDir) / m_image->spacingY);
        QPointF dir = t.map(ip2) - *center;
        const double len = std::hypot(dir.x(), dir.y());
        if (len > 1e-9)
            *dirs << dir / len;
    }
    return true;
}

QVector<QPointF> Viewport::rotationHandles() const
{
    QPointF c;
    QVector<QPointF> dirs, out;
    if (!crosshairScreen(&c, &dirs))
        return out;
    const double r = std::min(width(), height()) * 0.32;
    for (const QPointF& d : dirs)
        out << c + d * r << c - d * r;
    return out;
}

bool Viewport::overReferenceLine(const QPoint& screenPos) const
{
    if (!m_showRefLines)   // linhas ocultas: não dá para pegá-las
        return false;
    QPointF c;
    QVector<QPointF> dirs;
    if (!crosshairScreen(&c, &dirs) || dirs.isEmpty())
        return false;
    const QPointF p = QPointF(screenPos) - c;
    if (std::hypot(p.x(), p.y()) < 30)   // perto do centro: mover a cruz
        return false;
    for (const QPointF& d : dirs) {
        const double across = std::abs(p.x() * d.y() - p.y() * d.x());   // distância à linha
        if (across <= 8)
            return true;
    }
    return false;
}

bool Viewport::crosshairAngle(const QPoint& screenPos, double* angle) const
{
    if (!m_hasCrosshair || !m_image || !m_image->hasOrientation || !m_image->hasPosition || !m_image->hasSpacing)
        return false;
    const Vec3 d = m_crosshair - m_image->position;
    const QPointF c(d.dot(m_image->rowDir) / m_image->spacingX, d.dot(m_image->colDir) / m_image->spacingY);
    const QPointF ip = screenToImage(screenPos);
    const double dx = (ip.x() - c.x()) * m_image->spacingX, dy = (ip.y() - c.y()) * m_image->spacingY;
    if (std::hypot(dx, dy) < 1e-6)
        return false;
    *angle = std::atan2(dy, dx); // em mm, para não distorcer com pixel não quadrado
    return true;
}

void Viewport::drawCrosshair(QPainter& p)
{
    if (!m_hasCrosshair || !m_image || !m_image->hasOrientation || !m_image->hasPosition || !m_image->hasSpacing)
        return;
    const Vec3 n = m_image->rowDir.cross(m_image->colDir).normalized();
    const Vec3 d = m_crosshair - m_image->position;
    const double tol = std::max(m_image->sliceThickness, 1.0); // só no corte que contém o ponto
    if (std::abs(d.dot(n)) > tol)
        return;
    const QPointF ip(d.dot(m_image->rowDir) / m_image->spacingX, d.dot(m_image->colDir) / m_image->spacingY);
    const QTransform t = imageToScreen();
    const QPointF c = t.map(ip);
    p.setRenderHint(QPainter::Antialiasing);
    const double g = 6, l = 22;
    if (m_refLines.isEmpty()) {
        p.setPen(QPen(QColor(80, 255, 120), 1.5));
        p.drawLine(QPointF(c.x() - l, c.y()), QPointF(c.x() - g, c.y()));
        p.drawLine(QPointF(c.x() + g, c.y()), QPointF(c.x() + l, c.y()));
        p.drawLine(QPointF(c.x(), c.y() - l), QPointF(c.x(), c.y() - g));
        p.drawLine(QPointF(c.x(), c.y() + g), QPointF(c.x(), c.y() + l));
        return;
    }
    // Linhas de interseção com os outros planos, atravessando a tela, com um vão em volta do ponto
    const double reach = std::hypot(width(), height());
    for (const RefLine& r : m_refLines) {
        const QPointF ip2(ip.x() + r.dir.dot(m_image->rowDir) / m_image->spacingX,
                          ip.y() + r.dir.dot(m_image->colDir) / m_image->spacingY);
        QPointF dir = t.map(ip2) - c;
        const double len = std::hypot(dir.x(), dir.y());
        if (len < 1e-9)
            continue;
        dir /= len;
        p.setPen(QPen(r.color, 1.2));
        p.drawLine(c + dir * g * 2, c + dir * reach);
        p.drawLine(c - dir * g * 2, c - dir * reach);
        // alças de rotação: arrastar a linha gira o plano (MPR oblíquo)
        const double hr = std::min(width(), height()) * 0.32;
        p.setBrush(r.color);
        for (int s = -1; s <= 1; s += 2)
            p.drawEllipse(c + dir * (hr * s), 4, 4);
        p.setBrush(Qt::NoBrush);
    }
}

// ---------------------------------------------------------------- desenho

void Viewport::ensureRendered()
{
    if (!m_dirty || !m_image)
        return;
    m_rendered = render::applyWindow(*m_image, m_wc, m_ww, m_invert);
    m_dirty = false;
}

void Viewport::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.fillRect(rect(), Qt::black);

    if (m_image) {
        ensureRendered();
        p.save();
        p.setRenderHint(QPainter::SmoothPixmapTransform, appSettings().smoothInterpolation);
        p.setTransform(imageToScreen());
        p.drawImage(QPointF(0, 0), m_rendered);
        p.restore();

        p.setRenderHint(QPainter::Antialiasing, true);
        if (m_showRefLines) {   // linhas de referência e eixos do MPR (Shift+X oculta)
            drawReferenceLines(p);
            drawCrosshair(p);
        }
        if (s_paintHook) {
            p.save();
            s_paintHook(p, *this);
            p.restore();
        }
        m_labelRects.clear();
        for (const Measurement& m : MeasurementStore::forImage(imageKey()))
            drawMeasurement(p, m, false);
        for (Measurement m : spatialHere()) {
            m.labelOffset = QPointF();
            drawMeasurement(p, m, false, true);
        }
        updateFloatingDraft();
        if (m_hasDraft && !m_capturing)
            drawMeasurement(p, m_draft, true);
        drawVertebrae(p);
        drawOrientation(p);
        drawScaleBar(p);
        drawColorBar(p);
        if (appSettings().showOverlay)
            drawOverlay(p);
        drawCaption(p);
        drawSeriesName(p);
        if (!m_capturing)
            drawMagnifier(p);
    } else {
        p.setPen(QColor(110, 110, 110));
        const QString msg = !m_error.isEmpty() ? m_error
                            : m_series ? QStringLiteral("Carregando...")
                                       : QStringLiteral("Arraste uma série para cá\nou dê duplo clique na lista");
        p.drawText(rect().adjusted(10, 10, -10, -10), Qt::AlignCenter | Qt::TextWordWrap, msg);
        drawCaption(p);
        drawSeriesName(p);
    }

    if (m_capturing)
        return;
    drawSwap(p);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(QPen(m_active ? QColor(255, 170, 0) : QColor(60, 60, 60), m_active ? 2 : 1));
    p.setBrush(Qt::NoBrush);
    p.drawRect(rect().adjusted(0, 0, -1, -1));
}

QFont Viewport::overlayFont() const
{
    QFont f = font();
    // quadros pequenos (grade 3×3, MPR em 4 quadros): letra um pouco menor
    const int side = std::min(width(), height());
    f.setPointSizeF(side < 260 ? 7.5 : side < 400 ? 8.0 : 9.0);
    return f;
}

void Viewport::drawCorners(QPainter& p, const overlay::Corners& corners)
{
    const QFont f = overlayFont();
    p.setFont(f);
    const QFontMetrics fm(f);
    m_lastOverlay = overlay::layout(corners, size(), fm);
    for (const overlay::PlacedLine& l : m_lastOverlay) {
        p.setPen(Qt::black);
        p.drawText(l.baseline + QPoint(1, 1), l.text);
        p.setPen(QColor(225, 225, 225));
        p.drawText(l.baseline, l.text);
    }
}

void Viewport::drawOverlay(QPainter& p)
{
    using namespace dicomutil;
    const LoadedImage& img = *m_image;
    QStringList tl, tr, bl, br;
    const bool hide = appSettings().hidePatientData;
    const auto on = [](const char* id) { return !appSettings().overlayHidden.contains(QLatin1String(id)); };
    // TAGS escolhidas nas configurações, depois dos textos do programa (em quadros baixos, saem primeiro)
    const ImageRef* ref = currentRef();
    const bool derived = ref && derived::isDerivedPath(ref->filePath);
    const auto addTags = [&](QStringList& list, int corner) {
        for (const overlaytags::OverlayTag& t : appSettings().overlayTags)
            if (t.corner == corner)
                list << overlaytags::line(t, img, hide, derived);   // linhas vazias não aparecem
    };
    if (m_study) {
        if (hide) {
            tl << QStringLiteral("Dados do paciente ocultos");
        } else {
            if (on("nome"))
                tl << m_study->patientName;
            if (on("id") && !m_study->patientId.isEmpty())
                tl << QStringLiteral("ID: ") + m_study->patientId;
        }
        QStringList demo;
        if (!hide && !m_study->patientBirthDate.isEmpty())
            demo << formatDate(m_study->patientBirthDate);
        const QString age = formatAge(m_study->patientBirthDate, m_study->studyDate);
        if (!age.isEmpty())
            demo << age;
        if (!m_study->patientSex.isEmpty())
            demo << m_study->patientSex;
        if (on("demografia"))
            tl << demo.join(QStringLiteral("  "));
        if (on("dataEstudo"))
            tl << (formatDate(m_study->studyDate) + QLatin1Char(' ') + formatTime(m_study->studyTime)).trimmed();
        if (on("descricaoEstudo"))
            tl << m_study->studyDescription;
    }
    addTags(tl, overlaytags::TopLeft);
    if (m_series) {
        if (on("serie"))
            tr << QStringLiteral("Série %1: %2").arg(m_series->seriesNumber).arg(m_series->description);
        QString mod = m_series->modality;
        const QString lv = (img.laterality + QLatin1Char(' ') + img.viewPosition).trimmed();
        if (!lv.isEmpty())
            mod += QStringLiteral("  ") + lv;
        if (on("modalidade"))
            tr << mod;
        if (on("imagem"))
            tr << QStringLiteral("Imagem %1 / %2").arg(m_index + 1).arg(imageCount());
        if (on("espessura") && img.sliceThickness > 0)
            tr << QStringLiteral("Espessura: %1 mm").arg(num(img.sliceThickness, 2));
        if (on("posicao") && img.hasSliceLocation)
            tr << QStringLiteral("Posição: %1 mm").arg(num(img.sliceLocation, 1));
    }
    addTags(tr, overlaytags::TopRight);
    if (m_study && !hide && on("instituicao"))
        tr << m_study->institution;   // por último: é a primeira a sair em quadros baixos
    if (img.isColor)
        bl << QStringLiteral("Colorida");
    else if (on("janela"))
        bl << QStringLiteral("WL: %1  WW: %2").arg(num(m_wc, 0), num(m_ww, 0));
    if (on("zoom"))
        bl << QStringLiteral("Zoom: %1%").arg(num(fitScale() * m_zoom * 100, 0));
    if (on("matriz"))
        bl << QStringLiteral("%1 × %2").arg(img.width).arg(img.height);
    if (m_invert)
        bl << QStringLiteral("Invertido");
    if (m_cine.isActive())
        bl << QStringLiteral("Cine: %1 qps").arg(num(m_fps, 0));

    addTags(bl, overlaytags::BottomLeft);

    br << img.spacingNote;
    if (!img.hasSpacing)
        br << QStringLiteral("Sem calibração (medidas em pixels)");
    if (autoOriented())
        br << QStringLiteral("Orientação automática");
    if (m_rotation != m_autoRotation)
        br << QStringLiteral("Rotação: %1°").arg(((m_rotation - m_autoRotation) % 360 + 360) % 360);
    if (m_flipH != m_autoFlipH || m_flipV)
        br << QStringLiteral("Espelhado");

    addTags(br, overlaytags::BottomRight);

    drawCorners(p, {tl, tr, bl, br});
}

void Viewport::drawMagnifier(QPainter& p)
{
    if (!m_magnifying || !m_image)
        return;
    const double size = appSettings().magnifierSize;
    const double f = appSettings().magnifierFactor;
    const QRectF box(m_magPos.x() - size / 2, m_magPos.y() - size / 2, size, size);
    p.save();
    QPainterPath clip;
    clip.addEllipse(box);
    p.setClipPath(clip);
    p.fillRect(box, Qt::black);
    // Amplia em torno do cursor: imagem → tela → escala centrada no cursor
    const QTransform t = imageToScreen() * QTransform::fromTranslate(-m_magPos.x(), -m_magPos.y())
                         * QTransform::fromScale(f, f) * QTransform::fromTranslate(m_magPos.x(), m_magPos.y());
    p.setTransform(t);
    p.setRenderHint(QPainter::SmoothPixmapTransform, appSettings().smoothInterpolation);
    p.drawImage(QPointF(0, 0), m_rendered);
    p.restore();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(QColor(255, 170, 0), 2));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(box);
    p.setPen(QColor(255, 170, 0));
    p.drawText(box.adjusted(0, 0, 0, -8), Qt::AlignBottom | Qt::AlignHCenter,
               QStringLiteral("%1×").arg(QLocale(QLocale::Portuguese, QLocale::Brazil).toString(f, 'f', 1)));
}

QString Viewport::studyRank() const
{
    if (!m_study || !m_rankProvider || !appSettings().showStudyRank)
        return {};
    return m_rankProvider(m_study);
}

QString Viewport::displayCaption() const
{
    return hanging::rankedCaption(studyRank(), m_study, m_caption);
}

void Viewport::drawCaption(QPainter& p)
{
    const QString caption = displayCaption();
    if (!m_syncNote.isEmpty()) {
        QFont small = font();
        small.setPointSizeF(9);
        p.setFont(small);
        const QFontMetrics sm(small);
        const int sw = sm.horizontalAdvance(m_syncNote) + 12;
        const QRect note(width() / 2 - sw / 2, caption.isEmpty() ? 28 : 54, sw, sm.height() + 4);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 170));
        p.drawRoundedRect(note, 4, 4);
        p.setPen(QColor(150, 230, 170));
        p.drawText(note, Qt::AlignCenter, m_syncNote);
    }
    if (caption.isEmpty())
        return;
    QFont f = font();
    f.setPointSizeF(10);
    f.setBold(true);
    p.setFont(f);
    const QFontMetrics fm(f);
    const int w = fm.horizontalAdvance(caption) + 12;
    const QRect box(width() / 2 - w / 2, 28, w, fm.height() + 4);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 170));
    p.drawRoundedRect(box, 4, 4);
    p.setPen(caption.startsWith(QLatin1String("ANTERIOR")) ? QColor(120, 200, 255) : QColor(255, 170, 0));
    p.drawText(box, Qt::AlignCenter, caption);
}

QString Viewport::seriesName() const
{
    if (!m_series)
        return {};
    const QString d = m_series->description.simplified();
    return d.isEmpty() ? QStringLiteral("Série %1").arg(m_series->seriesNumber) : d;
}

// Nome da série embaixo, no centro, um pouco maior que o rótulo ATUAL / ANTERIOR
void Viewport::drawSeriesName(QPainter& p)
{
    m_seriesNameRect = QRect();
    if (!m_series || !appSettings().showSeriesName || width() < 90 || height() < 120)
        return;
    QFont f = font();
    f.setPointSizeF(12.5);
    f.setBold(true);
    const QFontMetrics fm(f);
    const QString text = fm.elidedText(seriesName(), Qt::ElideMiddle, width() - 28);   // o fim distingue as fases
    const int w = fm.horizontalAdvance(text) + 16, h = fm.height() + 4;
    QRect box(width() / 2 - w / 2, height() - 28 - h, w, h);   // acima da letra de orientação
    // quadro estreito: sobe para não cobrir os textos dos cantos de baixo
    if (m_image && appSettings().showOverlay) {
        const QFontMetrics om(overlayFont());
        int top = box.top();
        for (const overlay::PlacedLine& l : m_lastOverlay) {
            const QRect r(l.baseline.x(), l.baseline.y() - om.ascent(), om.horizontalAdvance(l.text), om.height());
            if (r.top() > height() / 2 && r.left() < box.right() + 4 && r.right() > box.left() - 4)
                top = std::min(top, r.top() - 4 - h);
        }
        box.moveTop(std::max(height() / 2, top));
    }
    m_seriesNameRect = box;
    p.setFont(f);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 170));
    p.drawRoundedRect(box, 4, 4);
    p.setPen(Qt::white);
    p.drawText(box, Qt::AlignCenter, text);
}

static Vec3 letterVector(const QString& s)
{
    Vec3 v;
    for (QChar c : s) {
        switch (c.toUpper().toLatin1()) {
        case 'L': v.x += 1; break;
        case 'R': v.x -= 1; break;
        case 'P': v.y += 1; break;
        case 'A': v.y -= 1; break;
        case 'H': case 'S': v.z += 1; break;
        case 'F': case 'I': v.z -= 1; break;
        default: break;
        }
    }
    return v.normalized();
}

bool Viewport::patientDirections(Vec3& row, Vec3& col) const
{
    if (m_image->hasOrientation) {
        row = m_image->rowDir;
        col = m_image->colDir;
        return true;
    }
    const QStringList po = m_image->patientOrientation.split(QLatin1Char('\\'));
    if (po.size() == 2) {
        row = letterVector(po[0]);
        col = letterVector(po[1]);
        return row.length() > 0.5 && col.length() > 0.5;
    }
    return false;
}

QString Viewport::orientationLabel(const Vec3& vin) const
{
    const Vec3 v = vin.normalized();
    struct Axis { double val; char pos, neg; };
    Axis axes[3] = {{v.x, 'L', 'R'}, {v.y, 'P', 'A'}, {v.z, 'H', 'F'}};
    std::sort(std::begin(axes), std::end(axes), [](const Axis& a, const Axis& b) {
        return std::abs(a.val) > std::abs(b.val);
    });
    QString s;
    for (int i = 0; i < 2; ++i)
        if (std::abs(axes[i].val) > 0.25)
            s += QLatin1Char(axes[i].val > 0 ? axes[i].pos : axes[i].neg);
    return s;
}

void Viewport::drawOrientation(QPainter& p)
{
    Vec3 row, col;
    if (!patientDirections(row, col))
        return;
    const QTransform inv = imageToScreen().inverted();
    const double sx = m_image->hasSpacing ? m_image->spacingX : 1;
    const double sy = m_image->hasSpacing ? m_image->spacingY : 1;
    auto screenDir = [&](const QPointF& d) {
        const QPointF di = inv.map(d) - inv.map(QPointF(0, 0));
        return row * (di.x() * sx) + col * (di.y() * sy);
    };
    const Vec3 right = screenDir(QPointF(1, 0));
    const Vec3 down = screenDir(QPointF(0, 1));

    QFont f = font();
    f.setPointSizeF(11);
    f.setBold(true);
    p.setFont(f);
    const QFontMetrics fm(f);
    auto put = [&](const QString& s, int x, int y) {
        p.setPen(Qt::black);
        p.drawText(x + 1, y + 1, s);
        p.setPen(QColor(255, 210, 80));
        p.drawText(x, y, s);
    };
    const QString r = orientationLabel(right), l = orientationLabel(-right);
    const QString b = orientationLabel(down), t = orientationLabel(-down);
    put(l, 6, height() / 2 + fm.ascent() / 2);
    put(r, width() - 6 - fm.horizontalAdvance(r), height() / 2 + fm.ascent() / 2);
    put(t, width() / 2 - fm.horizontalAdvance(t) / 2, 6 + fm.ascent() + fm.height() * 0);
    put(b, width() / 2 - fm.horizontalAdvance(b) / 2, height() - 8);
}

void Viewport::drawScaleBar(QPainter& p)
{
    if (!m_image->hasSpacing)
        return;
    const double pxPerMm = fitScale() * m_zoom / m_image->spacingX;
    const double maxLen = height() * 0.3;
    const double options[] = {1, 2, 5, 10, 20, 50, 100, 200, 500};
    double mm = 0;
    for (double o : options)
        if (o * pxPerMm <= maxLen)
            mm = o;
    if (mm <= 0)
        return;
    const double len = mm * pxPerMm;
    // Imagem encostada à direita (mamografia): régua do lado livre, à esquerda
    const bool leftSide = m_alignH > 0;
    const double x = leftSide ? 30 : width() - 14;
    const double y0 = height() / 2.0 - len / 2, y1 = height() / 2.0 + len / 2;
    p.setPen(QPen(QColor(220, 220, 220), 1));
    p.drawLine(QPointF(x, y0), QPointF(x, y1));
    const int ticks = mm >= 10 ? 10 : int(mm);
    for (int i = 0; i <= ticks; ++i) {
        const double y = y0 + len * i / ticks;
        const double w = (i == 0 || i == ticks || i * 2 == ticks) ? 7 : 4;
        p.drawLine(QPointF(leftSide ? x + w : x - w, y), QPointF(x, y));
    }
    QFont f = font();
    f.setPointSizeF(8);
    p.setFont(f);
    const QString label = mm >= 10 ? QStringLiteral("%1 cm").arg(num(mm / 10, mm >= 10 && fmod(mm, 10) == 0 ? 0 : 1))
                                   : QStringLiteral("%1 mm").arg(int(mm));
    const int tw = QFontMetrics(f).horizontalAdvance(label);
    p.drawText(QPointF(leftSide ? x : x - tw - 2, y1 + 14), label);
}

void Viewport::drawColorBar(QPainter& p)
{
    if (m_image->colormap == Colormap::None)
        return;
    p.save();
    p.setRenderHint(QPainter::Antialiasing, false);
    QFont f = font();
    f.setPointSizeF(8);
    p.setFont(f);
    const QFontMetrics fm(f);
    const int bw = 10;
    const int x0 = width() - 28;
    if (m_image->colormap == Colormap::CurveType) {
        const char* names[] = {"III", "II", "I"};
        int y = std::max(90, int(height() * 0.2));   // acima da régua (que ocupa o centro)
        for (int k = 0; k < 3; ++k) {
            p.fillRect(QRect(x0, y, bw, 12), QColor::fromRgb(render::colormapColor(Colormap::CurveType, 3 - k)));
            p.setPen(QColor(220, 220, 220));
            const QString t = QString::fromLatin1(names[k]);
            p.drawText(QPointF(x0 - fm.horizontalAdvance(t) - 4, y + fm.ascent()), t);
            y += 16;
        }
        p.restore();
        return;
    }
    const int y0 = std::max(90, int(height() * 0.12)), y1 = int(height() * 0.32);
    if (y1 - y0 < 30) {
        p.restore();
        return;
    }
    for (int y = y0; y <= y1; ++y) {
        const double t = 1.0 - double(y - y0) / (y1 - y0);
        p.setPen(QColor::fromRgb(render::colormapColor(m_image->colormap, t)));
        p.drawLine(x0, y, x0 + bw, y);
    }
    p.setPen(QColor(220, 220, 220));
    p.drawRect(QRect(x0, y0, bw, y1 - y0));
    const QString u = m_image->units.isEmpty() || m_image->units == QLatin1String("%") ? m_image->units
                                                                                       : QLatin1Char(' ') + m_image->units;
    const QString hi = num(m_wc + m_ww / 2, 0) + u, lo = num(m_wc - m_ww / 2, 0) + u;
    p.drawText(QPointF(x0 - fm.horizontalAdvance(hi) - 4, y0 + fm.ascent() / 2.0), hi);
    p.drawText(QPointF(x0 - fm.horizontalAdvance(lo) - 4, y1 + fm.ascent() / 2.0), lo);
    p.restore();
}

void Viewport::drawMeasurement(QPainter& p, const Measurement& m, bool draft, bool passing)
{
    if (m.pts.isEmpty())
        return;
    const QTransform t = imageToScreen();
    const bool selected = !draft && !m_capturing && m.seq && m.seq == MeasurementStore::selected();
    const QColor color = draft ? QColor(0, 220, 255) : selected ? QColor(120, 255, 120) : QColor(255, 235, 59);
    QPen pen(color, 1.5);
    pen.setCosmetic(true);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    QVector<QPointF> s;
    for (const QPointF& pt : m.pts)
        s << t.map(pt);
    auto handle = [&](const QPointF& q) { p.drawEllipse(q, 2.5, 2.5); };
    QPointF labelPos = s.last() + QPointF(8, -8);

    switch (m.type) {
    case Tool::Length:
        if (m.spatial) {
            // 3D: linha tracejada (projeção no corte), pontos vazios e cheio onde a reta cruza este corte
            QPen dash = pen;
            dash.setStyle(Qt::DashLine);
            p.setPen(dash);
            p.drawLine(s[0], s[1]);
            p.setPen(pen);
            double d0 = 0, d1 = 0;
            measure::fromWorld(m.w0, *m_image, &d0);
            measure::fromWorld(m.w1, *m_image, &d1);
            const double f = std::abs(d0 - d1) > 1e-6 ? std::clamp(d0 / (d0 - d1), 0.0, 1.0) : 1.0;
            p.setBrush(color);
            p.drawEllipse(s[0] + (s[1] - s[0]) * f, 3.5, 3.5);
            p.setBrush(Qt::NoBrush);
        } else {
            p.drawLine(s[0], s[1]);
        }
        handle(s[0]);
        handle(s[1]);
        break;
    case Tool::Arrow: {
        p.drawLine(s[0], s[1]);
        const QPointF d = s[0] - s[1];
        const double len = std::hypot(d.x(), d.y());
        if (len > 1) {
            const QPointF u = d / len, n(-u.y(), u.x());
            QPolygonF head;
            head << s[0] << s[0] - u * 12 + n * 5 << s[0] - u * 12 - n * 5;
            p.setBrush(color);
            p.drawPolygon(head);
        }
        labelPos = QPointF();
        break;
    }
    case Tool::Angle:
        p.drawLine(s[0], s[1]);
        if (s.size() > 2)
            p.drawLine(s[1], s[2]);
        for (const QPointF& q : s)
            handle(q);
        labelPos = s.size() > 1 ? s[1] + QPointF(10, 14) : labelPos;
        break;
    case Tool::Cobb:
        p.drawLine(s[0], s[1]);
        if (s.size() > 3)
            p.drawLine(s[2], s[3]);
        for (const QPointF& q : s)
            handle(q);
        if (s.size() > 3)
            labelPos = (s[2] + s[3]) / 2 + QPointF(10, 14);
        break;
    case Tool::Polygon:
    case Tool::Polyline: {
        // lados em leve curva (a mesma curva usada na área e no perímetro)
        const bool closed = m.type == Tool::Polygon && s.size() > 2;
        if (closed && !draft) {
            p.drawPolygon(QPolygonF(measure::smoothPath(s, true)));
        } else {
            p.drawPolyline(QPolygonF(measure::smoothPath(s, false)));
            if (closed) {   // lado de fechamento tracejado enquanto desenha
                QPen dash = pen;
                dash.setStyle(Qt::DashLine);
                p.setPen(dash);
                const QVector<QPointF> loop = measure::smoothPath(s, true);
                p.drawPolyline(QPolygonF(loop.mid(loop.size() - 12) << loop.first()));
                p.setPen(pen);
            }
        }
        if (draft)
            for (const QPointF& q : s)
                handle(q);
        QPointF right = s.first();
        for (const QPointF& q : s)
            if (q.x() > right.x())
                right = q;
        labelPos = right + QPointF(10, 0);
        break;
    }
    case Tool::Freehand: {
        // contorno traçado à mão: fechado depois de pronto; tracejado de volta ao início enquanto desenha
        if (!draft) {
            p.drawPolygon(QPolygonF(s));
        } else {
            p.drawPolyline(QPolygonF(s));
            QPen dash = pen;
            dash.setStyle(Qt::DashLine);
            p.setPen(dash);
            p.drawLine(s.last(), s.first());
            p.setPen(pen);
        }
        QPointF right = s.first();
        for (const QPointF& q : s)
            if (q.x() > right.x())
                right = q;
        labelPos = right + QPointF(10, 0);
        break;
    }
    case Tool::Ellipse:
    case Tool::Rectangle: {
        p.save();
        p.setTransform(t);
        const QRectF r = QRectF(m.pts[0], m.pts[1]).normalized();
        if (m.type == Tool::Ellipse)
            p.drawEllipse(r);
        else
            p.drawRect(r);
        p.restore();
        const QRectF sr = t.mapRect(r);
        labelPos = QPointF(sr.right() + 6, sr.top());
        if (!draft)   // alças nas bordas e no centro: arrastar ajusta (Shift = círculo) ou move
            for (const QPointF& q : measure::handles(m))
                handle(t.map(q));
        break;
    }
    case Tool::Bidimensional:
        if (!m.outline.isEmpty()) {   // contorno da lesão (medição automática)
            QPen op(QColor(255, 140, 0), 1.2);
            op.setCosmetic(true);
            p.save();
            p.setPen(op);
            p.setTransform(t);
            p.drawLines(m.outline);
            p.restore();
        }
        p.drawLine(s[0], s[1]);
        if (s.size() >= 4)
            p.drawLine(s[2], s[3]);
        for (const QPointF& q : s)
            handle(q);
        labelPos = s[1] + QPointF(8, -8);
        break;
    case Tool::Text:
        // seta da ponta (1º ponto) até o texto (2º ponto); só texto com 1 ponto
        if (s.size() > 1) {
            p.drawLine(s[0], s[1]);
            const QPointF d = s[0] - s[1];
            const double len = std::hypot(d.x(), d.y());
            if (len > 1) {
                const QPointF u = d / len, n(-u.y(), u.x());
                QPolygonF head;
                head << s[0] << s[0] - u * 12 + n * 5 << s[0] - u * 12 - n * 5;
                p.setBrush(color);
                p.drawPolygon(head);
            }
            labelPos = s[1] + QPointF(s[1].x() >= s[0].x() ? 4 : -4, -10);
        } else {
            labelPos = s[0];
        }
        if (draft) {
            labelPos = QPointF();   // o texto ainda não existe
        } else {
            QFont f = font();
            f.setPointSizeF(10);
            p.setFont(f);
            const QFontMetrics fm(f);
            const QStringList lines = m.text.split(QLatin1Char('\n'));
            int w = 0;
            for (const QString& l : lines)
                w = std::max(w, fm.horizontalAdvance(l));
            QRectF box(QPointF(), QSizeF(w + 10, fm.height() * lines.size() + 6));
            // texto do lado da seta: à esquerda da cauda se a seta aponta para a direita
            if (s.size() > 1 && s[1].x() < s[0].x())
                box.moveTopRight(labelPos);
            else
                box.moveTopLeft(labelPos);
            if (box.right() > width())
                box.moveRight(width() - 2);
            if (box.left() < 0)
                box.moveLeft(2);
            if (box.bottom() > height())
                box.moveBottom(height() - 2);
            if (box.top() < 0)
                box.moveTop(2);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 0, 0, 170));
            p.drawRoundedRect(box, 3, 3);
            p.setPen(color);
            for (int i = 0; i < lines.size(); ++i)
                p.drawText(QPointF(box.left() + 5, box.top() + 3 + fm.ascent() + i * fm.height()), lines[i]);
            return;
        }
        break;
    case Tool::Probe:
        p.drawLine(s[0] - QPointF(6, 0), s[0] + QPointF(6, 0));
        p.drawLine(s[0] - QPointF(0, 6), s[0] + QPointF(0, 6));
        break;
    default:
        break;
    }

    if (labelPos.isNull())
        return;
    // Ângulo/Cobb incompletos ainda não têm valor
    Measurement complete = m;
    if (complete.pts.size() < requiredPoints(m.type) && m.type != Tool::Bidimensional)
        return;
    QStringList lines = measure::describe(complete, *m_image);
    if (!draft && !m.name.isEmpty() && !lines.isEmpty())
        lines.prepend(m.name);   // nome da lesão (mesmo nome no exame anterior)
    if (lines.isEmpty())
        return;
    QFont f = font();
    f.setPointSizeF(9);
    p.setFont(f);
    const QFontMetrics fm(f);
    int w = 0;
    for (const QString& l : lines)
        w = std::max(w, fm.horizontalAdvance(l));
    QRectF box(labelPos, QSizeF(w + 8, fm.height() * lines.size() + 4));
    // rótulo arrastado: desloca (em pixels da imagem, acompanha o zoom) e liga à medida por uma linha fina
    const bool moved = !draft && !m.labelOffset.isNull() && m.type != Tool::Text;
    if (moved) {
        const QTransform t = imageToScreen();
        box.translate(t.map(m.labelOffset) - t.map(QPointF(0, 0)));
    }
    // mantém o rótulo dentro do viewport
    if (box.right() > width())
        box.moveRight(width() - 2);
    if (box.left() < 0)
        box.moveLeft(2);
    if (box.bottom() > height())
        box.moveBottom(height() - 2);
    if (box.top() < 0)
        box.moveTop(2);
    if (moved) {
        const QPointF anchor = labelPos;
        const QPointF target(std::clamp(anchor.x(), box.left(), box.right()), std::clamp(anchor.y(), box.top(), box.bottom()));
        p.setPen(QPen(QColor(color.red(), color.green(), color.blue(), 170), 1, Qt::DashLine));
        p.drawLine(anchor, target);
    }
    if (!draft && !passing && m.seq && m.type != Tool::Text)
        m_labelRects.insert(m.seq, box);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 150));
    p.drawRect(box);
    p.setPen(color);
    for (int i = 0; i < lines.size(); ++i)
        p.drawText(QPointF(box.left() + 4, box.top() + 2 + fm.ascent() + i * fm.height()), lines[i]);
}

QVector<QLineF> Viewport::referenceLineSegments() const
{
    QVector<QLineF> out;
    if (!m_image || !m_image->hasOrientation || !m_image->hasPosition || !m_series)
        return out;
    const LoadedImage& a = *m_image;
    const double sx = a.hasSpacing ? a.spacingX : 1, sy = a.hasSpacing ? a.spacingY : 1;
    const Vec3 nA = a.rowDir.cross(a.colDir).normalized();
    const QTransform t = imageToScreen();

    for (Viewport* peer : m_peers) {
        // Só a imagem em análise (quadro ativo) marca sua posição nos outros planos: com todas as séries ao mesmo
        // tempo a tela fica poluída de linhas
        if (peer == this || !peer->isActive() || !peer->isVisible() || !peer->series()
            || peer->series()->frameOfReferenceUid.isEmpty()
            || peer->series()->frameOfReferenceUid != m_series->frameOfReferenceUid)
            continue;
        Vec3 pB, nB;
        if (!peer->planeInfo(pB, nB) || std::abs(nA.dot(nB)) > 0.99)
            continue;
        // Plano B em coordenadas de pixel de A: a*u + b*v + c = 0
        const double ca = sx * a.rowDir.dot(nB);
        const double cb = sy * a.colDir.dot(nB);
        const double cc = (a.position - pB).dot(nB);
        const double W = a.width - 1, H = a.height - 1;
        QVector<QPointF> pts;
        auto add = [&](double u, double v) {
            if (u >= -1e-6 && u <= W + 1e-6 && v >= -1e-6 && v <= H + 1e-6)
                pts << QPointF(u, v);
        };
        if (std::abs(cb) > 1e-9) {
            add(0, -cc / cb);
            add(W, -(ca * W + cc) / cb);
        }
        if (std::abs(ca) > 1e-9) {
            add(-cc / ca, 0);
            add(-(cb * H + cc) / ca, H);
        }
        if (pts.size() < 2)
            continue;
        out << QLineF(t.map(pts[0] + QPointF(0.5, 0.5)), t.map(pts[1] + QPointF(0.5, 0.5)));
    }
    return out;
}

void Viewport::drawReferenceLines(QPainter& p)
{
    p.setPen(QPen(QColor(255, 170, 0), 1, Qt::DashLine));
    for (const QLineF& l : referenceLineSegments())
        p.drawLine(l);
}

// ---------------------------------------------------------------- mouse e teclado

void Viewport::updateCursorInfo(const QPoint& pos)
{
    if (!m_image)
        return;
    const QPointF ip = screenToImage(pos);
    const int x = int(std::floor(ip.x())), y = int(std::floor(ip.y()));
    if (!m_image->contains(x, y)) {
        emit cursorInfo(QString());
        return;
    }
    QString v;
    if (m_image->isColor) {
        const QColor c = m_image->color.pixelColor(x, y);
        v = QStringLiteral("RGB %1,%2,%3").arg(c.red()).arg(c.green()).arg(c.blue());
    } else {
        const double val = m_image->valueAt(x, y);
        if (std::isnan(val))
            v = QStringLiteral("sem valor");
        else if (m_image->colormap == Colormap::CurveType)
            v = std::lround(val) == 1 ? QStringLiteral("tipo I") : std::lround(val) == 2 ? QStringLiteral("tipo II")
                                                                                        : QStringLiteral("tipo III");
        else
            v = num(val, 1) + (m_image->units.isEmpty() ? QString() : QLatin1Char(' ') + m_image->units);
    }
    emit cursorInfo(QStringLiteral("X: %1  Y: %2   Valor: %3").arg(x).arg(y).arg(v));
}

void Viewport::finishPolygon()
{
    if (!m_hasDraft || !isPolyTool(m_draft.type))
        return;
    m_draft.pts.resize(std::max(0, m_draftFixed));   // tira o ponto que segue o mouse
    // pontos repetidos (2º clique do duplo clique)
    QVector<QPointF> pts;
    for (const QPointF& q : m_draft.pts)
        if (pts.isEmpty() || QLineF(pts.last(), q).length() > 0.25)
            pts << q;
    m_draft.pts = pts;
    if (pts.size() >= requiredPoints(m_draft.type))
        finishDraft();
    else
        m_hasDraft = false;
    update();
}

std::function<QString(QWidget*, const QString&)> Viewport::s_textPrompt;

void Viewport::finishDraft()
{
    const bool had = m_hasDraft;
    m_hasDraft = false;
    if (had && m_draft.type == Tool::Text) {
        // anotação: pede o texto (vazio ou cancelar descarta)
        const QString title = m_draft.pts.size() > 1 ? QStringLiteral("Seta com texto") : QStringLiteral("Texto");
        QString text;
        if (s_textPrompt) {
            text = s_textPrompt(this, title);
        } else {
            bool ok = false;
            text = QInputDialog::getMultiLineText(this, title, QStringLiteral("Texto da anotação:"), QString(), &ok);
            if (!ok)
                text.clear();
        }
        text = text.trimmed();
        if (text.isEmpty()) {
            update();
            return;
        }
        m_draft.text = text;
    }
    if (had && m_draft.type == Tool::Freehand) {   // mão livre: tira o ponto inicial repetido; contorno curto descarta
        if (m_draft.pts.size() > 1 && m_draft.pts[0] == m_draft.pts[1])
            m_draft.pts.remove(1);
        if (m_draft.pts.size() < 3) {
            update();
            return;
        }
    }
    if (had)
        storeMeasurement(m_draft);
    update();
}

// ---------------------------------------------------------------- troca de quadros

Viewport* Viewport::viewportAt(const QPoint& globalPos)
{
    for (QWidget* w = QApplication::widgetAt(globalPos); w; w = w->parentWidget())
        if (auto* v = qobject_cast<Viewport*>(w))
            return v;
    return nullptr;
}

bool Viewport::inSwapCorner(const QPoint& pos) const
{
    const int zone = std::min({40, width() / 4, height() / 4});
    if (!rect().contains(pos) || pos.x() >= zone || pos.y() >= zone || m_hasDraft || m_magnifying)
        return false;
    // a ponta ou o rótulo de uma medida que esteja no canto tem prioridade
    int m = -1, pt = -1;
    if (m_image && (handleAt(pos, &m, &pt) || labelAt(pos)))
        return false;
    int visible = 0;   // com um quadro só na tela não há com quem trocar
    for (const Viewport* v : s_viewports)
        visible += v->isVisible();
    return visible > 1;
}

void Viewport::setSwapHover(bool on)
{
    if (on == m_swapHover)
        return;
    m_swapHover = on;
    m_overHandle = false;
    if (on) {
        static const QCursor swapCursor(icons::get(QStringLiteral("swap_cursor")).pixmap(32, 32));
        setCursor(swapCursor);
    } else {
        refreshCursor();
    }
    update();
}

void Viewport::endSwap()
{
    if (m_swapOver) {
        m_swapOver->m_swapTarget = false;
        m_swapOver->update();
    }
    m_swapOver = nullptr;
    m_swapPress = m_swapDrag = false;
    m_dragButton = Qt::NoButton;
    setSwapHover(false);
    update();
}

bool Viewport::swapMouse(QMouseEvent* e)
{
    if (e->type() == QEvent::MouseButtonPress) {
        if (m_swapPress)
            return true;   // outro botão durante a troca: ignora
        if (e->button() != Qt::LeftButton || (e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier))
            || !inSwapCorner(e->pos()))
            return false;
        m_swapPress = true;
        m_swapDrag = false;
        m_swapStart = e->pos();
        setSwapHover(true);
        return true;
    }
    if (e->type() == QEvent::MouseMove) {
        if (!m_swapPress) {
            setSwapHover(e->buttons() == Qt::NoButton && m_dragButton == Qt::NoButton && inSwapCorner(e->pos()));
            return m_swapHover;
        }
        if (!m_swapDrag && (e->pos() - m_swapStart).manhattanLength() < QApplication::startDragDistance())
            return true;
        m_swapDrag = true;
        Viewport* over = viewportAt(e->globalPosition().toPoint());
        if (over == this)
            over = nullptr;
        if (over != m_swapOver) {
            for (Viewport* v : {m_swapOver.data(), over})
                if (v) {
                    v->m_swapTarget = v == over;
                    v->update();
                }
            m_swapOver = over;
        }
        update();
        return true;
    }
    if (e->type() == QEvent::MouseButtonRelease && m_swapPress) {
        if (e->button() != Qt::LeftButton)
            return true;
        const QPointer<Viewport> other = m_swapDrag ? viewportAt(e->globalPosition().toPoint()) : nullptr;
        endSwap();
        if (other && other != this)
            emit swapRequested(this, other);
        return true;
    }
    return false;
}

void Viewport::leaveEvent(QEvent* e)
{
    if (!m_swapPress)
        setSwapHover(false);
    QWidget::leaveEvent(e);
}

void Viewport::drawSwap(QPainter& p)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor accent(90, 170, 255);
    if (m_swapHover) {
        const QRect box(3, 3, 28, 28);
        p.setPen(QPen(accent, 1.5));
        p.setBrush(QColor(20, 20, 22, 230));
        p.drawRoundedRect(box, 5, 5);
        p.drawPixmap(box.adjusted(4, 4, -4, -4), icons::get(QStringLiteral("swap")).pixmap(40, 40));
    }
    if (m_swapDrag || m_swapTarget) {
        p.setPen(QPen(accent, m_swapTarget ? 5 : 3, m_swapTarget ? Qt::SolidLine : Qt::DashLine));
        p.setBrush(m_swapTarget ? QColor(90, 170, 255, 45) : QColor(0, 0, 0, 90));
        p.drawRect(rect().adjusted(2, 2, -3, -3));
        QFont f = font();
        f.setPointSizeF(12.5);
        f.setBold(true);
        p.setFont(f);
        const QFontMetrics fm(f);
        const QString text = fm.elidedText(m_swapTarget ? QStringLiteral("Solte para trocar de lugar")
                                                        : QStringLiteral("Arraste até outro quadro"), Qt::ElideRight, width() - 24);
        QRect box(0, 0, fm.horizontalAdvance(text) + 20, fm.height() + 10);
        box.moveCenter(rect().center());
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 190));
        p.drawRoundedRect(box, 5, 5);
        p.setPen(Qt::white);
        p.drawText(box, Qt::AlignCenter, text);
    }
    p.restore();
}

void Viewport::mousePressEvent(QMouseEvent* e)
{
    const bool wasActive = m_active;   // o clique que só ativa o quadro não começa uma distância por cliques
    if (!m_swapPress)
        emit activated(this);
    setFocus();
    if (swapMouse(e))
        return;
    m_pressWasActive = wasActive;
    if (s_mouseHook && m_image && s_mouseHook(*this, e)) {
        m_dragButton = Qt::NoButton;
        return;
    }
    // polígono em andamento: clique com outro botão termina o desenho
    if (m_hasDraft && isPolyTool(m_draft.type) && e->button() != Qt::LeftButton && m_draftFixed >= 1) {
        const Qt::MouseButton polyButton = m_tool == m_draft.type ? Qt::LeftButton
                                         : m_rightTool == m_draft.type ? Qt::RightButton : Qt::MiddleButton;
        if (e->button() != polyButton) {
            finishPolygon();
            m_dragButton = Qt::NoButton;
            return;
        }
    }
    m_lastPos = m_pressPos = e->pos();
    m_pressTime = QDateTime::currentMSecsSinceEpoch();
    m_dragButton = e->button();
    // Shift / Ctrl + arrastar com o esquerdo: ferramentas configuráveis (padrão zoom e mover). Na cruz do MPR e no
    // contador de vértebras o Ctrl continua com a função própria da ferramenta.
    const bool shiftDrag = e->button() == Qt::LeftButton && (e->modifiers() & Qt::ShiftModifier);
    const bool ctrlDrag = e->button() == Qt::LeftButton && !shiftDrag && (e->modifiers() & Qt::ControlModifier)
                          && m_tool != Tool::Crosshair && m_tool != Tool::Vertebra;
    // ponta de uma medida pronta: arrastar ajusta a medida (com qualquer ferramenta, exceto lupa e cruz)
    if (e->button() == Qt::LeftButton && !m_hasDraft && !shiftDrag && !ctrlDrag &&
        m_tool != Tool::Magnifier && m_tool != Tool::Crosshair && handleAt(e->pos(), &m_editIndex, &m_editPoint)) {
        m_dragTool = Tool::Pan;   // não usado: o ajuste trata o arraste
        const auto& list = MeasurementStore::forImage(imageKey());
        if (m_editIndex < list.size())
            MeasurementStore::setSelected(list[m_editIndex].seq);
        updateAll();
        return;
    }
    // rótulo de uma medida: arrastar muda a posição do quadro de texto (não cobre a imagem nem outros rótulos)
    if (e->button() == Qt::LeftButton && !m_hasDraft && !shiftDrag && !ctrlDrag &&
        m_tool != Tool::Magnifier && m_tool != Tool::Crosshair && m_image) {
        if (const quint64 seq = labelAt(e->pos())) {
            MeasurementStore::setSelected(seq);
            updateAll();
            for (const Measurement& m : MeasurementStore::forImage(imageKey()))
                if (m.seq == seq)
                    m_labelOffsetStart = m.labelOffset;
            m_labelDrag = seq;
            m_labelDragStart = screenToImage(e->pos());
            m_editIndex = m_editPoint = -1;
            m_dragTool = Tool::Pan;   // não usado: o arraste do rótulo trata o movimento
            return;
        }
    }
    m_editIndex = m_editPoint = -1;
    m_scrollAccum = 0;
    if (e->button() == Qt::LeftButton)
        m_dragTool = shiftDrag ? m_shiftTool : ctrlDrag ? m_ctrlTool : m_tool;
    else if (e->button() == Qt::MiddleButton)
        m_dragTool = m_middleTool;
    else if (e->button() == Qt::RightButton)
        m_dragTool = m_rightTool;
    else {
        m_dragButton = Qt::NoButton;
        return;
    }
    // clique com ferramenta de navegação (janela, mover, zoom, rolar): seleciona a medida sob o mouse (ou nenhuma)
    if (e->button() == Qt::LeftButton && !shiftDrag && !ctrlDrag && !m_hasDraft && !isMeasurementTool(m_dragTool)
        && m_dragTool != Tool::Crosshair && m_dragTool != Tool::Magnifier && m_dragTool != Tool::Vertebra) {
        const int i = measurementAt(e->pos());
        const quint64 sel = i >= 0 ? MeasurementStore::forImage(imageKey())[i].seq : 0;
        if (sel != MeasurementStore::selected()) {
            MeasurementStore::setSelected(sel);
            updateAll();
        }
    }

    if (m_image && m_dragTool == Tool::Magnifier) {
        m_magnifying = true;
        m_magPos = e->pos();
        setCursor(Qt::BlankCursor);
        update();
        return;
    }
    if (m_image && m_dragTool == Tool::Vertebra) {
        Vec3 w;
        if (worldAt(e->pos(), w))
            emit vertebraClicked(this, w, e->modifiers() & Qt::ControlModifier);
        m_dragButton = Qt::NoButton;
        return;
    }
    // cruz do MPR: arrastar uma linha de referência (longe do centro) ou Ctrl + arrastar gira os outros planos
    if (m_image && m_dragTool == Tool::Crosshair &&
        ((e->modifiers() & Qt::ControlModifier) || overReferenceLine(e->pos()))) {
        m_rotating = crosshairAngle(e->pos(), &m_rotAngle);
        return;
    }
    if (m_image && m_dragTool == Tool::Crosshair) {
        Vec3 w;
        if (worldAt(e->pos(), w))
            emit crosshairMoved(this, w);
        return;
    }
    if (!m_image || !isMeasurementTool(m_dragTool))
        return;

    const QPointF ip = screenToImage(e->pos());
    if (m_dragTool == Tool::Length && floatingDraft()) {   // 2º clique, neste corte ou em outro
        if (e->button() == Qt::LeftButton)
            finishFloatingDraft(ip);
        return;   // direito: ao soltar, desiste
    }
    m_floating = false;
    if (m_dragTool == Tool::Bidimensional && m_hasDraft && m_draft.type == Tool::Bidimensional
        && m_draft.pts.size() == 2) {
        m_draft.pts << ip << ip; // 2º arrasto: eixo curto, perpendicular
        update();
        return;
    }
    if (m_dragTool == Tool::Probe) {
        addMeasurement({Tool::Probe, {ip}});
    } else if (isClickTool(m_dragTool)) {
        if (!m_hasDraft || m_draft.type != m_dragTool) {
            m_draft = {m_dragTool, {ip, ip}};
            m_draftFixed = 1;
            m_hasDraft = true;
        } else if (isPolyTool(m_draft.type)) {
            // clicar perto do 1º ponto fecha o polígono
            const QPointF first = imageToScreen().map(m_draft.pts.first());
            if (m_draft.type == Tool::Polygon && m_draftFixed >= 3 && QLineF(first, e->position()).length() <= 7) {
                finishPolygon();
                return;
            }
            m_draft.pts.last() = ip;
            ++m_draftFixed;
            m_draft.pts << ip;
        } else {
            m_draft.pts.last() = ip;
            if (++m_draftFixed >= requiredPoints(m_draft.type))
                finishDraft();
            else
                m_draft.pts << ip;
        }
    } else {
        m_draft = {m_dragTool, {ip, ip}};
        m_hasDraft = true;
    }
    update();
}

void Viewport::mouseMoveEvent(QMouseEvent* e)
{
    updateCursorInfo(e->pos());
    if (swapMouse(e))
        return;
    if (s_mouseHook && m_image && m_dragButton == Qt::NoButton && s_mouseHook(*this, e))
        return;
    const QPoint d = e->pos() - m_lastPos;
    m_lastPos = e->pos();

    if (m_labelDrag && m_image) {
        if (m_dragButton == Qt::LeftButton)
            for (Measurement& m : MeasurementStore::forImage(imageKey()))
                if (m.seq == m_labelDrag)
                    m.labelOffset = m_labelOffsetStart + (screenToImage(e->position()) - m_labelDragStart);
        update();
        return;
    }
    if (m_editIndex >= 0 && m_image) {
        if (m_dragButton == Qt::LeftButton) {
            auto& list = MeasurementStore::forImage(imageKey());
            if (m_editIndex < list.size()) {
                Measurement& m = list[m_editIndex];
                measure::moveHandle(m, m_editPoint, screenToImage(e->position()), *m_image,
                                    e->modifiers() & Qt::ShiftModifier);
                measure::refresh(m, *m_image);
                update();
            }
        }
        return;
    }
    if (m_dragButton == Qt::NoButton && m_image && !m_hasDraft && !s_mouseHook) {   // cursor sobre as pontas
        int mi, pi;
        const bool over = m_tool == Tool::Crosshair ? overReferenceLine(e->pos())
                          : m_tool != Tool::Magnifier && (handleAt(e->pos(), &mi, &pi) || labelAt(e->pos()));
        if (over != m_overHandle) {
            m_overHandle = over;
            over ? setCursor(m_tool == Tool::Crosshair ? Qt::OpenHandCursor : Qt::SizeAllCursor) : refreshCursor();
        }
    }

    if (m_magnifying) {
        m_magPos = e->pos();
        update();
        return;
    }
    if (m_hasDraft && m_image && m_draft.type == Tool::Bidimensional && m_draft.pts.size() == 4) {
        if (m_dragButton != Qt::NoButton) {
            m_draft.pts[3] = measure::perpendicularEnd(m_draft.pts[0], m_draft.pts[1], m_draft.pts[2],
                                                       screenToImage(e->pos()), *m_image);
            update();
        }
        return;
    }
    if (m_hasDraft && m_image) {
        const QPointF ip = screenToImage(e->pos());
        if (isClickTool(m_draft.type) || m_floating || (m_dragButton != Qt::NoButton && m_dragTool == m_draft.type)) {
            // Shift durante o desenho: círculo perfeito (elipse) ou quadrado (retângulo)
            const bool square = (m_draft.type == Tool::Ellipse || m_draft.type == Tool::Rectangle) &&
                                m_draft.pts.size() >= 2 && (e->modifiers() & Qt::ShiftModifier);
            if (m_draft.type == Tool::Freehand) {   // mão livre: acrescenta pontos a cada ~2 px na tela
                const QTransform t = imageToScreen();
                if (QLineF(t.map(m_draft.pts.last()), e->position()).length() >= 2)
                    m_draft.pts << ip;
            } else {
                m_draft.pts.last() = square ? measure::squareCorner(m_draft.pts.first(), ip, *m_image) : ip;
            }
            update();
        }
    }
    if (m_dragButton == Qt::NoButton || !m_image)
        return;
    if (m_dragTool == Tool::Crosshair && m_rotating) {
        double a = 0;
        if (crosshairAngle(e->pos(), &a)) {
            double delta = a - m_rotAngle;
            while (delta > 3.14159265358979) delta -= 2 * 3.14159265358979;
            while (delta < -3.14159265358979) delta += 2 * 3.14159265358979;
            m_rotAngle = a;
            if (std::abs(delta) > 1e-9)
                emit planeRotated(this, delta);
        }
        return;
    }
    if (m_dragTool == Tool::Crosshair) {
        Vec3 w;
        if (worldAt(e->pos(), w))
            emit crosshairMoved(this, w);
        return;
    }

    switch (m_dragTool) {
    case Tool::WindowLevel: {
        if (m_image->isColor)
            break;
        const double f = std::max(0.25, (double(m_image->maxValue) - m_image->minValue) / 1000.0);
        m_ww = std::max(1.0, m_ww + d.x() * f);
        m_wc = m_wc + d.y() * f;
        m_windowSet = true;
        m_dirty = true;
        update();
        emit windowChanged(this);
        break;
    }
    case Tool::Pan:
        setPan(pan() + d);
        update();
        emit viewChanged(this);
        break;
    case Tool::Zoom:
        m_zoom = std::clamp(m_zoom * std::exp(-d.y() * 0.01), 0.05, 50.0);
        update();
        emit viewChanged(this);
        break;
    case Tool::Scroll: {
        // Arrastar para baixo avança. Séries curtas: mais pixels por imagem; longas: a altura toda percorre a série.
        const int n = imageCount();
        if (n < 2)
            break;
        const double step = std::clamp(double(height()) / n, 2.0, 20.0);
        m_scrollAccum += d.y();
        const int slices = int(m_scrollAccum / step);
        if (slices != 0) {
            m_scrollAccum -= slices * step;
            setIndex(std::clamp(m_index + slices, 0, n - 1));
        }
        break;
    }
    default:
        break;
    }
}

void Viewport::mouseReleaseEvent(QMouseEvent* e)
{
    if (swapMouse(e))
        return;
    if (s_mouseHook && m_image && m_dragButton == Qt::NoButton && s_mouseHook(*this, e))
        return;
    if (e->button() == m_dragButton)
        m_rotating = false;
    if (m_labelDrag && e->button() == Qt::LeftButton) {
        m_labelDrag = 0;
        m_dragButton = Qt::NoButton;
        emit MeasurementNotifier::instance().changed();   // grava a posição (recuperação, sessão)
        update();
        return;
    }
    if (m_editIndex >= 0 && e->button() == Qt::LeftButton) {
        auto& list = MeasurementStore::forImage(imageKey());
        if (m_editIndex < list.size() && m_image) {
            Measurement& m = list[m_editIndex];
            const QPoint d = e->pos() - m_pressPos;
            if (std::abs(d.x()) + std::abs(d.y()) > 0) {
                static const QString note = QStringLiteral("Eixos ajustados à mão");
                if (m.context.endsWith(QStringLiteral("· lesão")) && !m.extra.contains(note))
                    m.extra << note;
                measure::refresh(m, *m_image);
                emit MeasurementNotifier::instance().changed();
            }
        }
        m_editIndex = m_editPoint = -1;
        m_dragButton = Qt::NoButton;
        update();
        return;
    }
    if (m_magnifying && e->button() == m_dragButton) {
        m_magnifying = false;
        refreshCursor();
        update();
    }
    if (e->button() == m_dragButton && m_hasDraft && m_draft.type == Tool::Bidimensional) {
        const QPoint d = e->pos() - m_pressPos;
        const bool moved = std::abs(d.x()) + std::abs(d.y()) > 3;
        if (m_draft.pts.size() == 2 && !moved)
            m_hasDraft = false;          // clique sem arrastar: cancela
        else if (m_draft.pts.size() == 4)
            moved ? finishDraft() : void(m_draft.pts.resize(2)); // espera o eixo curto
        m_dragButton = Qt::NoButton;
        update();
        return;
    }
    if (floatingDraft() && e->button() == Qt::RightButton && m_dragButton == Qt::RightButton
        && (e->pos() - m_pressPos).manhattanLength() <= 5) {   // clique direito: desiste do 1º ponto
        m_hasDraft = false;
        m_dragButton = Qt::NoButton;
        update();
        return;
    }
    if (e->button() == m_dragButton && m_hasDraft && !m_floating && !isClickTool(m_draft.type)) {
        const QPoint d = e->pos() - m_pressPos;
        if (std::abs(d.x()) + std::abs(d.y()) > 3) {
            m_dragButton = Qt::NoButton;
            finishDraft();
        } else if (m_draft.type == Tool::Text) {
            m_draft.pts.resize(1);   // clique simples: só o texto, sem seta
            m_dragButton = Qt::NoButton;
            finishDraft();
        }
        else if (m_draft.type == Tool::Length && e->button() == Qt::LeftButton && m_pressWasActive && m_image) {
            // clique sem arrastar (no direito, o clique abre a lista de séries): fixa o 1º ponto; dá para rolar e clicar o 2º em outro corte (distância 3D)
            m_floating = true;
            m_floatingKey = imageKey();
            m_floatingHasWorld = measure::hasGeometry(*m_image);
            if (m_floatingHasWorld)
                m_floatingWorld = measure::toWorld(m_draft.pts[0], *m_image);
        } else {
            m_hasDraft = false;
        }
        update();
    }
    // clique simples com o botão direito (sem arrastar): lista de séries para trocar a do quadro. Não vale quando o
    // botão direito faz uma ferramenta de cliques (ângulo, polígono, sonda, vértebras), em que o clique é a ação.
    const bool rightClickTool = isClickTool(m_rightTool) || m_rightTool == Tool::Probe || m_rightTool == Tool::Vertebra;
    if (e->button() == Qt::RightButton && m_dragButton == Qt::RightButton && !rightClickTool && !m_hasDraft) {
        const QPoint d = e->pos() - m_pressPos;
        if (std::abs(d.x()) + std::abs(d.y()) <= 5) {
            m_dragButton = Qt::NoButton;
            emit seriesMenuRequested(this, e->globalPosition().toPoint());
            return;
        }
    }
    if (e->button() == m_dragButton)
        m_dragButton = Qt::NoButton;
}

void Viewport::mouseDoubleClickEvent(QMouseEvent* e)
{
    // Duplo clique (botão esquerdo) maximiza ou restaura o quadro com qualquer ferramenta. O primeiro clique do par
    // não deve deixar medida: desfaz a sonda criada por ele e cancela uma medida de cliques recém-iniciada.
    if (e->button() != Qt::LeftButton || (e->modifiers() & Qt::ShiftModifier))
        return;
    if (!m_hasDraft && m_image)
        if (const quint64 seq = labelAt(e->pos())) {   // duplo clique no rótulo: volta à posição padrão
            for (Measurement& m : MeasurementStore::forImage(imageKey()))
                if (m.seq == seq)
                    m.labelOffset = QPointF();
            m_labelDrag = 0;
            emit MeasurementNotifier::instance().changed();
            update();
            return;
        }
    if (m_hasDraft && isPolyTool(m_draft.type) && m_draftFixed > 1) {
        finishPolygon();   // duplo clique termina o polígono
        m_dragButton = Qt::NoButton;
        return;
    }
    if (floatingDraft() && imageKey() != m_floatingKey) {   // 2º clique rápido, já em outro corte
        finishFloatingDraft(screenToImage(e->pos()));
        return;
    }
    if (m_hasDraft) {
        if (!floatingDraft() && (!isClickTool(m_draft.type) || m_draftFixed > 1))
            return;   // medida em andamento (ex.: 2º ponto do ângulo): o duplo clique faz parte dela
        m_hasDraft = false;
    } else if (m_tool == Tool::Probe && !imageKey().isEmpty()) {
        const QVector<Measurement>& list = MeasurementStore::forImage(imageKey());
        if (!list.isEmpty() && list.last().type == Tool::Probe)
            MeasurementStore::removeAt(imageKey(), list.size() - 1);
    }
    m_dragButton = Qt::NoButton;
    update();
    emit maximizeRequested(this);
}

void Viewport::wheelEvent(QWheelEvent* e)
{
    const bool alt = e->modifiers() & Qt::AltModifier;
    // com Alt, o Qt pode entregar a roda como horizontal
    const int delta = e->angleDelta().y() != 0 || !alt ? e->angleDelta().y() : e->angleDelta().x();
    if (delta == 0)
        return;
    if (alt) {   // o menu da janela não deve abrir ao soltar o Alt depois da roda (a barra só vigia cliques e teclas)
        QObject none;
        QEvent other(QEvent::ActivationChange);
        QCoreApplication::sendEvent(&none, &other);
    }
    if (m_magnifying) {
        double& f = appSettings().magnifierFactor;
        f = std::clamp(f * (delta > 0 ? 1.25 : 0.8), 1.5, 8.0);
        update();
        return;
    }
    if (e->modifiers() & Qt::ControlModifier) {
        m_zoom = std::clamp(m_zoom * (delta > 0 ? 1.1 : 1 / 1.1), 0.05, 50.0);
        update();
        emit viewChanged(this);
    } else {
        m_soloScroll = alt;
        setIndex(m_index + (delta > 0 ? -1 : 1));
        m_soloScroll = false;
    }
    if (floatingDraft() && m_image)
        m_draft.pts[1] = screenToImage(e->position());
    updateCursorInfo(e->position().toPoint());
}

void Viewport::keyPressEvent(QKeyEvent* e)
{
    const int k = e->key();
    if (k >= Qt::Key_0 && k <= Qt::Key_9 && !(e->modifiers() & Qt::ControlModifier)) {
        const int n = k - Qt::Key_0;
        if (n == 0)
            resetWindow();
        else if (m_series && m_series->modality == QLatin1String("CT") && n <= int(appSettings().ctPresets.size()))
            setWindow(appSettings().ctPresets[n - 1].center, appSettings().ctPresets[n - 1].width);
        return;
    }
    switch (k) {
    case Qt::Key_Up: case Qt::Key_Left: setIndex(m_index - 1); break;
    case Qt::Key_Down: case Qt::Key_Right: setIndex(m_index + 1); break;
    case Qt::Key_PageUp: setIndex(m_index - std::max(1, imageCount() / 10)); break;
    case Qt::Key_PageDown: setIndex(m_index + std::max(1, imageCount() / 10)); break;
    case Qt::Key_Home: setIndex(0); break;
    case Qt::Key_End: setIndex(imageCount() - 1); break;
    case Qt::Key_I: toggleInvert(); break;
    case Qt::Key_R:   // R sozinho = ferramenta Rolar (atalho da janela); Shift+R restaura
        if (e->modifiers() & Qt::ShiftModifier) {
            resetView();
            resetWindow();
        }
        break;
    case Qt::Key_H: flipHorizontal(); break;
    case Qt::Key_V: flipVertical(); break;
    case Qt::Key_Period: rotate(90); break;
    case Qt::Key_Comma: rotate(-90); break;
    case Qt::Key_Space: toggleCine(); break;
    case Qt::Key_Plus: case Qt::Key_Equal:
        m_fps = std::min(120.0, m_fps + 5);
        if (m_cine.isActive()) m_cine.start(int(1000.0 / m_fps));
        update();
        break;
    case Qt::Key_Minus:
        m_fps = std::max(1.0, m_fps - 5);
        if (m_cine.isActive()) m_cine.start(int(1000.0 / m_fps));
        update();
        break;
    case Qt::Key_Escape:
        if (m_swapPress) {   // desiste da troca
            endSwap();
            break;
        }
        m_hasDraft = false;
        MeasurementStore::setSelected(0);
        updateAll();
        break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        finishPolygon();
        break;
    case Qt::Key_Delete:
        if (e->modifiers() & Qt::ControlModifier)
            deleteAllMeasurements();
        else
            deleteMeasurementNear(mapFromGlobal(QCursor::pos()));
        break;
    default:
        QWidget::keyPressEvent(e);
    }
}

void Viewport::resizeEvent(QResizeEvent*)
{
    update();
}

void Viewport::dragEnterEvent(QDragEnterEvent* e)
{
    if (e->mimeData()->hasFormat(kSeriesMime))
        e->acceptProposedAction();
    else
        e->ignore();
}

void Viewport::dropEvent(QDropEvent* e)
{
    if (!e->mimeData()->hasFormat(kSeriesMime))
        return;
    emit activated(this);
    emit seriesDropped(this, QString::fromUtf8(e->mimeData()->data(kSeriesMime)));
    e->acceptProposedAction();
}
