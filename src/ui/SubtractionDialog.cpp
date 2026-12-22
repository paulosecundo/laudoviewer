#include "SubtractionDialog.h"
#include "Measurement.h"
#include "Viewport.h"
#include "core/ImageCache.h"
#include "core/Perfusion.h"

#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMouseEvent>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>
#include <cmath>

using subtraction::Manual;
using subtraction::Shift;

namespace {
QDoubleSpinBox* field(QWidget* parent, const QString& name, double limit, double step, const QString& suffix)
{
    auto* s = new QDoubleSpinBox(parent);
    s->setObjectName(name);
    s->setLocale(QLocale(QLocale::Portuguese, QLocale::Brazil));
    s->setRange(-limit, limit);
    s->setDecimals(1);
    s->setSingleStep(step);
    s->setSuffix(suffix);
    return s;
}
} // namespace

SubtractionDialog::SubtractionDialog(ShowSeries show, std::function<void()> renamed, QWidget* parent)
    : QDialog(parent, Qt::Tool), m_show(std::move(show)), m_renamed(std::move(renamed))
{
    setObjectName(QStringLiteral("subtracao_manual_dialogo"));
    setWindowTitle(QStringLiteral("Subtração manual"));
    auto* lay = new QVBoxLayout(this);
    auto* form = new QFormLayout;
    m_post = new QComboBox(this);
    m_post->setObjectName(QStringLiteral("subtracaoPos"));
    m_pre = new QComboBox(this);
    m_pre->setObjectName(QStringLiteral("subtracaoPre"));
    for (QComboBox* c : {m_post, m_pre}) {
        c->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        c->setMinimumContentsLength(28);
    }
    form->addRow(QStringLiteral("Série com contraste:"), m_post);
    form->addRow(QStringLiteral("menos o pré-contraste:"), m_pre);
    lay->addLayout(form);
    m_calc = new QPushButton(QStringLiteral("Calcular subtração"), this);
    m_calc->setObjectName(QStringLiteral("subtracaoCalcular"));
    lay->addWidget(m_calc);
    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    lay->addWidget(m_status);

    m_fix = new QGroupBox(QStringLiteral("Correção de movimento"), this);
    auto* fix = new QVBoxLayout(m_fix);
    m_sliceLabel = new QLabel(m_fix);
    m_sliceLabel->setObjectName(QStringLiteral("subtracaoCorte"));
    m_sliceLabel->setWordWrap(true);
    m_sliceLabel->setToolTip(QStringLiteral("Média do sinal \"a menos\" no corte: quanto menor, melhor o alinhamento"));
    fix->addWidget(m_sliceLabel);
    m_drag = new QCheckBox(QStringLiteral("Ajustar arrastando na imagem"), m_fix);
    m_drag->setObjectName(QStringLiteral("subtracaoArrastar"));
    m_drag->setChecked(true);
    m_drag->setToolTip(QStringLiteral("Na subtração: botão esquerdo desloca o pré-contraste; Ctrl + esquerdo gira;\n"
                                      "Alt + esquerdo, para cima ou para baixo, busca o pré-contraste em outro corte.\n"
                                      "Shift + esquerdo usa a ferramenta normal; direito, meio e roda não mudam."));
    fix->addWidget(m_drag);
    auto* ff = new QFormLayout;
    m_scope = new QComboBox(m_fix);
    m_scope->addItems({QStringLiteral("Só neste corte"), QStringLiteral("Neste corte e nos seguintes"),
                       QStringLiteral("Em todos os cortes")});
    m_scope->setObjectName(QStringLiteral("subtracaoAlcance"));
    m_scope->setToolTip(QStringLiteral("Com vários cortes, o ajuste é somado ao que cada um já tem"));
    ff->addRow(QStringLiteral("Aplicar:"), m_scope);
    m_dx = field(m_fix, QStringLiteral("subtracaoX"), 100, 0.2, QStringLiteral(" mm"));
    m_dy = field(m_fix, QStringLiteral("subtracaoY"), 100, 0.2, QStringLiteral(" mm"));
    m_angle = field(m_fix, QStringLiteral("subtracaoGiro"), 45, 0.2, QStringLiteral("°"));
    ff->addRow(QStringLiteral("Horizontal (+ direita):"), m_dx);
    ff->addRow(QStringLiteral("Vertical (+ para baixo):"), m_dy);
    ff->addRow(QStringLiteral("Giro (+ horário):"), m_angle);
    m_dz = field(m_fix, QStringLiteral("subtracaoZ"), 200, 0.5, QStringLiteral(" mm"));
    m_dz->setToolTip(QStringLiteral("Movimento entre cortes: desloca o pré-contraste na direção dos próximos cortes (+) ou dos anteriores (−).\n"
                                    "Entre dois cortes, o pré-contraste é interpolado."));
    ff->addRow(QStringLiteral("Entre cortes (+ próximos):"), m_dz);
    fix->addLayout(ff);
    m_edges = new QCheckBox(QStringLiteral("Realçar o desalinhamento (cinza = igual, preto = sobra)"), m_fix);
    m_edges->setObjectName(QStringLiteral("subtracaoBordas"));
    m_edges->setToolTip(QStringLiteral("Janela centrada em zero: as bordas pretas e brancas somem quando as fases coincidem"));
    fix->addWidget(m_edges);
    auto* row = new QHBoxLayout;
    auto* zero = new QPushButton(QStringLiteral("Zerar este corte"), m_fix);
    auto* zeroAll = new QPushButton(QStringLiteral("Zerar todos"), m_fix);
    row->addWidget(zero);
    row->addWidget(zeroAll);
    fix->addLayout(row);
    lay->addWidget(m_fix);
    auto* close = new QPushButton(QStringLiteral("Fechar"), this);
    lay->addWidget(close, 0, Qt::AlignRight);
    for (QPushButton* b : {m_calc, zero, zeroAll, close})
        b->setAutoDefault(false);

    m_pending = new QTimer(this);
    m_pending->setSingleShot(true);
    m_pending->setInterval(250);
    connect(m_pending, &QTimer::timeout, this, &SubtractionDialog::flush);
    connect(m_calc, &QPushButton::clicked, this, &SubtractionDialog::calculate);
    for (QDoubleSpinBox* s : {m_dx, m_dy, m_angle, m_dz})
        connect(s, &QDoubleSpinBox::valueChanged, this, &SubtractionDialog::applyFromFields);
    connect(m_edges, &QCheckBox::toggled, this, &SubtractionDialog::applyWindow);
    connect(zero, &QPushButton::clicked, this, [this]() { resetSlices(false); });
    connect(zeroAll, &QPushButton::clicked, this, [this]() { resetSlices(true); });
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    for (Viewport* v : Viewport::all())
        connect(v, &Viewport::imageChanged, this, &SubtractionDialog::onImageChanged);
    setCurrent(nullptr);
    resize(400, 460);
}

SubtractionDialog::~SubtractionDialog()
{
    removeHook();
}

void SubtractionDialog::setStudy(const StudyPtr& study, const SeriesPtr& active)
{
    m_study = study;
    m_post->clear();
    m_pre->clear();
    m_status->clear();
    if (!study) {
        setCurrent(nullptr);
        return;
    }
    const auto list = subtraction::candidates(*study);
    for (const SeriesPtr& s : list) {
        const QString text = QStringLiteral("%1 · S%2 · %3 imagens")
                                 .arg(s->description.trimmed().isEmpty() ? QStringLiteral("(sem descrição)") : s->description.trimmed())
                                 .arg(s->seriesNumber)
                                 .arg(s->images.size());
        for (QComboBox* c : {m_post, m_pre}) {
            c->addItem(text, s->seriesUid);
            c->setItemData(c->count() - 1, text, Qt::ToolTipRole);
        }
    }
    m_calc->setEnabled(list.size() >= 2);
    if (list.size() < 2)
        m_status->setText(QStringLiteral("O exame não tem duas séries com posição e orientação para subtrair."));
    // subtração manual no quadro: retoma os ajustes dela
    if (const auto m = active ? Manual::find(active->seriesUid) : nullptr) {
        selectSeries(m->post()->seriesUid, m->pre()->seriesUid);
        setCurrent(m);
        return;
    }
    setCurrent(nullptr);
    // sugestão: a 1ª fase do dinâmico como pré; a do quadro como pós (ou a 2ª, se o quadro mostra o pré)
    SeriesPtr ref = active;
    if (active) {
        const QString origin = perfusion::derivedSourceUid(active->seriesUid);
        for (const SeriesPtr& s : list)
            if (s->seriesUid == origin)
                ref = s;
    }
    const auto phases = perfusion::findPhases(*study, ref);
    if (phases.size() >= 2) {
        const QString pre = phases[0].series->seriesUid;
        const QString post = ref->seriesUid != pre ? ref->seriesUid : phases[1].series->seriesUid;
        selectSeries(post, pre);
    } else if (list.size() >= 2) {
        const int at = ref ? m_post->findData(ref->seriesUid) : -1;
        m_post->setCurrentIndex(at >= 0 ? at : 1);
        m_pre->setCurrentIndex(m_post->currentIndex() == 0 ? 1 : 0);
    }
}

bool SubtractionDialog::selectSeries(const QString& postUid, const QString& preUid)
{
    const int a = m_post->findData(postUid), b = m_pre->findData(preUid);
    if (a < 0 || b < 0)
        return false;
    m_post->setCurrentIndex(a);
    m_pre->setCurrentIndex(b);
    return true;
}

void SubtractionDialog::calculate()
{
    if (m_busy || !m_study)
        return;
    SeriesPtr pre, post;
    for (const SeriesPtr& s : m_study->series) {
        if (s->seriesUid == m_pre->currentData().toString())
            pre = s;
        if (s->seriesUid == m_post->currentData().toString())
            post = s;
    }
    if (!pre || !post || pre == post) {
        m_status->setText(QStringLiteral("Escolha duas séries diferentes."));
        emit calculated(false, m_status->text());
        return;
    }
    flush();
    // a mesma dupla já foi calculada: volta a ela, com os ajustes feitos
    if (const auto m = Manual::find(Manual::uidFor(*pre, *post));
        m && m->pre() == pre && m->post() == post) {
        m_show(m_study, m->series());
        setCurrent(m);
        emit calculated(true, {});
        return;
    }
    m_busy = true;
    m_calc->setEnabled(false);
    m_status->setText(QStringLiteral("Calculando..."));
    using Out = std::pair<std::shared_ptr<Manual>, QString>;
    auto* watcher = new QFutureWatcher<Out>(this);
    connect(watcher, &QFutureWatcher<Out>::finished, this, [this, watcher, study = m_study]() {
        const Out r = watcher->result();
        watcher->deleteLater();
        m_busy = false;
        m_calc->setEnabled(true);
        if (!r.first) {
            m_status->setText(r.second);
            emit calculated(false, r.second);
            return;
        }
        Manual::registerSession(r.first);
        m_show(study, r.first->series());
        setCurrent(r.first);
        m_status->setText(r.first->skippedSlices() > 0
                              ? QStringLiteral("%1 cortes subtraídos; %2 sem corte correspondente no pré-contraste ficaram de fora.")
                                    .arg(r.first->count())
                                    .arg(r.first->skippedSlices())
                              : QStringLiteral("%1 cortes subtraídos.").arg(r.first->count()));
        emit calculated(true, {});
    });
    watcher->setFuture(QtConcurrent::run([pre, post]() {
        QString err;
        auto m = Manual::create(pre, post, &err);
        return Out(m, err);
    }));
}

Viewport* SubtractionDialog::target() const
{
    Viewport* found = nullptr;
    if (m_sub)
        for (Viewport* v : Viewport::all())
            if (!v->isHidden() && v->series() == m_sub->series() && (!found || v->isActive()))
                found = v;
    return found;
}

void SubtractionDialog::setCurrent(const std::shared_ptr<Manual>& m)
{
    if (m_sub && m_sub != m)
        flush();
    m_sub = m;
    m_dragView = nullptr;
    m_fix->setEnabled(m != nullptr);
    m_slice = 0;
    if (Viewport* v = target())
        m_slice = v->index();
    if (m)   // um quarto do espaçamento entre cortes por clique na seta
        m_dz->setSingleStep(std::max(0.1, std::round(m->sliceGap() * 2.5) / 10));
    refreshFields();
    if (m)
        applyWindow();
}

void SubtractionDialog::onImageChanged(Viewport* v)
{
    if (!m_sub || v->series() != m_sub->series())
        return;
    const int i = v->index();
    if (m_sub->isDirty(i)) {   // rolou antes de o ajuste chegar a este corte
        m_sub->recompute(i);
        refreshViews({i});
    }
    if (v != target())
        return;
    m_slice = i;
    refreshFields();
}

void SubtractionDialog::setScope(Scope s)
{
    m_scope->setCurrentIndex(int(s));
}

void SubtractionDialog::applyDelta(const Shift& delta)
{
    if (!m_sub || delta.isNull())
        return;
    const int scope = m_scope->currentIndex();
    const bool renamedBefore = m_sub->correctedCount() > 0;
    const int first = scope == AllSlices ? 0 : m_slice, last = scope == ThisSlice ? m_slice : m_sub->count() - 1;
    for (int i = first; i <= last; ++i)
        m_sub->setShift(i, m_sub->shift(i) + delta);
    m_sub->recompute(m_slice);   // o corte à vista na hora; os outros quando o ajuste parar
    refreshViews({m_slice});
    refreshFields();
    if (scope != ThisSlice)
        m_pending->start();
    if (renamedBefore != (m_sub->correctedCount() > 0) && m_renamed)
        m_renamed();
}

Shift SubtractionDialog::toScreen(const Shift& s) const
{
    const double det = m_ux.x() * m_uy.y() - m_ux.y() * m_uy.x();   // espelhado: o giro inverte
    return {s.dx * m_ux.x() + s.dy * m_uy.x(), s.dx * m_ux.y() + s.dy * m_uy.y(), s.angle * det, s.dz};
}

Shift SubtractionDialog::toImage(const Shift& s) const
{
    const double det = m_ux.x() * m_uy.y() - m_ux.y() * m_uy.x();
    return {s.dx * m_ux.x() + s.dy * m_ux.y(), s.dx * m_uy.x() + s.dy * m_uy.y(), s.angle * det, s.dz};
}

void SubtractionDialog::applyFromFields()
{
    if (m_filling || !m_sub)
        return;
    // Compara com o valor mostrado (uma casa): mexer num campo não arredonda os outros
    const Shift now = toScreen(m_sub->shift(m_slice));
    const auto diff = [](double typed, double have) { return std::abs(typed - have) < 0.05 + 1e-9 ? 0.0 : typed - have; };
    applyDelta(toImage({diff(m_dx->value(), now.dx), diff(m_dy->value(), now.dy), diff(m_angle->value(), now.angle),
                        diff(m_dz->value(), now.dz)}));
}

void SubtractionDialog::flush()
{
    m_pending->stop();
    if (!m_sub)
        return;
    const auto done = m_sub->recomputePending();
    if (!done.empty())
        refreshViews(done);
}

void SubtractionDialog::resetSlices(bool all)
{
    if (!m_sub)
        return;
    for (int i = all ? 0 : m_slice; i < (all ? m_sub->count() : m_slice + 1); ++i)
        if (!m_sub->shift(i).isNull())
            m_sub->setShift(i, {});
    flush();
    refreshFields();
    if (m_renamed)
        m_renamed();
}

void SubtractionDialog::refreshViews(const std::vector<int>& slices)
{
    bool changed = false;
    for (int i : slices) {
        const ImageRef& ref = m_sub->series()->images[size_t(i)];
        for (Viewport* v : Viewport::all())
            if (v->series() == m_sub->series() && v->index() == i)
                v->reloadImage();
        // ROIs feitas neste corte: valores da imagem nova
        auto& list = MeasurementStore::forImage(ref.key());
        if (!list.isEmpty())
            if (const ImagePtr img = ImageCache::instance().get(ref)) {
                for (Measurement& m : list)
                    measure::refresh(m, *img);
                changed = true;
            }
    }
    if (changed)
        emit MeasurementNotifier::instance().changed();
}

void SubtractionDialog::refreshFields()
{
    m_filling = true;
    const bool on = m_sub && m_slice < m_sub->count();
    if (Viewport* v = target()) {
        const QTransform t = v->imageToScreen();
        const auto axis = [&](const QPointF& p) {   // só giros de 90° e espelhamentos: ±1 ou 0
            const QPointF d = t.map(p) - t.map(QPointF(0, 0));
            const double len = std::hypot(d.x(), d.y());
            return len > 0 ? QPointF(std::round(d.x() / len), std::round(d.y() / len)) : p;
        };
        m_ux = axis({1, 0});
        m_uy = axis({0, 1});
    }
    const Shift s = on ? toScreen(m_sub->shift(m_slice)) : Shift{};
    m_dx->setValue(s.dx);
    m_dy->setValue(s.dy);
    m_angle->setValue(s.angle);
    m_dz->setValue(s.dz);
    m_filling = false;
    if (!on) {
        m_sliceLabel->setText(QStringLiteral("Calcule a subtração para corrigir o movimento."));
        return;
    }
    const QLocale br(QLocale::Portuguese, QLocale::Brazil);
    const double pre = m_sub->preSlice(m_slice);
    if (pre < 0) {
        m_sliceLabel->setText(QStringLiteral("<b>Corte %1 de %2</b><br>O pré-contraste não chega até aqui com este "
                                             "deslocamento entre cortes: a subtração deste corte fica vazia.")
                                  .arg(m_slice + 1)
                                  .arg(m_sub->count()));
        return;
    }
    QString text = QStringLiteral("<b>Corte %1 de %2</b> · cortes corrigidos: %3<br>Resíduo negativo: %4")
                       .arg(m_slice + 1)
                       .arg(m_sub->count())
                       .arg(m_sub->correctedCount())
                       .arg(br.toString(m_sub->residual(m_slice), 'f', 1));
    if (!s.isNull())
        text += QStringLiteral(" · sem correção: %1").arg(br.toString(m_sub->originalResidual(m_slice), 'f', 1));
    if (s.dz != 0)
        text += QStringLiteral("<br>Usando o corte %1 do pré-contraste").arg(br.toString(pre, 'f', 1));
    m_sliceLabel->setText(text);
}

void SubtractionDialog::applyWindow()
{
    if (!m_sub)
        return;
    const double top = m_sub->windowTop();
    for (Viewport* v : Viewport::all())
        if (v->series() == m_sub->series())
            m_edges->isChecked() ? v->setWindow(0, 2 * top) : v->setWindow(top / 2, top);
}

void SubtractionDialog::installHook()
{
    if (m_hooked)
        return;
    Viewport::setMouseHook([this](Viewport& v, QMouseEvent* e) { return onMouse(v, e); });
    m_hooked = true;
}

void SubtractionDialog::removeHook()
{
    if (!m_hooked)
        return;
    Viewport::setMouseHook(nullptr);
    m_hooked = false;
}

void SubtractionDialog::showEvent(QShowEvent* e)
{
    installHook();
    QDialog::showEvent(e);
}

void SubtractionDialog::closeEvent(QCloseEvent* e)
{
    removeHook();
    flush();
    if (m_edges->isChecked())
        m_edges->setChecked(false);   // a subtração volta à janela de leitura
    QDialog::closeEvent(e);
}

bool SubtractionDialog::onMouse(Viewport& v, QMouseEvent* e)
{
    if (m_dragView) {
        if (m_dragView != &v)
            return false;
        const bool release = e->type() == QEvent::MouseButtonRelease && e->button() == Qt::LeftButton;
        if (e->type() == QEvent::MouseMove || release) {
            const ImagePtr img = v.currentImage();
            if (img && m_sub && v.index() == m_slice) {
                // posição na imagem em mm, em relação ao centro dela (o giro e o espelhamento da tela não importam)
                const auto mm = [&](const QPointF& screen) {
                    const QPointF p = v.screenToImage(screen);
                    return QPointF((p.x() - img->width / 2.0) * img->spacingX, (p.y() - img->height / 2.0) * img->spacingY);
                };
                const QPointF a = mm(m_dragLast), b = mm(e->position());
                Shift d;
                if (m_dragMode == Depth) {   // 60 pixels = um corte; para cima, os próximos
                    d.dz = (m_dragLast.y() - e->position().y()) / 60.0 * std::max(0.1, m_sub->sliceGap());
                } else if (m_dragMode == Move) {
                    d.dx = b.x() - a.x();
                    d.dy = b.y() - a.y();
                } else if (std::hypot(a.x(), a.y()) > 1 && std::hypot(b.x(), b.y()) > 1) {
                    d.angle = (std::atan2(b.y(), b.x()) - std::atan2(a.y(), a.x())) * 180 / M_PI;
                    d.angle -= 360 * std::round(d.angle / 360);
                }
                m_dragLast = e->position();
                applyDelta(d);
            }
            if (release)
                m_dragView = nullptr;
        }
        return true;
    }
    if (e->type() != QEvent::MouseButtonPress || e->button() != Qt::LeftButton || (e->modifiers() & Qt::ShiftModifier)
        || !m_drag->isChecked() || !m_sub || v.series() != m_sub->series())
        return false;
    m_slice = v.index();
    refreshFields();
    m_dragView = &v;
    m_dragLast = e->position();
    m_dragMode = e->modifiers() & Qt::ControlModifier ? Rotate : e->modifiers() & Qt::AltModifier ? Depth : Move;
    return true;
}
