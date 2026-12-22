#include "GuidedMeasureDialog.h"
#include "Viewport.h"
#include "core/Vertebrae.h"
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include <cmath>

using namespace guided;

namespace {

Vec3 imageNormal(const LoadedImage& img)
{
    return img.rowDir.cross(img.colDir).normalized();
}

// Ponto do paciente → pixel da imagem e distância (mm) ao plano dela
QPointF toPixel(const LoadedImage& img, const Vec3& w, double* dist)
{
    const Vec3 d = w - img.position;
    if (dist)
        *dist = d.dot(imageNormal(img));
    return {d.dot(img.rowDir) / img.spacingX, d.dot(img.colDir) / img.spacingY};
}

bool hasGeometry(const LoadedImage* img)
{
    return img && img->hasOrientation && img->hasPosition && img->hasSpacing;
}

// x (LPS) do centro do corte mostrado: referência aproximada da linha média para deduzir o lado
double sideCenterX(const Viewport& v)
{
    const ImagePtr img = v.currentImage();
    if (!hasGeometry(img.get()))
        return 0;
    const Vec3 c = img->position + img->rowDir * (img->width * img->spacingX / 2) + img->colDir * (img->height * img->spacingY / 2);
    return c.x;
}

const QColor kColor(255, 170, 40);

} // namespace

GuidedMeasureDialog::GuidedMeasureDialog(Kind kind, InsertText insert, QWidget* parent)
    : QDialog(parent, Qt::Tool), m_kind(kind), m_insert(std::move(insert))
{
    setObjectName(QStringLiteral("medida_guiada"));
    auto* lay = new QVBoxLayout(this);
    m_title = new QLabel(this);
    QFont f = m_title->font();
    f.setBold(true);
    m_title->setFont(f);
    lay->addWidget(m_title);
    m_prompt = new QLabel(this);
    m_prompt->setWordWrap(true);
    m_prompt->setMinimumHeight(48);
    m_prompt->setStyleSheet(QStringLiteral("QLabel { background: #3a2c10; color: #ffd27f; padding: 6px; border-radius: 4px; }"));
    lay->addWidget(m_prompt);
    m_steps = new QListWidget(this);
    m_steps->setMaximumHeight(110);
    m_steps->setSelectionMode(QAbstractItemView::NoSelection);
    lay->addWidget(m_steps);

    auto* form = new QFormLayout;
    m_side = new QComboBox(this);
    m_side->addItems({QStringLiteral("Automático"), QStringLiteral("Direita"), QStringLiteral("Esquerda")});
    form->addRow(QStringLiteral("Lado:"), m_side);
    m_sideRow = qobject_cast<QLabel*>(form->labelForField(m_side));
    m_level = new QComboBox(this);
    m_level->setObjectName(QStringLiteral("nivelVertebral"));
    m_level->addItem(QStringLiteral("Automático (contador de vértebras)"));
    m_level->addItems(vertebra::sequence());
    m_level->setToolTip(QStringLiteral("Vértebra citada na frase. No automático, usa o rótulo do contador de vértebras (Shift+V) mais próximo"));
    form->addRow(QStringLiteral("Vértebra:"), m_level);
    m_levelRow = qobject_cast<QLabel*>(form->labelForField(m_level));
    auto* ribRow = new QWidget(this);
    auto* rl = new QHBoxLayout(ribRow);
    rl->setContentsMargins(0, 0, 0, 0);
    m_ribStart = new QSpinBox(ribRow);
    m_ribStart->setRange(1, 13);
    m_ribStart->setValue(1);
    m_ribDir = new QComboBox(ribRow);
    m_ribDir->addItems({QStringLiteral("descendo (1 → 12)"), QStringLiteral("subindo (12 → 1)")});
    rl->addWidget(m_ribStart);
    rl->addWidget(m_ribDir, 1);
    form->addRow(QStringLiteral("Primeiro arco:"), ribRow);
    m_ribRow = qobject_cast<QLabel*>(form->labelForField(ribRow));
    lay->addLayout(form);
    connect(m_side, &QComboBox::currentIndexChanged, this, [this]() { refresh(); });
    connect(m_level, &QComboBox::currentIndexChanged, this, [this]() { refresh(); });
    connect(m_ribStart, &QSpinBox::valueChanged, this, [this]() { refresh(); });
    connect(m_ribDir, &QComboBox::currentIndexChanged, this, [this]() { refresh(); });

    m_text = new QPlainTextEdit(this);
    m_text->setReadOnly(true);
    m_text->setMaximumHeight(90);
    m_text->setPlaceholderText(QStringLiteral("A frase aparece aqui ao completar os passos."));
    lay->addWidget(m_text);
    m_details = new QLabel(this);
    m_details->setWordWrap(true);
    m_details->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_details->setStyleSheet(QStringLiteral("color: #aaa;"));
    lay->addWidget(m_details);

    auto* row = new QHBoxLayout;
    auto* bUndo = new QPushButton(QStringLiteral("Desfazer"), this);
    m_skip = new QPushButton(QStringLiteral("Pular passo"), this);
    auto* bRestart = new QPushButton(QStringLiteral("Recomeçar"), this);
    row->addWidget(bUndo);
    row->addWidget(m_skip);
    row->addWidget(bRestart);
    lay->addLayout(row);
    auto* row2 = new QHBoxLayout;
    auto* bCopy = new QPushButton(QStringLiteral("Copiar frase"), this);
    bCopy->setObjectName(QStringLiteral("copiar"));
    auto* bInsert = new QPushButton(QStringLiteral("Inserir no laudo"), this);
    auto* bClose = new QPushButton(QStringLiteral("Fechar"), this);
    row2->addWidget(bCopy);
    row2->addWidget(bInsert);
    row2->addStretch();
    row2->addWidget(bClose);
    lay->addLayout(row2);
    auto* hint = new QLabel(QStringLiteral("Botão esquerdo marca; direito/meio/roda seguem normais; Shift + clique usa a ferramenta "
                                           "normal. Mude de corte ou de série entre os passos à vontade."),
                            this);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color: #888; font-size: 11px;"));
    lay->addWidget(hint);

    connect(bUndo, &QPushButton::clicked, this, &GuidedMeasureDialog::undo);
    connect(m_skip, &QPushButton::clicked, this, &GuidedMeasureDialog::skip);
    connect(bRestart, &QPushButton::clicked, this, &GuidedMeasureDialog::restart);
    connect(bCopy, &QPushButton::clicked, this, [this]() {
        const QString t = resultText();
        if (!t.isEmpty())
            QApplication::clipboard()->setText(t);
    });
    connect(bInsert, &QPushButton::clicked, this, [this]() {
        const QString t = resultText();
        if (!t.isEmpty() && m_insert)
            m_insert(t);
    });
    connect(bClose, &QPushButton::clicked, this, &QDialog::close);
    resize(420, 480);
    setKind(kind);
}

GuidedMeasureDialog::~GuidedMeasureDialog()
{
    removeHooks();
}

void GuidedMeasureDialog::setKind(Kind k)
{
    m_kind = k;
    m_marks.clear();
    m_drafting = false;
    setWindowTitle(QStringLiteral("Medida guiada: ") + title(k));
    m_title->setText(title(k));
    const bool ribs = isCounter(k);
    m_ribStart->parentWidget()->setVisible(ribs);
    if (m_ribRow)
        m_ribRow->setVisible(ribs);
    m_skip->setVisible(!ribs);
    m_side->setVisible(usesSide(k));
    if (m_sideRow)
        m_sideRow->setVisible(usesSide(k));
    m_level->setVisible(k == Kind::VertebralHeight);
    if (m_levelRow)
        m_levelRow->setVisible(k == Kind::VertebralHeight);
    m_level->setCurrentIndex(0);
    refresh();
    repaintViewports();
}

void GuidedMeasureDialog::setSide(Side s)
{
    m_side->setCurrentIndex(int(s));
}

void GuidedMeasureDialog::setRibStart(int n)
{
    m_ribStart->setValue(n);
}

void GuidedMeasureDialog::setLevel(const QString& level)
{
    m_level->setCurrentIndex(std::max(0, m_level->findText(level)));
}

Options GuidedMeasureDialog::options() const
{
    Options o;
    o.side = Side(m_side->currentIndex());
    o.ribStart = m_ribStart->value();
    o.ribDirection = m_ribDir->currentIndex() == 0 ? 1 : -1;
    if (m_kind == Kind::VertebralHeight) {
        if (m_level->currentIndex() > 0)
            o.level = m_level->currentText();
        else if (!m_marks.isEmpty() && m_marks[0].done)
            o.level = vertebra::levelAt(vertebra::forStudy(m_studyUid), (m_marks[0].a.world + m_marks[0].b.world) * 0.5);
    }
    if (m_kind == Kind::RenalStone && !m_marks.isEmpty() && m_marks[0].done) {
        // lado pela posição do cálculo em relação ao centro do corte (LPS: x positivo = esquerda do paciente)
        const Mark& s = m_marks[0];
        o.hasSideGuess = true;
        o.sideGuessRight = (s.a.world.x + s.b.world.x) / 2 < m_stoneCenterX;
    }
    return o;
}

Result GuidedMeasureDialog::result() const
{
    return compute(m_kind, m_marks, options());
}

void GuidedMeasureDialog::undo()
{
    m_drafting = false;
    if (!m_marks.isEmpty())
        m_marks.removeLast();
    refresh();
    repaintViewports();
}

void GuidedMeasureDialog::skip()
{
    if (isCounter(m_kind))
        return;
    const QVector<Step> st = steps(m_kind);
    const int i = currentStep(m_kind, m_marks);
    if (i >= st.size() || !st[i].optional)
        return;
    while (m_marks.size() <= i)
        m_marks.append(Mark{});
    m_marks[i].skipped = true;
    refresh();
}

void GuidedMeasureDialog::restart()
{
    m_level->setCurrentIndex(0);   // a próxima vértebra é outra
    m_marks.clear();
    m_drafting = false;
    refresh();
    repaintViewports();
}

void GuidedMeasureDialog::refresh()
{
    const QVector<Step> st = steps(m_kind);
    m_steps->clear();
    const int cur = currentStep(m_kind, m_marks);
    if (isCounter(m_kind)) {
        for (const Mark& m : m_marks)
            m_steps->addItem(QStringLiteral("✓ %1").arg(m.label));
        m_steps->scrollToBottom();
        m_prompt->setText(st[0].prompt);
    } else {
        for (int i = 0; i < st.size(); ++i) {
            const bool ok = i < m_marks.size() && m_marks[i].done;
            const bool sk = i < m_marks.size() && m_marks[i].skipped;
            QString line = QStringLiteral("%1 %2. %3").arg(ok ? QStringLiteral("✓") : sk ? QStringLiteral("–") : i == cur ? QStringLiteral("▶") : QStringLiteral("  "))
                               .arg(i + 1)
                               .arg(st[i].tag);
            if (ok && st[i].type == StepType::Line)
                line += QStringLiteral(" — %1 mm").arg(QLocale(QLocale::Portuguese, QLocale::Brazil).toString(m_marks[i].lengthMm(), 'f', 1));
            if (st[i].optional)
                line += QStringLiteral(" (opcional)");
            m_steps->addItem(line);
        }
        m_prompt->setText(cur < st.size() ? st[cur].prompt : QStringLiteral("Pronto. Copie a frase ou insira no laudo; "
                                                                             "Desfazer refaz o último passo."));
        m_skip->setEnabled(cur < st.size() && st[cur].optional);
    }
    const Result r = result();
    m_text->setPlainText(r.text);
    m_details->setText(r.details.join(QLatin1Char('\n')));
    // a janela cresce para os detalhes não ficarem cortados
    layout()->activate();
    const int need = layout()->hasHeightForWidth() ? layout()->totalHeightForWidth(width()) : layout()->totalSizeHint().height();
    if (need > height())
        resize(width(), need);
}

void GuidedMeasureDialog::repaintViewports()
{
    Viewport::updateAll();
}

void GuidedMeasureDialog::installHooks()
{
    Viewport::setPaintHook([this](QPainter& p, const Viewport& v) { paintOverlay(p, v); });
    Viewport::setMouseHook([this](Viewport& v, QMouseEvent* e) { return onMouse(v, e); });
    m_hooked = true;
}

void GuidedMeasureDialog::removeHooks()
{
    if (!m_hooked)
        return;
    Viewport::setMouseHook(nullptr);
    Viewport::setPaintHook(nullptr);
    m_hooked = false;
}

void GuidedMeasureDialog::showEvent(QShowEvent* e)
{
    installHooks();
    repaintViewports();
    QDialog::showEvent(e);
}

void GuidedMeasureDialog::closeEvent(QCloseEvent* e)
{
    removeHooks();
    repaintViewports();
    QDialog::closeEvent(e);
}

bool GuidedMeasureDialog::makePoint(Viewport& v, const QPointF& screen, Point* out) const
{
    const ImagePtr img = v.currentImage();
    if (!hasGeometry(img.get()))
        return false;
    const QPointF ip = v.screenToImage(screen);
    out->pixel = ip;
    out->world = img->position + img->rowDir * (ip.x() * img->spacingX) + img->colDir * (ip.y() * img->spacingY);
    out->normal = imageNormal(*img);
    out->imageKey = v.currentImageKey();
    return true;
}

void GuidedMeasureDialog::commit(Mark m, Viewport& v)
{
    m.done = true;
    if (isCounter(m_kind)) {
        const Options o = options();
        bool right;
        if (o.side == Side::Auto)
            right = m.a.world.x < sideCenterX(v);
        else
            right = o.side == Side::Right;
        int count = 0;
        for (const Mark& x : m_marks)
            if (x.label.startsWith(right ? QLatin1Char('D') : QLatin1Char('E')))
                ++count;
        m.label = ribLabel(right, std::max(1, o.ribStart + o.ribDirection * count));
        m_marks.append(m);
    } else {
        const int i = currentStep(m_kind, m_marks);
        if (i >= steps(m_kind).size())
            return;
        if (m_kind == Kind::RenalStone && i == 0) {
            const ImagePtr img = v.currentImage();
            const bool ct = v.series() && v.series()->modality == QLatin1String("CT");
            double mean, max;
            if (img && ct && circleDensity(*img, m.a.pixel, m.b.pixel, &mean, &max)) {
                m.hasDensity = true;
                m.huMean = mean;
                m.huMax = max;
            }
            m_stoneCenterX = sideCenterX(v);
        }
        if (i == 0)
            m_studyUid = v.study() ? v.study()->studyUid : QString();
        while (m_marks.size() <= i)
            m_marks.append(Mark{});
        m_marks[i] = m;
    }
    refresh();
    repaintViewports();
}

bool GuidedMeasureDialog::addPoint(Viewport& v, const QPointF& screen)
{
    Mark m;
    if (!makePoint(v, screen, &m.a))
        return false;
    m.b = m.a;
    commit(m, v);
    return true;
}

bool GuidedMeasureDialog::addLine(Viewport& v, const QPointF& a, const QPointF& b)
{
    Mark m;
    if (!makePoint(v, a, &m.a) || !makePoint(v, b, &m.b))
        return false;
    commit(m, v);
    return true;
}

bool GuidedMeasureDialog::onMouse(Viewport& v, QMouseEvent* e)
{
    if (m_drafting) {   // linha em desenho: move e solta
        if (m_draftView != &v)
            return false;
        if (e->type() == QEvent::MouseMove) {
            makePoint(v, e->position(), &m_draftB);
            v.update();
            return true;
        }
        if (e->type() == QEvent::MouseButtonRelease && e->button() == Qt::LeftButton) {
            m_drafting = false;
            makePoint(v, e->position(), &m_draftB);
            if (QLineF(m_draftScreenA, e->position()).length() > 3) {
                Mark m;
                m.a = m_draftA;
                m.b = m_draftB;
                commit(m, v);
            }
            v.update();
            return true;
        }
        return true;
    }
    if (e->type() != QEvent::MouseButtonPress || e->button() != Qt::LeftButton || (e->modifiers() & Qt::ShiftModifier))
        return false;
    const QVector<Step> st = steps(m_kind);
    const int i = currentStep(m_kind, m_marks);
    if (i >= st.size())
        return false;   // terminou: as ferramentas normais voltam ao botão esquerdo
    if (st[i].type == StepType::Point)
        return addPoint(v, e->position());
    if (!makePoint(v, e->position(), &m_draftA))
        return false;
    m_draftB = m_draftA;
    m_draftScreenA = e->position();
    m_draftView = &v;
    m_drafting = true;
    return true;
}

void GuidedMeasureDialog::paintOverlay(QPainter& p, const Viewport& v)
{
    const ImagePtr img = v.currentImage();
    if (!hasGeometry(img.get()))
        return;
    const QTransform t = v.imageToScreen();
    const double tol = std::max(1.5, img->sliceThickness / 2);
    const QString key = v.currentImageKey();
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QFont f = p.font();
    f.setBold(true);
    p.setFont(f);
    const QVector<Step> st = steps(m_kind);

    auto screenOf = [&](const Point& pt, bool* near) {
        double d = 0;
        const QPointF ip = pt.imageKey == key ? pt.pixel : toPixel(*img, pt.world, &d);
        *near = pt.imageKey == key || std::abs(d) <= tol;
        return t.map(ip);
    };
    auto drawMark = [&](const Mark& m, const QString& tag, bool line) {
        bool nearA, nearB;
        const QPointF a = screenOf(m.a, &nearA), b = screenOf(m.b, &nearB);
        const bool near = nearA && (!line || nearB);
        QColor c = kColor;
        if (!near)
            c.setAlpha(110);
        QPen pen(c, near ? 2 : 1.5, near ? Qt::SolidLine : Qt::DashLine);
        p.setPen(pen);
        if (line) {
            p.drawLine(a, b);
            for (const QPointF& q : {a, b})
                p.drawLine(q - QPointF(0, 4), q + QPointF(0, 4)), p.drawLine(q - QPointF(4, 0), q + QPointF(4, 0));
        } else {
            p.setBrush(near ? c : Qt::NoBrush);
            p.drawEllipse(a, 4, 4);
            p.setBrush(Qt::NoBrush);
        }
        if (tag.isEmpty())
            return;
        const QPointF at = (line ? (a + b) / 2 : a) + QPointF(8, -8);
        p.setPen(QColor(0, 0, 0, near ? 200 : 90));
        p.drawText(at + QPointF(1, 1), tag);
        p.setPen(c);
        p.drawText(at, tag);
    };
    const double percent = m_kind == Kind::VertebralHeight ? result().percent : -1;
    for (int i = 0; i < m_marks.size(); ++i) {
        const Mark& m = m_marks[i];
        if (!m.done)
            continue;
        if (isCounter(m_kind)) {
            drawMark(m, m.label, false);
        } else if (i < st.size()) {
            QString tag = st[i].tag;
            if (st[i].type == StepType::Line)
                tag += QStringLiteral(" %1 mm").arg(QLocale(QLocale::Portuguese, QLocale::Brazil).toString(m.lengthMm(), 'f', 1));
            if (i == 0 && percent >= 0)
                tag += QStringLiteral(" (−%1%)").arg(qRound(percent));
            drawMark(m, tag, st[i].type == StepType::Line);
        }
    }
    if (m_drafting && m_draftView == &v) {
        Mark d;
        d.a = m_draftA;
        d.b = m_draftB;
        drawMark(d, QStringLiteral("%1 mm").arg(QLocale(QLocale::Portuguese, QLocale::Brazil).toString(d.lengthMm(), 'f', 1)), true);
    }
    p.restore();
}
