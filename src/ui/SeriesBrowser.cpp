#include "SeriesBrowser.h"
#include "core/DicomUtils.h"
#include "core/ImageCache.h"
#include "core/Render.h"

#include <QHeaderView>
#include <QMimeData>
#include <QPixmap>
#include <QPointer>
#include <QtConcurrent/QtConcurrentRun>

static const char* kSeriesMime = "application/x-laudoviewer-series";
static const int kThumb = 64;

SeriesBrowser::SeriesBrowser(QWidget* parent) : QTreeWidget(parent)
{
    setHeaderHidden(true);
    setIconSize(QSize(kThumb, kThumb));
    setDragEnabled(true);
    setDragDropMode(QAbstractItemView::DragOnly);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setIndentation(12);
    setWordWrap(true);   // descrições longas em até 3 linhas ao lado da miniatura
    setTextElideMode(Qt::ElideRight);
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
                              .arg(st->patientName.isEmpty() ? QStringLiteral("(sem nome)") : st->patientName,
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
            it->setToolTip(0, QStringLiteral("%1\nSérie %2 · %3 · %4 imagem(ns)")
                                  .arg(desc.isEmpty() ? QStringLiteral("(sem descrição)") : desc)
                                  .arg(s->seriesNumber)
                                  .arg(s->modality)
                                  .arg(s->images.size()));
            it->setData(0, Qt::UserRole, s->seriesUid);
            it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
            it->setSizeHint(0, QSize(0, kThumb + 6));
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
