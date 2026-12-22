#include "LiverVolumetryDialog.h"
#include "Measurement.h"
#include "Viewport.h"
#include "core/ImageCache.h"
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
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
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrent>
#include <cmath>

namespace {

QString num(double v, int prec = 0)
{
    return QLocale(QLocale::Portuguese, QLocale::Brazil).toString(v, 'f', prec);
}

constexpr QRgb kLiverColor = qRgb(60, 210, 90);
constexpr QRgb kSideAColor = qRgb(255, 170, 40);
constexpr QRgb kSideBColor = qRgb(70, 160, 255);

QRgb organColor(organ::Kind k)
{
    switch (k) {
    case organ::Kind::Spleen: return qRgb(190, 110, 255);
    case organ::Kind::KidneyRight: return qRgb(255, 215, 60);
    case organ::Kind::KidneyLeft: return qRgb(60, 215, 255);
    default: return kLiverColor;
    }
}

// Pixel da imagem (coordenadas contínuas) → ponto do paciente
bool imageToWorld(const LoadedImage& img, const QPointF& p, Vec3* out)
{
    if (!img.hasPosition || !img.hasOrientation)
        return false;
    *out = img.position + img.rowDir * ((p.x() - 0.5) * img.spacingX) + img.colDir * ((p.y() - 0.5) * img.spacingY);
    return true;
}

} // namespace

LiverVolumetryDialog::LiverVolumetryDialog(VolumeProvider provider, ActiveViewport active, QWidget* parent)
    : QDialog(parent), m_provider(std::move(provider)), m_active(std::move(active))
{
    setWindowTitle(QStringLiteral("Volumetria de órgãos"));
    setObjectName(QStringLiteral("volumetriaHepatica"));
    setModal(false);
    auto* root = new QVBoxLayout(this);

    auto* organRow = new QHBoxLayout;
    organRow->addWidget(new QLabel(QStringLiteral("Órgão:")));
    m_organBox = new QComboBox;
    m_organBox->setObjectName(QStringLiteral("orgao"));
    for (int i = 0; i < organ::kKindCount; ++i)
        m_organBox->addItem(organ::title(organ::Kind(i)));
    m_organBox->setToolTip(QStringLiteral("Cada órgão guarda a própria segmentação; os resultados reúnem todos os "
                                          "órgãos calculados"));
    organRow->addWidget(m_organBox);
    organRow->addStretch();
    root->addLayout(organRow);

    m_series = new QLabel(QStringLiteral("Clique em \"Marcar ponto no fígado\" e depois no parênquima hepático, "
                                         "numa TC com contraste (fase portal)."));
    m_series->setWordWrap(true);
    root->addWidget(m_series);

    // Segmentação
    auto* segBox = new QGroupBox(QStringLiteral("Segmentação automática"));
    auto* form = new QFormLayout(segBox);
    m_pick = new QPushButton(QStringLiteral("Marcar ponto no fígado"));
    m_pick->setCheckable(true);
    m_pick->setToolTip(QStringLiteral("O próximo clique numa imagem define o ponto inicial e calcula o volume"));
    form->addRow(m_pick);
    auto* range = new QHBoxLayout;
    m_lo = new QSpinBox;
    m_hi = new QSpinBox;
    for (QSpinBox* s : {m_lo, m_hi}) {
        s->setRange(-1000, 3000);
        s->setSuffix(QStringLiteral(" HU"));
    }
    m_lo->setObjectName(QStringLiteral("densidadeMin"));
    m_hi->setObjectName(QStringLiteral("densidadeMax"));
    m_lo->setValue(60);
    m_hi->setValue(200);
    range->addWidget(m_lo);
    range->addWidget(new QLabel(QStringLiteral("a")));
    range->addWidget(m_hi);
    form->addRow(QStringLiteral("Densidade:"), range);
    m_separation = new QDoubleSpinBox;
    m_separation->setRange(0, 15);
    m_separation->setSingleStep(0.5);
    m_separation->setDecimals(1);
    m_separation->setValue(5);
    m_separation->setSuffix(QStringLiteral(" mm"));
    m_separation->setToolTip(QStringLiteral("Corta pontes finas com órgãos vizinhos (coração, rim, baço, músculos). "
                                            "Aumente se a segmentação vazar; 0 = sem separação."));
    form->addRow(QStringLiteral("Separação de órgãos:"), m_separation);
    m_vessels = new QCheckBox(QStringLiteral("Incluir vasos e lesões internas"));
    m_vessels->setChecked(true);
    form->addRow(m_vessels);
    auto* lim = new QHBoxLayout;
    auto* top = new QPushButton(QStringLiteral("Topo = imagem atual"));
    auto* bottom = new QPushButton(QStringLiteral("Base = imagem atual"));
    auto* clearLim = new QPushButton(QStringLiteral("Sem limites"));
    lim->addWidget(top);
    lim->addWidget(bottom);
    lim->addWidget(clearLim);
    form->addRow(QStringLiteral("Limites:"), lim);
    m_limits = new QLabel(QStringLiteral("todos os cortes"));
    form->addRow(QString(), m_limits);
    m_compute = new QPushButton(QStringLiteral("Calcular"));
    m_compute->setEnabled(false);
    m_progress = new QProgressBar;
    m_progress->setRange(0, 100);
    m_progress->setVisible(false);
    auto* run = new QHBoxLayout;
    run->addWidget(m_compute);
    m_undoCompute = new QPushButton(QStringLiteral("Desfazer cálculo"));
    m_undoCompute->setObjectName(QStringLiteral("desfazerCalculo"));
    m_undoCompute->setToolTip(QStringLiteral("Volta à segmentação anterior ao último \"Calcular\", com as correções "
                                             "manuais e os parâmetros que ela tinha"));
    m_undoCompute->setEnabled(false);
    run->addWidget(m_undoCompute);
    run->addWidget(m_progress, 1);
    form->addRow(run);
    root->addWidget(segBox);

    // Correção
    auto* fixBox = new QGroupBox(QStringLiteral("Correção manual (cortes originais)"));
    auto* fix = new QVBoxLayout(fixBox);
    auto* modes = new QHBoxLayout;
    m_modes = new QButtonGroup(this);
    const QStringList names = {QStringLiteral("Navegar"), QStringLiteral("Pincel: incluir"),
                               QStringLiteral("Pincel: apagar")};
    for (int i = 0; i < names.size(); ++i) {
        auto* b = new QRadioButton(names[i]);
        m_modes->addButton(b, i == 0 ? int(Mode::Navigate) : i == 1 ? int(Mode::BrushAdd) : int(Mode::BrushErase));
        modes->addWidget(b);
    }
    m_modes->button(int(Mode::Navigate))->setChecked(true);
    fix->addLayout(modes);
    auto* brushRow = new QHBoxLayout;
    brushRow->addWidget(new QLabel(QStringLiteral("Raio do pincel:")));
    m_brush = new QDoubleSpinBox;
    m_brush->setRange(1, 50);
    m_brush->setValue(8);
    m_brush->setSuffix(QStringLiteral(" mm"));
    brushRow->addWidget(m_brush);
    auto makeDepth = [](const QString& name, const QString& tip) {
        auto* s = new QDoubleSpinBox;
        s->setObjectName(name);
        s->setRange(0, 200);
        s->setDecimals(0);
        s->setSingleStep(5);
        s->setSuffix(QStringLiteral(" mm"));
        s->setToolTip(tip);
        return s;
    };
    m_brushAbove = makeDepth(QStringLiteral("pincelAcima"),
                             QStringLiteral("Incluir/apagar também nos cortes acima (cabeça) até esta distância; 0 = só o corte atual"));
    m_brushBelow = makeDepth(QStringLiteral("pincelAbaixo"),
                             QStringLiteral("Incluir/apagar também nos cortes abaixo (pés) até esta distância; 0 = só o corte atual"));
    brushRow->addWidget(new QLabel(QStringLiteral("Cortes acima:")));
    brushRow->addWidget(m_brushAbove);
    brushRow->addWidget(new QLabel(QStringLiteral("abaixo:")));
    brushRow->addWidget(m_brushBelow);
    m_undoButton = new QPushButton(QStringLiteral("Desfazer"));
    m_undoButton->setShortcut(QKeySequence::Undo);
    m_undoButton->setEnabled(false);
    brushRow->addWidget(m_undoButton);
    brushRow->addStretch();
    m_showMask = new QCheckBox(QStringLiteral("Mostrar máscara"));
    m_showMask->setChecked(true);
    brushRow->addWidget(m_showMask);
    fix->addLayout(brushRow);
    auto* keyRow = new QHBoxLayout;
    m_keyMode = new QCheckBox(QStringLiteral("Ajustar só nos cortes-chave a cada"));
    m_keyMode->setToolTip(QStringLiteral("Corrija poucos cortes (ex.: a cada 10 mm); os intermediários são "
                                         "interpolados e o volume também é calculado por Cavalieri"));
    m_keySpacing = new QDoubleSpinBox;
    m_keySpacing->setRange(3, 30);
    m_keySpacing->setDecimals(0);
    m_keySpacing->setValue(10);
    m_keySpacing->setSuffix(QStringLiteral(" mm"));
    auto* prevKey = new QPushButton(QStringLiteral("◀ Anterior"));
    auto* nextKey = new QPushButton(QStringLiteral("Próximo ▶"));
    prevKey->setToolTip(QStringLiteral("Corte-chave anterior no quadro ativo (Page Up)"));
    nextKey->setToolTip(QStringLiteral("Próximo corte-chave no quadro ativo (Page Down)"));
    prevKey->setShortcut(QKeySequence(Qt::Key_PageUp));
    nextKey->setShortcut(QKeySequence(Qt::Key_PageDown));
    keyRow->addWidget(m_keyMode);
    keyRow->addWidget(m_keySpacing);
    keyRow->addWidget(prevKey);
    keyRow->addWidget(nextKey);
    keyRow->addStretch();
    fix->addLayout(keyRow);
    m_keyInfo = new QLabel;
    m_keyInfo->setStyleSheet(QStringLiteral("color: #aaa"));
    fix->addWidget(m_keyInfo);
    root->addWidget(fixBox);
    connect(m_keyMode, &QCheckBox::toggled, this, [this](bool on) { setKeyMode(on, m_keySpacing->value()); });
    connect(m_keySpacing, &QDoubleSpinBox::valueChanged, this, [this]() {
        if (keyMode())
            refreshKeys();
    });
    connect(prevKey, &QPushButton::clicked, this, [this]() { goToKey(-1); });
    connect(nextKey, &QPushButton::clicked, this, [this]() { goToKey(+1); });

    // Ressecção e paciente
    m_resBox = new QGroupBox(QStringLiteral("Ressecção e fígado remanescente"));
    auto* res = new QFormLayout(m_resBox);
    auto* planeRow = new QHBoxLayout;
    auto* usePlane = new QPushButton(QStringLiteral("Plano pela última linha (Distância)"));
    usePlane->setToolTip(QStringLiteral("Desenhe com a ferramenta Distância a linha de ressecção numa imagem axial: "
                                        "o plano passa pela linha, perpendicular à imagem"));
    auto* noPlane = new QPushButton(QStringLiteral("Sem plano"));
    planeRow->addWidget(usePlane);
    planeRow->addWidget(noPlane);
    res->addRow(planeRow);
    m_remnant = new QComboBox;
    m_remnant->addItems({QStringLiteral("Lado A"), QStringLiteral("Lado B")});
    m_remnant->setEnabled(false);
    res->addRow(QStringLiteral("Remanescente:"), m_remnant);
    auto* body = new QHBoxLayout;
    m_weight = new QDoubleSpinBox;
    m_weight->setRange(0, 400);
    m_weight->setDecimals(1);
    m_weight->setSuffix(QStringLiteral(" kg"));
    m_weight->setSpecialValueText(QStringLiteral("peso?"));
    m_height = new QDoubleSpinBox;
    m_height->setRange(0, 250);
    m_height->setDecimals(0);
    m_height->setSuffix(QStringLiteral(" cm"));
    m_height->setSpecialValueText(QStringLiteral("altura?"));
    body->addWidget(m_weight);
    body->addWidget(m_height);
    res->addRow(QStringLiteral("Paciente:"), body);
    root->addWidget(m_resBox);

    m_results = new QLabel;
    m_results->setObjectName(QStringLiteral("resultados"));
    m_results->setTextFormat(Qt::RichText);
    m_results->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_results->setWordWrap(true);
    m_results->setMinimumHeight(110);
    m_results->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    root->addWidget(m_results, 1);
    m_status = new QLabel;
    m_status->setWordWrap(true);
    m_status->setStyleSheet(QStringLiteral("color: #e0a040"));
    root->addWidget(m_status);
    auto* note = new QLabel(QStringLiteral("Uso auxiliar, sem registro na ANVISA: confira a máscara em todos os cortes "
                                           "antes de usar os valores."));
    note->setWordWrap(true);
    note->setStyleSheet(QStringLiteral("color: #888"));
    root->addWidget(note);
    auto* buttons = new QHBoxLayout;
    auto* copy = new QPushButton(QStringLiteral("Copiar resultados"));
    auto* close = new QPushButton(QStringLiteral("Fechar"));
    buttons->addStretch();
    buttons->addWidget(copy);
    buttons->addWidget(close);
    root->addLayout(buttons);

    m_timer = new QTimer(this);
    m_timer->setInterval(100);
    connect(m_timer, &QTimer::timeout, this, [this]() {
        if (m_progressValue)
            m_progress->setValue(m_progressValue->load());
    });

    connect(m_pick, &QPushButton::toggled, this, [this](bool on) {
        if (on)
            setMode(Mode::PickSeed);
        else if (m_mode == Mode::PickSeed)
            setMode(Mode::Navigate);
    });
    connect(m_modes, &QButtonGroup::idClicked, this, [this](int id) { setMode(Mode(id)); });
    connect(m_compute, &QPushButton::clicked, this, &LiverVolumetryDialog::compute);
    connect(m_undoCompute, &QPushButton::clicked, this, &LiverVolumetryDialog::undoCompute);
    connect(top, &QPushButton::clicked, this, [this]() { setLimit(true); });
    connect(bottom, &QPushButton::clicked, this, [this]() { setLimit(false); });
    connect(clearLim, &QPushButton::clicked, this, [this]() {
        m_limitTop = m_limitBottom = -1;
        updateLimitsText(false);
    });
    connect(m_undoButton, &QPushButton::clicked, this, &LiverVolumetryDialog::undo);
    connect(m_showMask, &QCheckBox::toggled, this, []() { Viewport::updateAll(); });
    connect(usePlane, &QPushButton::clicked, this, [this]() {
        if (!setPlaneFromLastLine())
            m_status->setText(QStringLiteral("Desenhe antes, com a ferramenta Distância, a linha de ressecção numa "
                                             "imagem da série segmentada."));
    });
    connect(noPlane, &QPushButton::clicked, this, &LiverVolumetryDialog::clearPlane);
    connect(m_remnant, &QComboBox::currentIndexChanged, this, [this]() { updateResults(); });
    connect(m_weight, &QDoubleSpinBox::valueChanged, this, [this]() { updateResults(); });
    connect(m_height, &QDoubleSpinBox::valueChanged, this, [this]() { updateResults(); });
    connect(copy, &QPushButton::clicked, this, [this]() { QApplication::clipboard()->setText(reportText()); });
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    connect(m_organBox, &QComboBox::currentIndexChanged, this, [this](int i) { setOrgan(organ::Kind(i)); });
    applyOrganTexts();
    updateResults();
}

LiverVolumetryDialog::~LiverVolumetryDialog()
{
    removeHooks();
}

void LiverVolumetryDialog::installHooks()
{
    Viewport::setPaintHook([this](QPainter& p, const Viewport& v) { paintOverlay(p, v); });
    Viewport::setMouseHook([this](Viewport& v, QMouseEvent* e) { return onMouse(v, e); });
}

void LiverVolumetryDialog::removeHooks()
{
    Viewport::setMouseHook(nullptr);
    Viewport::setPaintHook(nullptr);
}

void LiverVolumetryDialog::showEvent(QShowEvent* e)
{
    installHooks();
    QDialog::showEvent(e);
}

void LiverVolumetryDialog::closeEvent(QCloseEvent* e)
{
    setMode(Mode::Navigate);
    removeHooks();
    QDialog::closeEvent(e);
}

void LiverVolumetryDialog::setMode(Mode m)
{
    m_mode = m;
    {
        const QSignalBlocker b(m_pick);
        m_pick->setChecked(m == Mode::PickSeed);
    }
    if (m != Mode::PickSeed) {
        if (QAbstractButton* b = m_modes->button(int(m)))
            b->setChecked(true);
    }
    const bool brush = m == Mode::BrushAdd || m == Mode::BrushErase;
    for (Viewport* v : Viewport::all())
        v->setCursor(m == Mode::PickSeed ? Qt::PointingHandCursor : brush ? Qt::BlankCursor : Qt::ArrowCursor);
    if (m == Mode::Navigate)
        for (Viewport* v : Viewport::all())
            v->unsetCursor();
    m_status->setText(m == Mode::PickSeed ? QStringLiteral("Clique no parênquima do %1 (evite vasos e lesões).")
                                                .arg(organ::name(m_organ))
                      : brush && !m_seg  ? QStringLiteral("Calcule a segmentação antes de corrigir.")
                                         : QString());
    Viewport::updateAll();
}

bool LiverVolumetryDialog::onMouse(Viewport& v, QMouseEvent* e)
{
    const bool brush = m_mode == Mode::BrushAdd || m_mode == Mode::BrushErase;
    if (brush && e->type() == QEvent::MouseMove) {
        if (m_hover && m_hover != &v)
            m_hover->update();
        m_hover = &v;
        m_hoverPos = e->position();
        v.update();
    }
    if (m_mode == Mode::PickSeed && e->type() == QEvent::MouseButtonPress && e->button() == Qt::LeftButton) {
        Vec3 w;
        if (!v.worldAt(e->position().toPoint(), w) || !v.series()) {
            m_status->setText(QStringLiteral("Esta imagem não tem posição no espaço (use uma TC volumétrica)."));
            return true;
        }
        setMode(Mode::Navigate);
        const SeriesPtr series = v.series();
        m_status->setText(QStringLiteral("Montando o volume..."));
        QPointer<LiverVolumetryDialog> self(this);
        m_provider(series, [self, w](VolumePtr vol) {
            if (!self)
                return;
            if (!vol) {
                self->m_status->setText(QStringLiteral("Não foi possível montar o volume desta série."));
                return;
            }
            self->setSeed(vol, w);
            self->compute();
        });
        return true;
    }
    if (!brush || !m_seg || !(e->buttons() & Qt::LeftButton || e->button() == Qt::LeftButton))
        return false;
    if (e->type() == QEvent::MouseButtonRelease) {
        m_painting = false;
        if (keyMode() && v.currentImage()) {   // refaz os cortes entre esta chave e as vizinhas
            const int ki = keyIndex(m_seg->sliceFor(*v.currentImage()));
            if (ki >= 0) {
                liver::interpolateBetweenKeys(*m_seg, m_keys, ki, ki);
                invalidateOverlay();
            }
        }
        updateResults();
        return true;
    }
    const bool start = e->type() == QEvent::MouseButtonPress;
    if (!start && !m_painting)
        return false;
    m_painting = brushAt(v, e->position(), m_mode == Mode::BrushAdd, start) || m_painting;
    return true;
}

bool LiverVolumetryDialog::brushAt(Viewport& v, const QPointF& screenPos, bool add, bool newStroke)
{
    if (!m_seg || !v.currentImage())
        return false;
    const int k = m_seg->sliceFor(*v.currentImage());
    if (k < 0) {
        m_status->setText(QStringLiteral("O pincel funciona nos cortes originais da série segmentada."));
        return false;
    }
    const int ki = keyIndex(k);
    if (keyMode() && ki < 0) {
        m_status->setText(QStringLiteral("No ajuste por cortes-chave, corrija só os cortes-chave "
                                         "(botões ◀ ▶ ou Page Up / Page Down)."));
        return false;
    }
    // alcance acima/abaixo (no ajuste por cortes-chave só o corte-chave: os outros são interpolados)
    const double above = keyMode() ? 0 : m_brushAbove->value(), below = keyMode() ? 0 : m_brushBelow->value();
    const auto [first, last] = liver::sliceRange(*m_seg, k, above, below);
    const bool ranged = first != k || last != k;
    if (newStroke) {
        pushUndo(ranged ? first : k, ranged ? last : -1);
        m_status->clear();
    } else if (m_undo.empty() || first < m_undo.back().first ||
               last >= m_undo.back().first + int(m_undo.back().masks.size())) {
        pushUndo(ranged ? first : k, ranged ? last : -1);
    }
    const QPointF ip = v.screenToImage(screenPos);
    if (liver::paintRange(*m_seg, k, ip, m_brush->value(), add, above, below) > 0)
        invalidateOverlay();
    if (!m_painting) {   // chamada avulsa (fora de um arraste com o mouse)
        if (ki >= 0 && keyMode())
            liver::interpolateBetweenKeys(*m_seg, m_keys, ki, ki);
        updateResults();
    }
    return true;
}

void LiverVolumetryDialog::pushUndo(int k, int last)
{
    // no ajuste por cortes-chave a edição muda também os cortes interpolados entre as chaves vizinhas
    int a = k, b = std::max(k, last);
    const int ki = keyMode() ? keyIndex(k) : -1;
    if (ki >= 0 && last < 0) {
        a = ki > 0 ? m_keys[ki - 1] : k;
        b = ki + 1 < int(m_keys.size()) ? m_keys[ki + 1] : k;
    }
    Undo u;
    u.first = a;
    for (int i = a; i <= b; ++i)
        u.masks.push_back(m_seg->mask[i]);
    m_undo.push_back(std::move(u));
    if (m_undo.size() > 30)
        m_undo.erase(m_undo.begin());
    m_undoButton->setEnabled(true);
}

void LiverVolumetryDialog::setBrushRadius(double mm)
{
    m_brush->setValue(mm);
}

void LiverVolumetryDialog::setBrushDepth(double aboveMm, double belowMm)
{
    m_brushAbove->setValue(aboveMm);
    m_brushBelow->setValue(belowMm);
}

int LiverVolumetryDialog::keyIndex(int slice) const
{
    for (size_t i = 0; i < m_keys.size(); ++i)
        if (m_keys[i] == slice)
            return int(i);
    return -1;
}

bool LiverVolumetryDialog::keyMode() const
{
    return m_keyMode->isChecked();
}

void LiverVolumetryDialog::setKeyMode(bool on, double spacingMm)
{
    {
        const QSignalBlocker b1(m_keyMode), b2(m_keySpacing);
        m_keyMode->setChecked(on);
        m_keySpacing->setValue(spacingMm);
    }
    // nos cortes-chave o pincel age só na chave (os intermediários são interpolados)
    m_brushAbove->setEnabled(!on);
    m_brushBelow->setEnabled(!on);
    if (on && !m_seg) {
        m_status->setText(QStringLiteral("Calcule a segmentação antes de ajustar por cortes-chave."));
    }
    refreshKeys();
    if (on && !m_keys.empty()) {
        if (m_mode == Mode::Navigate)
            setMode(Mode::BrushErase);
        goToKey(+1);
    }
}

void LiverVolumetryDialog::refreshKeys()
{
    m_keys = keyMode() && m_seg ? liver::keySlices(*m_seg, m_keySpacing->value()) : std::vector<int>{};
    m_keyInfo->setText(m_keys.empty() ? QString()
                                      : QStringLiteral("%1 cortes-chave; os demais (cor apagada) são interpolados")
                                            .arg(m_keys.size()));
    invalidateOverlay();
    updateResults();
}

bool LiverVolumetryDialog::goToKey(int direction)
{
    Viewport* v = m_active ? m_active() : nullptr;
    if (!v || !m_seg || m_keys.empty())
        return false;
    const int k = v->currentImage() ? m_seg->sliceFor(*v->currentImage()) : -1;
    int target = -1;
    if (k < 0) {
        target = m_keys.front();
    } else if (direction > 0) {
        for (int key : m_keys)
            if (key > k) {
                target = key;
                break;
            }
    } else {
        for (int key : m_keys)
            if (key < k)
                target = key;
    }
    if (target < 0)
        return false;
    v->scrollToPosition(m_seg->world(target, m_seg->vol->nx / 2.0, m_seg->vol->ny / 2.0));
    m_keyInfo->setText(QStringLiteral("Corte-chave %1 de %2 · os demais (cor apagada) são interpolados")
                           .arg(keyIndex(target) + 1)
                           .arg(m_keys.size()));
    return true;
}

double LiverVolumetryDialog::cavalieriMl() const
{
    return m_seg && !m_keys.empty() ? liver::cavalieriMl(*m_seg, m_keys, m_keySpacing->value()) : 0;
}

void LiverVolumetryDialog::undo()
{
    if (!m_seg || m_undo.empty())
        return;
    const Undo u = m_undo.back();
    m_undo.pop_back();
    for (size_t i = 0; i < u.masks.size(); ++i)
        if (u.first + int(i) < int(m_seg->mask.size()))
            m_seg->mask[u.first + i] = u.masks[i];
    ++m_seg->version;
    m_undoButton->setEnabled(!m_undo.empty());
    invalidateOverlay();
    updateResults();
}

void LiverVolumetryDialog::invalidateOverlay()
{
    ++m_overlayVersion;
    Viewport::updateAll();
}

void LiverVolumetryDialog::paintOverlay(QPainter& p, const Viewport& v)
{
    const ImagePtr img = v.currentImage();
    if (m_seg && img && m_showMask->isChecked() && !img->isColor) {
        const int version = m_overlayVersion * 100000 + m_seg->version;
        auto it = m_cache.find(img.get());
        if (it == m_cache.end() || it->version != version || it->image != img) {
            if (m_cache.size() > 96)
                m_cache.clear();
            Cached c;
            c.image = img;
            c.version = version;
            auto lab = liver::labelsForImage(*m_seg, *img, m_plane);
            // outros órgãos já segmentados: rótulo 10 + órgão, desenhados mais apagados
            for (const auto& [kind, st] : m_organs) {
                if (!st.seg || st.seg->vol != m_seg->vol)
                    continue;
                const auto other = liver::labelsForImage(*st.seg, *img);
                if (other.size() != lab.size() && !lab.empty())
                    continue;
                if (lab.empty())
                    lab.assign(other.size(), 0);
                for (size_t i = 0; i < other.size(); ++i)
                    if (other[i] && !lab[i])
                        lab[i] = uint8_t(10 + kind);
            }
            if (!lab.empty() && std::find_if(lab.begin(), lab.end(), [](uint8_t l) { return l != 0; }) != lab.end()) {
                const int w = img->width, h = img->height;
                // no ajuste por cortes-chave, os cortes interpolados aparecem mais apagados
                const int sk = m_keys.empty() ? -1 : m_seg->sliceFor(*img);
                const bool faint = sk >= 0 && keyIndex(sk) < 0;
                c.overlay = QImage(w, h, QImage::Format_ARGB32_Premultiplied);
                c.overlay.fill(Qt::transparent);
                for (int y = 0; y < h; ++y) {
                    auto* line = reinterpret_cast<QRgb*>(c.overlay.scanLine(y));
                    for (int x = 0; x < w; ++x) {
                        const uint8_t l = lab[size_t(y) * w + x];
                        if (!l)
                            continue;
                        auto at = [&](int xx, int yy) {
                            return xx < 0 || yy < 0 || xx >= w || yy >= h ? uint8_t(0) : lab[size_t(yy) * w + xx];
                        };
                        const bool edge = at(x - 1, y) != l || at(x + 1, y) != l || at(x, y - 1) != l ||
                                          at(x, y + 1) != l;
                        const bool otherOrgan = l >= 10;
                        const QRgb c0 = otherOrgan          ? organColor(organ::Kind(l - 10))
                                        : !m_plane.valid    ? organColor(m_organ)
                                        : l == 1            ? kSideAColor
                                                            : kSideBColor;
                        const int a = otherOrgan ? (edge ? 150 : 25) : faint ? (edge ? 120 : 30) : (edge ? 235 : 70);
                        line[x] = qPremultiply(qRgba(qRed(c0), qGreen(c0), qBlue(c0), a));
                    }
                }
            }
            it = m_cache.insert(img.get(), c);
        }
        if (!it->overlay.isNull()) {
            p.save();
            p.setRenderHint(QPainter::SmoothPixmapTransform, false);
            p.setTransform(v.imageToScreen());
            p.drawImage(QPointF(0, 0), it->overlay);
            p.restore();
        }
    }
    const bool brush = m_mode == Mode::BrushAdd || m_mode == Mode::BrushErase;
    if (brush && m_hover == &v && img && img->hasSpacing) {
        const QPointF c = v.screenToImage(m_hoverPos);
        const QTransform t = v.imageToScreen();
        const QPointF cs = t.map(c);
        const double rx = QLineF(cs, t.map(c + QPointF(m_brush->value() / img->spacingX, 0))).length();
        const double ry = QLineF(cs, t.map(c + QPointF(0, m_brush->value() / img->spacingY))).length();
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(m_mode == Mode::BrushAdd ? QColor(organColor(m_organ)) : QColor(255, 80, 80), 1.5));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(cs, rx, ry);
        p.drawLine(cs - QPointF(3, 0), cs + QPointF(3, 0));
        p.drawLine(cs - QPointF(0, 3), cs + QPointF(0, 3));
    }
}

void LiverVolumetryDialog::setSeed(const VolumePtr& vol, const Vec3& seed)
{
    if (vol != m_vol) {
        m_organs.clear();
        m_limitTop = m_limitBottom = -1;
        m_limits->setText(QStringLiteral("todos os cortes"));
        m_seg.reset();
        m_undo.clear();
        m_undoButton->setEnabled(false);
        m_computeHistory.clear();
        m_undoCompute->setEnabled(false);
        m_plane = {};
        m_remnant->setEnabled(false);
        if (vol && vol->source && !vol->source->images.empty()) {
            double w = 0, h = 0;
            liver::readBody(vol->source->images.front().filePath, &w, &h);
            if (w > 0)
                m_weight->setValue(w);
            if (h > 0)
                m_height->setValue(h);
        }
    }
    m_vol = vol;
    m_seed = seed;
    m_hasSeed = true;
    double lo, hi;
    if (vol && liver::suggestRange(*vol, seed, &lo, &hi)) {
        m_lo->setValue(int(std::floor(lo)));
        m_hi->setValue(int(std::ceil(hi)));
    }
    if (vol && vol->source) {
        const QString d = vol->source->description.isEmpty() ? QStringLiteral("Série %1").arg(vol->source->seriesNumber)
                                                             : vol->source->description;
        m_series->setText(QStringLiteral("Série: <b>%1</b> (%2 cortes)").arg(d.toHtmlEscaped()).arg(vol->slices.size()));
    }
    m_compute->setEnabled(vol != nullptr);
}

void LiverVolumetryDialog::compute()
{
    if (!m_vol || !m_hasSeed || m_busy)
        return;
    liver::Params p;
    p.seed = m_seed;
    p.lo = m_lo->value();
    p.hi = m_hi->value();
    p.separationMm = m_separation->value();
    p.fillVessels = m_vessels->isChecked();
    if (m_limitTop >= 0 || m_limitBottom >= 0) {
        const int a = m_limitTop >= 0 ? m_limitTop : (m_limitBottom >= 0 ? int(m_vol->slices.size()) - 1 : 0);
        const int b = m_limitBottom >= 0 ? m_limitBottom : 0;
        p.firstSlice = std::min(a, b);
        p.lastSlice = std::max(a, b);
    }
    // estado atual, guardado só se o cálculo der certo
    ComputeState prev{m_seg, m_undo, m_seed, m_limitTop, m_limitBottom, m_lo->value(), m_hi->value(),
                      m_separation->value(), m_vessels->isChecked()};
    if (m_seg) {   // parâmetros com que a segmentação atual foi feita (os campos podem ter mudado depois)
        prev.seed = m_seg->params.seed;
        prev.lo = int(std::lround(m_seg->params.lo));
        prev.hi = int(std::lround(m_seg->params.hi));
        prev.separation = m_seg->params.separationMm;
        prev.vessels = m_seg->params.fillVessels;
    }
    m_busy = true;
    m_compute->setEnabled(false);
    m_undoCompute->setEnabled(false);
    m_progress->setValue(0);
    m_progress->setVisible(true);
    m_progressValue = std::make_shared<std::atomic<int>>(0);
    m_timer->start();
    m_status->setText(QStringLiteral("Segmentando..."));
    using Out = std::pair<liver::SegPtr, QString>;
    auto* watcher = new QFutureWatcher<Out>(this);
    connect(watcher, &QFutureWatcher<Out>::finished, this, [this, watcher, prev]() {
        const Out r = watcher->result();
        watcher->deleteLater();
        m_busy = false;
        m_timer->stop();
        m_progress->setVisible(false);
        m_compute->setEnabled(true);
        m_undoCompute->setEnabled(!m_computeHistory.empty());
        if (!r.first) {
            m_status->setText(r.second);
            emit computed(false, r.second);
            return;
        }
        if (prev.seg) {
            m_computeHistory.push_back(prev);
            if (m_computeHistory.size() > 10)
                m_computeHistory.erase(m_computeHistory.begin());
        }
        m_undoCompute->setEnabled(!m_computeHistory.empty());
        m_seg = r.first;
        m_undo.clear();
        m_undoButton->setEnabled(false);
        updateLimitsText(false);
        m_status->clear();
        refreshKeys();
        invalidateOverlay();
        updateResults();
        emit computed(true, QString());
    });
    const VolumePtr vol = m_vol;
    auto progress = m_progressValue;
    watcher->setFuture(QtConcurrent::run([vol, p, progress]() {
        QString err;
        auto seg = liver::segment(vol, p, &err, progress.get());
        return Out(seg, err);
    }));
}

void LiverVolumetryDialog::setLimit(bool top)
{
    Viewport* v = m_active ? m_active() : nullptr;
    liver::Segmentation probe;
    probe.vol = m_vol;
    const int k = v && v->currentImage() && m_vol ? probe.sliceFor(*v->currentImage()) : -1;
    if (k < 0) {
        m_status->setText(QStringLiteral("Mostre no viewport ativo um corte original da série (marque o ponto antes)."));
        return;
    }
    (top ? m_limitTop : m_limitBottom) = k;
    updateLimitsText(true);
    m_status->clear();
}

void LiverVolumetryDialog::updateLimitsText(bool pending)
{
    if (m_limitTop < 0 && m_limitBottom < 0) {
        m_limits->setText(QStringLiteral("todos os cortes"));
        return;
    }
    auto describe = [](int kk) { return kk < 0 ? QStringLiteral("—") : QStringLiteral("corte %1").arg(kk + 1); };
    m_limits->setText(QStringLiteral("topo: %1 · base: %2%3")
                          .arg(describe(m_limitTop), describe(m_limitBottom),
                               pending ? QStringLiteral(" (recalcule)") : QString()));
}

bool LiverVolumetryDialog::undoCompute()
{
    if (m_busy || m_computeHistory.empty())
        return false;
    ComputeState st = std::move(m_computeHistory.back());
    m_computeHistory.pop_back();
    m_seg = st.seg;
    m_undo = std::move(st.undo);
    m_undoButton->setEnabled(!m_undo.empty());
    m_seed = st.seed;
    m_hasSeed = true;
    m_limitTop = st.limitTop;
    m_limitBottom = st.limitBottom;
    m_lo->setValue(st.lo);
    m_hi->setValue(st.hi);
    m_separation->setValue(st.separation);
    m_vessels->setChecked(st.vessels);
    updateLimitsText(false);
    m_undoCompute->setEnabled(!m_computeHistory.empty());
    m_cache.clear();
    refreshKeys();   // redesenha e atualiza os resultados
    m_status->setText(QStringLiteral("Cálculo desfeito: segmentação anterior restaurada."));
    return true;
}

bool LiverVolumetryDialog::setPlaneFromLastLine()
{
    if (!m_seg)
        return false;
    const QVector<Measurement> all = MeasurementStore::all();
    for (int i = all.size() - 1; i >= 0; --i) {
        const Measurement& m = all[i];
        if (m.type != Tool::Length || m.spatial || m.pts.size() < 2)
            continue;
        ImagePtr img;
        for (Viewport* v : Viewport::all())
            if (v->currentRef() && v->currentRef()->key() == m.imageKey && v->currentImage()) {
                img = v->currentImage();
                break;
            }
        if (!img && m_vol->source)
            for (const ImageRef& r : m_vol->source->images)
                if (r.key() == m.imageKey) {
                    img = ImageCache::instance().get(r);
                    break;
                }
        Vec3 a, b;
        if (!img || !imageToWorld(*img, m.pts[0], &a) || !imageToWorld(*img, m.pts[1], &b))
            continue;
        const Vec3 n = (b - a).cross(img->rowDir.cross(img->colDir)).normalized();
        if (n.length() < 0.5)
            continue;
        setPlane({true, a, n});
        return true;
    }
    return false;
}

void LiverVolumetryDialog::setPlane(const liver::Plane& plane)
{
    m_plane = plane;
    m_plane.normal = plane.normal.normalized();
    const QString a = liver::sideName(m_plane.normal), b = liver::sideName(-m_plane.normal);
    {
        const QSignalBlocker blk(m_remnant);
        const int cur = m_remnant->currentIndex();
        m_remnant->setItemText(0, QStringLiteral("Lado A (%1, laranja)").arg(a));
        m_remnant->setItemText(1, QStringLiteral("Lado B (%1, azul)").arg(b));
        // padrão: hepatectomia direita (remanescente = lado esquerdo do paciente)
        if (!m_remnant->isEnabled())
            m_remnant->setCurrentIndex(b == QStringLiteral("esquerdo") ? 1 : 0);
        else
            m_remnant->setCurrentIndex(cur);
    }
    m_remnant->setEnabled(true);
    m_status->clear();
    invalidateOverlay();
    updateResults();
}

void LiverVolumetryDialog::clearPlane()
{
    m_plane = {};
    m_remnant->setEnabled(false);
    invalidateOverlay();
    updateResults();
}

void LiverVolumetryDialog::setBody(double weightKg, double heightCm)
{
    m_weight->setValue(weightKg);
    m_height->setValue(heightCm);
}

void LiverVolumetryDialog::setRemnantSideA(bool sideA)
{
    m_remnant->setCurrentIndex(sideA ? 0 : 1);
}

double LiverVolumetryDialog::rangeLow() const
{
    return m_lo->value();
}

double LiverVolumetryDialog::rangeHigh() const
{
    return m_hi->value();
}

QString LiverVolumetryDialog::organText(organ::Kind k, const liver::SegPtr& seg, const liver::Plane& plane,
                                        bool current) const
{
    if (!seg)
        return QString();
    if (k != organ::Kind::Liver)
        return organ::reportText(k, *seg);
    QStringList out;
    const double total = seg->volumeMl();
    out << QStringLiteral("Volumetria hepática (TC): volume total %1 mL").arg(num(total));
    if (current && !m_keys.empty())
        out << QStringLiteral("Cavalieri (%1 cortes-chave a cada %2 mm): %3 mL")
                   .arg(m_keys.size())
                   .arg(num(m_keySpacing->value()), num(cavalieriMl()));
    out << QStringLiteral("Densidade média %1 HU; extensão craniocaudal %2 cm")
               .arg(num(seg->meanValue()), num(seg->heightMm() / 10, 1));
    const double bsa = liver::bodySurfaceArea(m_weight->value(), m_height->value());
    const double stlv = liver::standardLiverVolume(bsa);
    if (plane.valid) {
        const auto s = liver::splitByPlane(*seg, plane.point, plane.normal);
        const QString na = liver::sideName(plane.normal), nb = liver::sideName(-plane.normal);
        const double sum = std::max(1e-9, s.volumeA + s.volumeB);
        out << QStringLiteral("Lado %1 do plano: %2 mL (%3%); lado %4: %5 mL (%6%)")
                   .arg(na, num(s.volumeA), num(100 * s.volumeA / sum, 1), nb, num(s.volumeB),
                        num(100 * s.volumeB / sum, 1));
        const bool remA = m_remnant->currentIndex() == 0;
        const double flr = remA ? s.volumeA : s.volumeB;
        QString line = QStringLiteral("Fígado remanescente futuro (lado %1): %2 mL = %3% do volume total")
                           .arg(remA ? na : nb, num(flr), num(100 * flr / sum, 1));
        if (stlv > 0)
            line += QStringLiteral("; %1% do volume hepático padrão").arg(num(100 * flr / stlv, 1));
        out << line;
    }
    if (bsa > 0)
        out << QStringLiteral("Superfície corporal %1 m² (Mosteller); volume hepático padrão %2 mL (Vauthey)")
                   .arg(num(bsa, 2), num(stlv));
    out << QStringLiteral("Faixa %1 a %2 HU; separação %3 mm.")
               .arg(num(seg->params.lo), num(seg->params.hi), num(seg->params.separationMm, 1));
    return out.join('\n');
}

liver::SegPtr LiverVolumetryDialog::segmentationFor(organ::Kind k) const
{
    if (k == m_organ)
        return m_seg;
    const auto it = m_organs.find(int(k));
    return it == m_organs.end() ? nullptr : it->second.seg;
}

QString LiverVolumetryDialog::reportText() const
{
    QStringList blocks;
    for (int i = 0; i < organ::kKindCount; ++i) {
        const auto k = organ::Kind(i);
        const bool current = k == m_organ;
        const auto it = m_organs.find(i);
        const liver::Plane plane = current ? m_plane : it != m_organs.end() ? it->second.plane : liver::Plane{};
        const QString t = organText(k, segmentationFor(k), plane, current);
        if (!t.isEmpty())
            blocks << t;
    }
    const auto r = segmentationFor(organ::Kind::KidneyRight), l = segmentationFor(organ::Kind::KidneyLeft);
    if (r && l)
        blocks << organ::kidneySplitText(r->volumeMl(), l->volumeMl());
    return blocks.join('\n');
}

void LiverVolumetryDialog::storeOrgan(OrganState& st) const
{
    st.seg = m_seg;
    st.undo = m_undo;
    st.history = m_computeHistory;
    st.seed = m_seed;
    st.hasSeed = m_hasSeed;
    st.limitTop = m_limitTop;
    st.limitBottom = m_limitBottom;
    st.lo = m_lo->value();
    st.hi = m_hi->value();
    st.separation = m_separation->value();
    st.vessels = m_vessels->isChecked();
    st.plane = m_plane;
}

void LiverVolumetryDialog::restoreOrgan(const OrganState& st)
{
    m_seg = st.seg;
    m_undo = st.undo;
    m_computeHistory = st.history;
    m_seed = st.seed;
    m_hasSeed = st.hasSeed;
    m_limitTop = st.limitTop;
    m_limitBottom = st.limitBottom;
    m_lo->setValue(st.lo);
    m_hi->setValue(st.hi);
    m_separation->setValue(st.separation);
    m_vessels->setChecked(st.vessels);
    m_plane = st.plane;
}

void LiverVolumetryDialog::setOrgan(organ::Kind k)
{
    if (m_busy) {   // não troca no meio de um cálculo
        const QSignalBlocker b(m_organBox);
        m_organBox->setCurrentIndex(int(m_organ));
        return;
    }
    if (k != m_organ) {
        OrganState old;
        storeOrgan(old);
        m_organs[int(m_organ)] = old;
        m_organ = k;
        auto it = m_organs.find(int(k));
        if (it != m_organs.end()) {
            restoreOrgan(it->second);
            m_organs.erase(it);
        } else {
            OrganState fresh;
            const organ::Defaults d = organ::defaults(k);
            fresh.separation = d.separationMm;
            fresh.vessels = d.fillVessels;
            fresh.lo = m_lo->value();
            fresh.hi = m_hi->value();
            restoreOrgan(fresh);
        }
        // a série segue a mesma: um clique novo no órgão escolhe o ponto
        m_compute->setEnabled(m_vol && m_hasSeed);
    }
    {
        const QSignalBlocker b(m_organBox);
        m_organBox->setCurrentIndex(int(k));
    }
    m_undoButton->setEnabled(!m_undo.empty());
    m_undoCompute->setEnabled(!m_computeHistory.empty());
    m_remnant->setEnabled(m_plane.valid);
    updateLimitsText(false);
    applyOrganTexts();
    m_cache.clear();
    setMode(Mode::Navigate);
    refreshKeys();
    invalidateOverlay();
    updateResults();
}

void LiverVolumetryDialog::applyOrganTexts()
{
    const bool liverOrgan = m_organ == organ::Kind::Liver;
    const bool kidney = m_organ == organ::Kind::KidneyRight || m_organ == organ::Kind::KidneyLeft;
    m_pick->setText(QStringLiteral("Marcar ponto no %1").arg(organ::name(m_organ)));
    m_vessels->setText(kidney ? QStringLiteral("Incluir o seio renal (volume do rim inteiro)")
                              : QStringLiteral("Incluir vasos e lesões internas"));
    m_resBox->setVisible(liverOrgan);
    if (!m_seg && !m_vol)
        m_series->setText(QStringLiteral("Escolha o órgão, clique em \"Marcar ponto no %1\" e depois no parênquima, "
                                         "numa TC com contraste (fase portal).")
                              .arg(organ::name(m_organ)));
}

void LiverVolumetryDialog::updateResults()
{
    const QString all = reportText();
    if (all.isEmpty()) {
        m_results->setText(QStringLiteral("<i>Sem segmentação.</i>"));
        return;
    }
    QStringList lines;
    if (m_seg)
        lines << QStringLiteral("<b>%1: %2 mL</b>")
                     .arg(m_organ == organ::Kind::Liver ? QStringLiteral("Volume hepático total")
                                                        : QStringLiteral("Volume do %1").arg(organ::name(m_organ)),
                          num(m_seg->volumeMl()));
    else
        lines << QStringLiteral("<i>%1 sem segmentação.</i>").arg(organ::title(m_organ));
    for (const QString& l : all.split('\n'))
        lines << l.toHtmlEscaped();
    m_results->setText(lines.join(QStringLiteral("<br>")));
}
