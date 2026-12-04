#include "SeriesBrowser.h"
#include "core/DicomUtils.h"
#include "core/ImageCache.h"
#include "core/Render.h"
#include "core/Settings.h"

#include <QHeaderView>
#include <QPainter>
#include <QResizeEvent>
#include <QStyledItemDelegate>
#include <QTextLayout>
#include <algorithm>
#include <QMimeData>
#include <QPixmap>
#include <QPointer>
#include <QtConcurrent/QtConcurrentRun>

static const char* kSeriesMime = "application/x-laudoviewer-series";
static const int kThumb = 160;      // resolução da miniatura gerada
static const int kMaxThumbSide = 150;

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
            it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
            if (m_icons.contains(s->seriesUid))
                it->setIcon(0, m_icons.value(s->seriesUid));
            else
                pending.push_back(s);
            m_items.insert(s->seriesUid, it);
        }
        sitem->setExpanded(true);
    }
    generateThumbnails(pending);
}

void SeriesBrowser::resizeEvent(QResizeEvent* e)
{
    QTreeWidget::resizeEvent(e);
    scheduleDelayedItemsLayout();   // a altura das séries acompanha a largura do painel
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
