#include "TagDialog.h"
#include "core/DicomUtils.h"

#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <functional>

TagDialog::TagDialog(const QString& filePath, QWidget* parent) : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Tags DICOM"));
    resize(900, 700);
    auto* lay = new QVBoxLayout(this);
    auto* path = new QLabel(filePath);
    path->setTextInteractionFlags(Qt::TextSelectableByMouse);
    lay->addWidget(path);
    m_filter = new QLineEdit;
    m_filter->setPlaceholderText(QStringLiteral("Filtrar (nome, tag ou valor)..."));
    m_filter->setClearButtonEnabled(true);
    lay->addWidget(m_filter);
    m_tree = new QTreeWidget;
    m_tree->setHeaderLabels({QStringLiteral("Tag"), QStringLiteral("Nome"), QStringLiteral("VR"), QStringLiteral("Valor")});
    m_tree->setAlternatingRowColors(true);
    m_tree->setUniformRowHeights(true);
    lay->addWidget(m_tree);

    DcmFileFormat ff;
    if (ff.loadFile(dicomutil::toOFFilename(filePath), EXS_Unknown, EGL_noChange, 4096).good()) {
        auto* meta = new QTreeWidgetItem(m_tree, {QStringLiteral("Meta"), QStringLiteral("Cabeçalho do arquivo")});
        addItems(ff.getMetaInfo(), meta, {});
        DcmDataset* ds = ff.getDataset();
        addItems(ds, nullptr, dicomutil::getString(ds, DCM_SpecificCharacterSet));
    } else {
        new QTreeWidgetItem(m_tree, {QString(), QStringLiteral("Falha ao ler o arquivo")});
    }
    m_tree->header()->resizeSection(0, 110);
    m_tree->header()->resizeSection(1, 260);
    m_tree->header()->resizeSection(2, 40);
    connect(m_filter, &QLineEdit::textChanged, this, &TagDialog::applyFilter);
}

void TagDialog::addItems(DcmItem* item, QTreeWidgetItem* parent, const QString& charset)
{
    for (unsigned long i = 0; i < item->card(); ++i) {
        DcmElement* el = item->getElement(i);
        DcmTag tag = el->getTag();
        const QString tagStr = QString::asprintf("(%04X,%04X)", tag.getGTag(), tag.getETag());
        const QString name = QString::fromLatin1(tag.getTagName());
        const QString vr = QString::fromLatin1(DcmVR(el->ident()).getVRName());
        QStringList cols{tagStr, name, vr, QString()};
        auto* it = parent ? new QTreeWidgetItem(parent, cols) : new QTreeWidgetItem(m_tree, cols);

        if (el->ident() == EVR_SQ) {
            auto* sq = static_cast<DcmSequenceOfItems*>(el);
            it->setText(3, QStringLiteral("%1 item(ns)").arg(sq->card()));
            for (unsigned long j = 0; j < sq->card(); ++j) {
                auto* child = new QTreeWidgetItem(it, {QString(), QStringLiteral("Item %1").arg(j + 1)});
                addItems(sq->getItem(j), child, charset);
            }
        } else if (el->getLength() > 1024) {
            it->setText(3, QStringLiteral("(%1 bytes)").arg(el->getLength()));
        } else {
            OFString v;
            el->getOFStringArray(v);
            it->setText(3, charset.contains(QLatin1String("192")) ? QString::fromUtf8(v.c_str())
                                                                   : QString::fromLatin1(v.c_str()));
        }
    }
}

void TagDialog::applyFilter(const QString& text)
{
    std::function<bool(QTreeWidgetItem*)> filter = [&](QTreeWidgetItem* it) {
        bool childMatch = false;
        for (int i = 0; i < it->childCount(); ++i)
            childMatch |= filter(it->child(i));
        bool match = text.isEmpty();
        for (int c = 0; c < 4 && !match; ++c)
            match = it->text(c).contains(text, Qt::CaseInsensitive);
        it->setHidden(!(match || childMatch));
        if (!text.isEmpty() && childMatch)
            it->setExpanded(true);
        return match || childMatch;
    };
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i)
        filter(m_tree->topLevelItem(i));
}
