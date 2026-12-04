#include "KeyImages.h"

#include <QApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>
#include <cmath>

KeyImageStore& KeyImageStore::instance()
{
    static KeyImageStore s;
    return s;
}

quint64 KeyImageStore::add(KeyImage k)
{
    k.seq = ++m_seq;
    m_items.push_back(std::move(k));
    emit changed();
    return m_seq;
}

void KeyImageStore::remove(quint64 seq)
{
    for (int i = 0; i < m_items.size(); ++i)
        if (m_items[i].seq == seq) {
            m_items.removeAt(i);
            emit changed();
            return;
        }
}

void KeyImageStore::clear()
{
    if (m_items.isEmpty())
        return;
    m_items.clear();
    emit changed();
}

const KeyImage* KeyImageStore::find(quint64 seq) const
{
    for (const KeyImage& k : m_items)
        if (k.seq == seq)
            return &k;
    return nullptr;
}

QImage KeyImageStore::compose(const QVector<KeyImage>& items, int columns)
{
    if (items.isEmpty())
        return {};
    if (items.size() == 1)
        return items.first().image;
    const int n = items.size();
    const int cols = columns > 0 ? columns : int(std::ceil(std::sqrt(double(n))));
    const int rows = (n + cols - 1) / cols;
    // células do tamanho da maior imagem (limitado), imagens centralizadas e proporcionais
    int cw = 0, ch = 0;
    for (const KeyImage& k : items) {
        cw = std::max(cw, k.image.width());
        ch = std::max(ch, k.image.height());
    }
    cw = std::min(cw, 900);
    ch = std::min(ch, 900);
    const int caption = 22, gap = 4;
    QImage out((cw + gap) * cols + gap, (ch + caption + gap) * rows + gap, QImage::Format_RGB32);
    out.fill(Qt::black);
    QPainter p(&out);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    QFont f = p.font();
    f.setPixelSize(13);
    p.setFont(f);
    for (int i = 0; i < n; ++i) {
        const int r = i / cols, c = i % cols;
        const QRect cell(gap + c * (cw + gap), gap + r * (ch + caption + gap), cw, ch);
        const QImage img = items[i].image.scaled(cell.size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
        p.drawImage(cell.x() + (cw - img.width()) / 2, cell.y() + (ch - img.height()) / 2, img);
        p.setPen(QColor(230, 230, 230));
        p.drawText(QRect(cell.x(), cell.bottom() + 1, cw, caption), Qt::AlignCenter,
                   QStringLiteral("%1. %2").arg(i + 1).arg(items[i].context));
    }
    return out;
}

QMimeData* KeyImageList::mimeData(const QList<QListWidgetItem*>& items) const
{
    QVector<KeyImage> chosen;
    for (QListWidgetItem* it : items)
        if (const KeyImage* k = KeyImageStore::instance().find(it->data(Qt::UserRole).toULongLong()))
            chosen << *k;
    auto* mime = new QMimeData;
    mime->setImageData(KeyImageStore::compose(chosen));
    return mime;
}

KeyImagePanel::KeyImagePanel(QWidget* parent) : QWidget(parent)
{
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(4, 0, 4, 4);
    m_count = new QLabel;
    lay->addWidget(m_count);
    m_list = new KeyImageList;
    m_list->setObjectName(QStringLiteral("listaImagensChave"));
    m_list->setViewMode(QListView::IconMode);
    m_list->setIconSize(QSize(96, 96));
    m_list->setGridSize(QSize(112, 128));
    m_list->setResizeMode(QListView::Adjust);
    m_list->setMovement(QListView::Static);
    m_list->setWordWrap(true);
    m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_list->setDragEnabled(true);
    m_list->setDragDropMode(QAbstractItemView::DragOnly);
    m_list->setToolTip(QStringLiteral("Duplo clique: ir para a imagem. Ctrl+C ou \"Copiar\": copia (várias "
                                      "selecionadas viram uma grade). Arraste para fora para colar em outro programa."));
    lay->addWidget(m_list, 1);
    auto* row = new QHBoxLayout;
    auto* copy = new QPushButton(QStringLiteral("Copiar"));
    copy->setObjectName(QStringLiteral("copiarImagensChave"));
    auto* save = new QPushButton(QStringLiteral("Salvar..."));
    auto* del = new QPushButton(QStringLiteral("Apagar"));
    row->addWidget(copy);
    row->addWidget(save);
    row->addWidget(del);
    lay->addLayout(row);

    connect(copy, &QPushButton::clicked, this, &KeyImagePanel::copySelected);
    connect(save, &QPushButton::clicked, this, [this]() {
        const QVector<KeyImage> items = selected();
        if (items.isEmpty())
            return;
        QSettings s;
        const QString file = QFileDialog::getSaveFileName(this, QStringLiteral("Salvar imagens-chave"),
                                                          s.value(QStringLiteral("lastKeyExport")).toString(),
                                                          QStringLiteral("PNG (*.png);;JPEG (*.jpg)"));
        if (file.isEmpty())
            return;
        s.setValue(QStringLiteral("lastKeyExport"), file);
        if (!KeyImageStore::compose(items).save(file))
            QMessageBox::warning(this, QStringLiteral("Imagens-chave"), QStringLiteral("Falha ao salvar %1").arg(file));
    });
    connect(del, &QPushButton::clicked, this, [this]() {
        QList<quint64> victims;
        for (QListWidgetItem* it : m_list->selectedItems())
            victims << it->data(Qt::UserRole).toULongLong();
        for (quint64 s : victims)
            KeyImageStore::instance().remove(s);
    });
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* it) {
        if (const KeyImage* k = KeyImageStore::instance().find(it->data(Qt::UserRole).toULongLong()))
            if (!k->imageKey.isEmpty())
                emit imageActivated(k->imageKey);
    });
    connect(&KeyImageStore::instance(), &KeyImageStore::changed, this, &KeyImagePanel::refresh);
    refresh();
}

void KeyImagePanel::refresh()
{
    m_list->clear();
    const auto& all = KeyImageStore::instance().all();
    for (int i = 0; i < all.size(); ++i) {
        const KeyImage& k = all[i];
        auto* it = new QListWidgetItem(QIcon(QPixmap::fromImage(k.image.scaled(96, 96, Qt::KeepAspectRatio,
                                                                                Qt::SmoothTransformation))),
                                       QStringLiteral("%1. %2").arg(i + 1).arg(k.context.section(QStringLiteral(" ("), 0, 0)),
                                       m_list);
        it->setToolTip(k.context + (k.studyInfo.isEmpty() ? QString() : QLatin1Char('\n') + k.studyInfo));
        it->setData(Qt::UserRole, QVariant::fromValue<qulonglong>(k.seq));
    }
    m_count->setText(all.isEmpty() ? QStringLiteral("Nenhuma imagem-chave (Ctrl+K marca a imagem do quadro ativo)")
                                   : QStringLiteral("%1 imagem(ns)-chave").arg(all.size()));
    if (!all.isEmpty())
        m_list->scrollToBottom();
}

QVector<KeyImage> KeyImagePanel::selected() const
{
    QVector<KeyImage> out;
    for (int i = 0; i < m_list->count(); ++i) {
        QListWidgetItem* it = m_list->item(i);
        if (!it->isSelected())
            continue;
        if (const KeyImage* k = KeyImageStore::instance().find(it->data(Qt::UserRole).toULongLong()))
            out << *k;
    }
    return out.isEmpty() ? KeyImageStore::instance().all() : out;
}

void KeyImagePanel::copySelected()
{
    const QImage img = KeyImageStore::compose(selected());
    if (!img.isNull())
        QApplication::clipboard()->setImage(img);
}

void KeyImagePanel::keyPressEvent(QKeyEvent* e)
{
    if (e->matches(QKeySequence::Copy)) {
        copySelected();
        return;
    }
    if (e->key() == Qt::Key_Delete) {
        for (QListWidgetItem* it : m_list->selectedItems())
            KeyImageStore::instance().remove(it->data(Qt::UserRole).toULongLong());
        return;
    }
    QWidget::keyPressEvent(e);
}
