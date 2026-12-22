#include "SeriesBrowser.h"
#include "core/DicomUtils.h"
#include "core/ImageCache.h"
#include "core/Render.h"
#include "core/SeriesSearch.h"
#include "core/Settings.h"

#include "Icons.h"
#include <QAction>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QVBoxLayout>
#include <QPainter>
#include <QResizeEvent>
#include <QStyledItemDelegate>
#include <QTextLayout>
#include <algorithm>
#include <QMimeData>
#include <QPropertyAnimation>
#include <QScrollBar>
#include <QWheelEvent>
#include <QPixmap>
#include <QPointer>
#include <QtConcurrent/QtConcurrentRun>

static const char* kSeriesMime = "application/x-laudoviewer-series";
static const int kThumb = 160;      // resolução da miniatura gerada
static const int kMaxThumbSide = 150;

static const int kUidRole = Qt::UserRole;            // série
static const int kStudyRole = Qt::UserRole + 2;     // exame (linha do paciente)
static const int kMarkRole = Qt::UserRole + 3;      // 1 = em algum quadro, 2 = no quadro ativo

namespace {
// Item de série: descrição em cima (até 2 linhas) e a imagem de referência embaixo, na largura do painel
class SeriesDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    // Largura útil: a do painel menos o recuo da árvore (o Qt não informa a largura ao pedir a altura)
    int width() const
    {
        auto* view = static_cast<QTreeView*>(parent());
        return std::max(60, view->viewport()->width() - view->indentation());
    }
    int side() const { return std::clamp(width() - 12, 40, kMaxThumbSide); }

    QSize sizeHint(const QStyleOptionViewItem& opt, const QModelIndex& idx) const override
    {
        if (idx.data(Qt::UserRole).toString().isEmpty())
            return QStyledItemDelegate::sizeHint(opt, idx);   // linha do estudo
        const QFontMetrics fm(opt.font);
        const int w = width();
        const QRect text = fm.boundingRect(QRect(0, 0, w - 8, 1000), Qt::TextWordWrap, idx.data(Qt::DisplayRole).toString());
        const int lines = std::min(2, std::max(1, text.height() / std::max(1, fm.lineSpacing())));
        return {w, 4 + lines * fm.lineSpacing() + 3 + side() + 8};
    }

    void paint(QPainter* p, const QStyleOptionViewItem& option, const QModelIndex& idx) const override
    {
        if (idx.data(Qt::UserRole).toString().isEmpty()) {
            QStyledItemDelegate::paint(p, option, idx);
            return;
        }
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, idx);
        p->save();
        if (opt.state & QStyle::State_Selected)
            p->fillRect(opt.rect, opt.palette.highlight());
        else if (opt.state & QStyle::State_MouseOver)
            p->fillRect(opt.rect, opt.palette.alternateBase());
        const QFontMetrics fm(opt.font);
        const int lines = std::min(2, std::max(1, fm.boundingRect(QRect(0, 0, opt.rect.width() - 8, 1000), Qt::TextWordWrap,
                                                                  opt.text).height() / std::max(1, fm.lineSpacing())));
        const QRect textRect(opt.rect.left() + 4, opt.rect.top() + 4, opt.rect.width() - 8, lines * fm.lineSpacing());
        // Duas linhas no máximo; o resto vira reticências
        QString text = opt.text;
        if (lines == 2) {
            QTextLayout layout(text, opt.font);
            layout.beginLayout();
            QTextLine l1 = layout.createLine();
            l1.setLineWidth(textRect.width());
            layout.endLayout();
            const QString first = text.left(l1.textLength());
            const QString rest = fm.elidedText(text.mid(l1.textLength()), Qt::ElideRight, textRect.width());
            text = first.trimmed() + QLatin1Char('\n') + rest;
        } else {
            text = fm.elidedText(text, Qt::ElideRight, textRect.width());
        }
        p->setPen(opt.state & QStyle::State_Selected ? opt.palette.highlightedText().color() : opt.palette.text().color());
        p->drawText(textRect, Qt::AlignHCenter | Qt::AlignTop, text);
        const int s = side();
        const QRect img(opt.rect.left() + (opt.rect.width() - s) / 2, textRect.bottom() + 3, s, s);
        p->fillRect(img, Qt::black);
        if (!opt.icon.isNull())
            opt.icon.paint(p, img, Qt::AlignCenter);
        // Série que está na tela: contorno (laranja no quadro ativo), para não se perder numa lista longa
        const int mark = idx.data(kMarkRole).toInt();
        if (mark > 0) {
            p->setPen(QPen(mark == 2 ? QColor(255, 170, 0) : QColor(90, 160, 230), 3));
            p->setBrush(Qt::NoBrush);
            p->drawRect(img.adjusted(1, 1, -2, -2));
        }
        // Número de imagens da série no canto inferior direito da miniatura
        const int count = idx.data(Qt::UserRole + 1).toInt();
        if (count > 0) {
            QFont bf = opt.font;
            bf.setBold(true);
            bf.setPointSizeF(std::max(7.0, opt.font.pointSizeF() * 0.9));
            p->setFont(bf);
            const QFontMetrics bm(bf);
            const QString label = QString::number(count);
            const QRect badge(img.right() - bm.horizontalAdvance(label) - 9, img.bottom() - bm.height() - 3,
                              bm.horizontalAdvance(label) + 8, bm.height() + 2);
            p->setRenderHint(QPainter::Antialiasing, true);
            p->setPen(Qt::NoPen);
            p->setBrush(QColor(0, 0, 0, 170));
            p->drawRoundedRect(badge, 4, 4);
            p->setPen(QColor(255, 200, 80));
            p->drawText(badge, Qt::AlignCenter, label);
        }
        p->restore();
    }
};
} // namespace

SeriesBrowser::SeriesBrowser(QWidget* parent) : QTreeWidget(parent)
{
    setHeaderHidden(true);
    setIconSize(QSize(kThumb, kThumb));
    setItemDelegate(new SeriesDelegate(this));
    setMouseTracking(true);
    setUniformRowHeights(false);
    // Por pixel: no modo padrão (por item) cada passo da roda pulava três séries inteiras
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    verticalScrollBar()->setSingleStep(30);
    m_scroll = new QPropertyAnimation(verticalScrollBar(), "value", this);
    m_scroll->setDuration(140);
    m_scroll->setEasingCurve(QEasingCurve::OutCubic);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setDragEnabled(true);
    setDragDropMode(QAbstractItemView::DragOnly);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setIndentation(12);
    setWordWrap(true);
    connect(this, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item) {
        const QString uid = item->data(0, Qt::UserRole).toString();
        if (!uid.isEmpty())
            emit seriesActivated(uid);
    });
}

void SeriesBrowser::setStudies(const std::vector<StudyPtr>& studies)
{
    using namespace dicomutil;
    // A lista é refeita quando chegam séries ou se cria uma reconstrução: continua no mesmo ponto, com a mesma seleção
    // e os mesmos exames recolhidos
    m_scroll->stop();
    const int oldValue = verticalScrollBar()->value();
    QString anchor, selected = currentItem() ? currentItem()->data(0, kUidRole).toString() : QString();
    int anchorTop = 0;
    if (oldValue > 0)
        for (QTreeWidgetItem* it = itemAt(2, 0); it; it = itemBelow(it)) {
            anchor = it->data(0, kUidRole).toString();
            anchorTop = visualItemRect(it).top();
            if (!anchor.isEmpty())
                break;
        }
    const QSet<QString> collapsed = m_filter.isEmpty() ? collapsedNow() : m_collapsed;
    m_studies = studies;
    clear();
    m_items.clear();
    std::vector<SeriesPtr> pending;
    for (const StudyPtr& st : studies) {
        auto* sitem = new QTreeWidgetItem(this);
        sitem->setText(0, QStringLiteral("%1\n%2  %3  %4")
                              .arg(appSettings().hidePatientData ? QStringLiteral("Paciente (oculto)")
                                   : st->patientName.isEmpty()   ? QStringLiteral("(sem nome)")
                                                                 : st->patientName,
                                   formatDate(st->studyDate), st->modalities.join(QLatin1Char('/')),
                                   st->studyDescription));
        sitem->setFlags(Qt::ItemIsEnabled);
        sitem->setData(0, kStudyRole, st->studyUid);
        QFont f = sitem->font(0);
        f.setBold(true);
        sitem->setFont(0, f);
        for (const SeriesPtr& s : st->series) {
            auto* it = new QTreeWidgetItem(sitem);
            // Só a descrição da série (Series Description); sem ela, o número da série
            const QString desc = s->description.trimmed();
            it->setText(0, desc.isEmpty() ? QStringLiteral("Série %1").arg(s->seriesNumber) : desc);
            it->setToolTip(0, QStringLiteral("%1\nSérie %2 · %3 · %4 imagem(ns) (número no canto da miniatura)")
                                  .arg(desc.isEmpty() ? QStringLiteral("(sem descrição)") : desc)
                                  .arg(s->seriesNumber)
                                  .arg(s->modality)
                                  .arg(s->images.size()));
            it->setData(0, Qt::UserRole, s->seriesUid);
            it->setData(0, Qt::UserRole + 1, int(s->images.size()));
            it->setData(0, kMarkRole, markOf(s->seriesUid));
            it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
            if (m_icons.contains(s->seriesUid))
                it->setIcon(0, m_icons.value(s->seriesUid));
            else
                pending.push_back(s);
            m_items.insert(s->seriesUid, it);
        }
        sitem->setExpanded(!collapsed.contains(st->studyUid));
    }
    applyFilter();
    if (QTreeWidgetItem* it = m_items.value(selected); it && !it->isHidden())
        setCurrentItem(it);
    if (oldValue > 0) {
        doItemsLayout();
        QTreeWidgetItem* it = m_items.value(anchor);
        verticalScrollBar()->setValue(it ? verticalScrollBar()->value() + visualItemRect(it).top() - anchorTop : oldValue);
    }
    generateThumbnails(pending);
}

QSet<QString> SeriesBrowser::collapsedNow() const
{
    QSet<QString> out;
    for (int i = 0; i < topLevelItemCount(); ++i)
        if (!topLevelItem(i)->isExpanded())
            out.insert(topLevelItem(i)->data(0, kStudyRole).toString());
    return out;
}

void SeriesBrowser::setFilter(const QString& text)
{
    const QString f = text.simplified();
    if (f == m_filter)
        return;
    if (m_filter.isEmpty())
        m_collapsed = collapsedNow();
    m_filter = f;
    m_scroll->stop();
    applyFilter();
    if (!f.isEmpty()) {
        verticalScrollBar()->setValue(0);
        const auto list = visibleSeries();
        setCurrentItem(list.empty() ? nullptr : list.front());   // Enter abre a primeira
        return;
    }
    for (int i = 0; i < topLevelItemCount(); ++i)
        topLevelItem(i)->setExpanded(!m_collapsed.contains(topLevelItem(i)->data(0, kStudyRole).toString()));
    // sem filtro: a lista volta inteira, na série do quadro ativo
    if (QTreeWidgetItem* it = m_items.value(m_activeUid); it && it->parent()->isExpanded()) {
        setCurrentItem(it);
        doItemsLayout();
        scrollToItem(it, QAbstractItemView::PositionAtCenter);
    }
}

void SeriesBrowser::applyFilter()
{
    m_matches = 0;
    for (const StudyPtr& st : m_studies) {
        QTreeWidgetItem* parent = nullptr;
        bool any = false;
        for (const SeriesPtr& s : st->series) {
            QTreeWidgetItem* it = m_items.value(s->seriesUid);
            if (!it)
                continue;
            const bool ok = seriessearch::matches(*st, *s, m_filter, appSettings().hidePatientData);
            it->setHidden(!ok);
            parent = it->parent();
            any = any || ok;
            m_matches += ok;
        }
        if (!parent)
            continue;
        parent->setHidden(!any);
        if (any && !m_filter.isEmpty())
            parent->setExpanded(true);
    }
    emit filterApplied();
}

std::vector<QTreeWidgetItem*> SeriesBrowser::visibleSeries() const
{
    std::vector<QTreeWidgetItem*> out;
    for (int i = 0; i < topLevelItemCount(); ++i)
        if (!topLevelItem(i)->isHidden() && topLevelItem(i)->isExpanded())
            for (int k = 0; k < topLevelItem(i)->childCount(); ++k)
                if (!topLevelItem(i)->child(k)->isHidden())
                    out.push_back(topLevelItem(i)->child(k));
    return out;
}

void SeriesBrowser::moveCurrent(int step)
{
    const auto list = visibleSeries();
    if (list.empty())
        return;
    const auto at = std::find(list.begin(), list.end(), currentItem());
    const int i = at == list.end() ? 0 : std::clamp(int(at - list.begin()) + step, 0, int(list.size()) - 1);
    setCurrentItem(list[size_t(i)]);
    scrollToItem(list[size_t(i)]);
}

void SeriesBrowser::activateCurrent()
{
    const auto list = visibleSeries();
    if (list.empty())
        return;
    const auto at = std::find(list.begin(), list.end(), currentItem());
    emit seriesActivated((at == list.end() ? list.front() : *at)->data(0, kUidRole).toString());
}

SeriesPanel::SeriesPanel(SeriesBrowser* browser, QWidget* parent) : QWidget(parent), m_browser(browser)
{
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(2);
    m_search = new QLineEdit(this);
    m_search->setObjectName(QStringLiteral("pesquisaSeries"));
    m_search->setPlaceholderText(QStringLiteral("Pesquisar..."));
    m_search->setClearButtonEnabled(true);
    m_search->addAction(icons::get(QStringLiteral("search")), QLineEdit::LeadingPosition);
    m_search->setFocusPolicy(Qt::ClickFocus);   // não toma o teclado dos quadros ao abrir a janela
    m_search->setToolTip(QStringLiteral(
        "Filtra as séries (Ctrl+F): descrição, plano, modalidade, número da série, exame, data ou paciente.\n"
        "Várias palavras em qualquer ordem, ex.: \"t2 sag\". ↑ ↓ escolhem, Enter abre no quadro ativo, Esc limpa."));
    m_search->installEventFilter(this);
    lay->addWidget(m_search);
    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("resultadoPesquisa"));
    m_status->setAlignment(Qt::AlignCenter);
    m_status->setWordWrap(true);
    m_status->hide();
    lay->addWidget(m_status);
    lay->addWidget(browser, 1);
    connect(m_search, &QLineEdit::textChanged, m_browser, &SeriesBrowser::setFilter);
    connect(m_browser, &SeriesBrowser::filterApplied, this, &SeriesPanel::updateStatus);
}

void SeriesPanel::updateStatus()
{
    const bool on = !m_browser->filter().isEmpty();
    m_status->setVisible(on);
    if (on)
        m_status->setText(m_browser->matchCount() == 0
                              ? QStringLiteral("Nenhuma série encontrada")
                              : QStringLiteral("%1 de %2 séries").arg(m_browser->matchCount()).arg(m_browser->seriesCount()));
}

void SeriesPanel::focusSearch()
{
    m_search->setFocus(Qt::ShortcutFocusReason);
    m_search->selectAll();
}

bool SeriesPanel::eventFilter(QObject* o, QEvent* e)
{
    if (o != m_search || (e->type() != QEvent::KeyPress && e->type() != QEvent::ShortcutOverride))
        return QWidget::eventFilter(o, e);
    auto* k = static_cast<QKeyEvent*>(e);
    const bool enter = k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter;
    if (!enter && k->key() != Qt::Key_Escape && k->key() != Qt::Key_Up && k->key() != Qt::Key_Down)
        return QWidget::eventFilter(o, e);
    e->accept();   // na pesquisa, estas teclas não disparam os atalhos do programa
    if (e->type() == QEvent::ShortcutOverride)
        return true;
    if (k->key() == Qt::Key_Up || k->key() == Qt::Key_Down) {
        m_browser->moveCurrent(k->key() == Qt::Key_Up ? -1 : 1);
    } else if (enter) {
        if (m_browser->matchCount() > 0) {
            m_browser->activateCurrent();
            emit searchFinished();
        }
    } else if (!m_search->text().isEmpty()) {
        m_search->clear();
    } else {
        emit searchFinished();
    }
    return true;
}

void SeriesBrowser::resizeEvent(QResizeEvent* e)
{
    QTreeWidget::resizeEvent(e);
    scheduleDelayedItemsLayout();   // a altura das séries acompanha a largura do painel
}

int SeriesBrowser::wheelStep() const
{
    // altura de uma série na largura atual do painel (miniatura e descrição) dividida por dois
    const int side = std::clamp(viewport()->width() - indentation() - 12, 40, kMaxThumbSide);
    return std::max(40, (side + 2 * fontMetrics().lineSpacing()) / 2);
}

void SeriesBrowser::wheelEvent(QWheelEvent* e)
{
    QScrollBar* bar = verticalScrollBar();
    if (!e->pixelDelta().isNull() && e->phase() != Qt::NoScrollPhase) {   // touchpad: acompanha o dedo
        m_scroll->stop();
        bar->setValue(bar->value() - e->pixelDelta().y());
        e->accept();
        return;
    }
    if (e->angleDelta().y() == 0) {
        e->ignore();
        return;
    }
    const int from = m_scroll->state() == QAbstractAnimation::Running ? m_scroll->endValue().toInt() : bar->value();
    const double move = -e->angleDelta().y() / 120.0 * wheelStep() + m_wheelRest;
    const int whole = int(move);
    m_wheelRest = move - whole;
    const int target = std::clamp(from + whole, bar->minimum(), bar->maximum());
    m_scroll->stop();
    m_scroll->setStartValue(bar->value());
    m_scroll->setEndValue(target);
    m_scroll->start();
    e->accept();
}

void SeriesBrowser::setShownSeries(const QSet<QString>& shown, const QString& active)
{
    if (shown == m_shown && active == m_activeUid)
        return;
    m_shown = shown;
    m_activeUid = active;
    for (auto it = m_items.cbegin(); it != m_items.cend(); ++it)
        if (it.value()->data(0, kMarkRole).toInt() != markOf(it.key()))
            it.value()->setData(0, kMarkRole, markOf(it.key()));
}

void SeriesBrowser::generateThumbnails(const std::vector<SeriesPtr>& series)
{
    if (series.empty())
        return;
    QPointer<SeriesBrowser> self(this);
    (void)QtConcurrent::run([self, series]() {
        for (const SeriesPtr& s : series) {
            if (!self)
                return;
            if (s->images.empty())
                continue;
            const ImageRef& ref = s->images[s->images.size() / 2];
            // Lê sem guardar no cache para não ocupar memória com séries não abertas
            auto frames = ImageCache::instance().contains(ref.filePath) ? nullptr : ImageLoader::loadFile(ref.filePath);
            ImagePtr img = frames ? (*frames)[std::min<size_t>(ref.frame, frames->size() - 1)]
                                  : ImageCache::instance().get(ref);
            if (!img)
                continue;
            const QImage th = render::thumbnail(*img, kThumb);
            if (self)
                QMetaObject::invokeMethod(self, "onThumbnail", Qt::QueuedConnection,
                                          Q_ARG(QString, s->seriesUid), Q_ARG(QImage, th));
        }
    });
}

void SeriesBrowser::onThumbnail(const QString& uid, const QImage& img)
{
    const QIcon icon(QPixmap::fromImage(img));
    m_icons.insert(uid, icon);
    if (QTreeWidgetItem* it = m_items.value(uid))
        it->setIcon(0, icon);
}

QStringList SeriesBrowser::mimeTypes() const
{
    return {QString::fromLatin1(kSeriesMime)};
}

QMimeData* SeriesBrowser::mimeData(const QList<QTreeWidgetItem*>& items) const
{
    if (items.isEmpty())
        return nullptr;
    const QString uid = items.first()->data(0, Qt::UserRole).toString();
    if (uid.isEmpty())
        return nullptr;
    auto* md = new QMimeData;
    md->setData(kSeriesMime, uid.toUtf8());
    return md;
}
