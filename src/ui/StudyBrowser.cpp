#include "StudyBrowser.h"
#include "core/Anonymizer.h"
#include "core/DicomIndexer.h"
#include "core/DicomUtils.h"
#include "core/MediaExporter.h"
#include "core/Settings.h"

#include <QApplication>
#include <QComboBox>
#include <QDateEdit>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QStorageInfo>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>
#include <memory>

using namespace dicomutil;

namespace {

enum LocalCol { cPatient, cId, cBirth, cDate, cMod, cDesc, cSeries, cImages, cSource, cLocalCount };
enum RemoteCol { rPatient, rId, rBirth, rDate, rMod, rDesc, rSeries, rImages, rAccession, rLocal, rRemoteCount };

// Item que ordena por uma chave própria (datas DD/MM/AAAA e números)
class SortItem : public QTableWidgetItem {
public:
    SortItem(const QString& text, const QVariant& key) : QTableWidgetItem(text) { setData(Qt::UserRole + 1, key); }
    bool operator<(const QTableWidgetItem& o) const override
    {
        const QVariant a = data(Qt::UserRole + 1), b = o.data(Qt::UserRole + 1);
        if (a.userType() == QMetaType::Int && b.userType() == QMetaType::Int)
            return a.toInt() < b.toInt();
        return a.toString() < b.toString();
    }
};

QTableWidget* makeTable(const QStringList& headers)
{
    auto* t = new QTableWidget(0, int(headers.size()));
    t->setHorizontalHeaderLabels(headers);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setSortingEnabled(true);
    t->verticalHeader()->hide();
    t->verticalHeader()->setDefaultSectionSize(22);
    t->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    t->horizontalHeader()->setSectionResizeMode(5, QHeaderView::Stretch); // descrição
    for (int c : {1, 2, 3, 4, 6, 7})
        t->horizontalHeader()->setSectionResizeMode(c, QHeaderView::ResizeToContents);
    t->setAlternatingRowColors(true);
    return t;
}

} // namespace

StudyBrowser::StudyBrowser(StudyDatabase* db, StoreServer* server, QWidget* parent)
    : QDialog(parent), m_db(db), m_server(server)
{
    setWindowTitle(QStringLiteral("Banco de exames"));
    setWindowFlag(Qt::WindowMaximizeButtonHint);
    resize(1150, 620);
    auto* lay = new QVBoxLayout(this);

    // --- Filtros (valem para as duas abas)
    auto* filters = new QHBoxLayout;
    m_name = new QLineEdit;
    m_name->setPlaceholderText(QStringLiteral("Nome do paciente"));
    m_id = new QLineEdit;
    m_id->setPlaceholderText(QStringLiteral("ID / prontuário"));
    m_id->setMaximumWidth(140);
    m_period = new QComboBox;
    m_period->addItems({QStringLiteral("Qualquer data"), QStringLiteral("Hoje"), QStringLiteral("Ontem"),
                        QStringLiteral("Últimos 7 dias"), QStringLiteral("Últimos 30 dias"),
                        QStringLiteral("Últimos 12 meses"), QStringLiteral("Período...")});
    m_from = new QDateEdit(QDate::currentDate().addDays(-7));
    m_to = new QDateEdit(QDate::currentDate());
    for (QDateEdit* d : {m_from, m_to}) {
        d->setCalendarPopup(true);
        d->setDisplayFormat(QStringLiteral("dd/MM/yyyy"));
        d->setVisible(false);
    }
    m_modality = new QComboBox;
    m_modality->addItem(QStringLiteral("Todas"));
    m_modality->addItems({QStringLiteral("CT"), QStringLiteral("MR"), QStringLiteral("CR"), QStringLiteral("DX"),
                          QStringLiteral("US"), QStringLiteral("MG"), QStringLiteral("XA"), QStringLiteral("RF"),
                          QStringLiteral("NM"), QStringLiteral("PT"), QStringLiteral("OT")});
    m_text = new QLineEdit;
    m_text->setPlaceholderText(QStringLiteral("Descrição / nº de acesso"));
    auto* search = new QPushButton(QStringLiteral("Buscar"));
    search->setDefault(true);
    filters->addWidget(m_name, 3);
    filters->addWidget(m_id, 1);
    filters->addWidget(m_period);
    filters->addWidget(m_from);
    filters->addWidget(m_to);
    filters->addWidget(m_modality);
    filters->addWidget(m_text, 2);
    filters->addWidget(search);
    lay->addLayout(filters);

    // --- Aba: este computador
    m_tabs = new QTabWidget;
    auto* localPage = new QWidget;
    auto* ll = new QVBoxLayout(localPage);
    m_local = makeTable({QStringLiteral("Paciente"), QStringLiteral("ID"), QStringLiteral("Nascimento"),
                         QStringLiteral("Data"), QStringLiteral("Mod."), QStringLiteral("Descrição"),
                         QStringLiteral("Séries"), QStringLiteral("Imagens"), QStringLiteral("Origem")});
    m_local->setColumnWidth(cPatient, 240);
    ll->addWidget(m_local);
    auto* lb = new QHBoxLayout;
    auto* bOpen = new QPushButton(QStringLiteral("Abrir"));
    auto* bImport = new QPushButton(QStringLiteral("Importar pasta..."));
    auto* bCd = new QPushButton(QStringLiteral("Importar CD/DVD"));
    auto* bAnon = new QPushButton(QStringLiteral("Exportar anonimizado..."));
    auto* bFiles = new QPushButton(QStringLiteral("Mostrar arquivos"));
    auto* bSend = new QPushButton(QStringLiteral("Enviar ao PACS..."));
    auto* bMedia = new QPushButton(QStringLiteral("Gravar CD/pendrive..."));
    auto* bDel = new QPushButton(QStringLiteral("Apagar..."));
    for (QPushButton* b : {bOpen, bImport, bCd, bMedia, bSend, bAnon, bFiles})
        lb->addWidget(b);
    lb->addStretch();
    lb->addWidget(bDel);
    ll->addLayout(lb);
    m_tabs->addTab(localPage, QStringLiteral("Neste computador"));

    // --- Aba: PACS
    auto* remotePage = new QWidget;
    auto* rl = new QVBoxLayout(remotePage);
    auto* rtop = new QHBoxLayout;
    m_node = new QComboBox;
    m_node->setMinimumWidth(220);
    auto* bTest = new QPushButton(QStringLiteral("Testar conexão"));
    auto* bQuery = new QPushButton(QStringLiteral("Consultar"));
    rtop->addWidget(new QLabel(QStringLiteral("Estação:")));
    rtop->addWidget(m_node);
    rtop->addWidget(bTest);
    rtop->addWidget(bQuery);
    rtop->addStretch();
    rl->addLayout(rtop);
    m_remote = makeTable({QStringLiteral("Paciente"), QStringLiteral("ID"), QStringLiteral("Nascimento"),
                          QStringLiteral("Data"), QStringLiteral("Mod."), QStringLiteral("Descrição"),
                          QStringLiteral("Séries"), QStringLiteral("Imagens"), QStringLiteral("Acesso"),
                          QStringLiteral("Neste computador")});
    m_remote->setColumnWidth(rPatient, 240);
    rl->addWidget(m_remote);
    auto* rb = new QHBoxLayout;
    auto* bGet = new QPushButton(QStringLiteral("Baixar"));
    auto* bGetOpen = new QPushButton(QStringLiteral("Baixar e abrir"));
    rb->addWidget(bGet);
    rb->addWidget(bGetOpen);
    rb->addStretch();
    rl->addLayout(rb);
    m_tabs->addTab(remotePage, QStringLiteral("PACS"));
    lay->addWidget(m_tabs);

    // --- Rodapé: recebimento e progresso
    auto* foot = new QHBoxLayout;
    m_serverLabel = new QLabel;
    m_serverButton = new QPushButton;
    m_progress = new QProgressBar;
    m_progress->setMaximumWidth(220);
    m_progress->setVisible(false);
    m_status = new QLabel;
    foot->addWidget(m_serverLabel);
    foot->addWidget(m_serverButton);
    foot->addStretch();
    foot->addWidget(m_status);
    foot->addWidget(m_progress);
    lay->addLayout(foot);

    // --- Ligações
    auto* debounce = new QTimer(this);
    debounce->setSingleShot(true);
    debounce->setInterval(250);
    connect(debounce, &QTimer::timeout, this, &StudyBrowser::refreshLocal);
    for (QLineEdit* e : {m_name, m_id, m_text})
        connect(e, &QLineEdit::textChanged, this, [this, debounce]() {
            if (m_tabs->currentIndex() == 0)
                debounce->start();
        });
    auto onFilter = [this]() {
        if (m_tabs->currentIndex() == 0)
            refreshLocal();
    };
    connect(m_period, &QComboBox::currentIndexChanged, this, [this, onFilter](int i) {
        m_from->setVisible(i == 6);
        m_to->setVisible(i == 6);
        onFilter();
    });
    connect(m_from, &QDateEdit::dateChanged, this, onFilter);
    connect(m_to, &QDateEdit::dateChanged, this, onFilter);
    connect(m_modality, &QComboBox::currentIndexChanged, this, onFilter);
    connect(search, &QPushButton::clicked, this, [this]() {
        if (m_tabs->currentIndex() == 0)
            refreshLocal();
        else
            queryRemote();
    });
    connect(bOpen, &QPushButton::clicked, this, &StudyBrowser::openSelected);
    connect(m_local, &QTableWidget::cellDoubleClicked, this, &StudyBrowser::openSelected);
    connect(bImport, &QPushButton::clicked, this, &StudyBrowser::importFolder);
    connect(bCd, &QPushButton::clicked, this, &StudyBrowser::importCd);
    connect(bAnon, &QPushButton::clicked, this, &StudyBrowser::exportAnonymized);
    connect(bSend, &QPushButton::clicked, this, &StudyBrowser::askSend);
    connect(bMedia, &QPushButton::clicked, this, &StudyBrowser::askExportMedia);
    connect(bFiles, &QPushButton::clicked, this, &StudyBrowser::showFiles);
    connect(bDel, &QPushButton::clicked, this, &StudyBrowser::deleteSelected);
    connect(bTest, &QPushButton::clicked, this, &StudyBrowser::testNode);
    connect(bQuery, &QPushButton::clicked, this, &StudyBrowser::queryRemote);
    connect(bGet, &QPushButton::clicked, this, [this]() { retrieveSelected(false); });
    connect(bGetOpen, &QPushButton::clicked, this, [this]() { retrieveSelected(true); });
    connect(m_remote, &QTableWidget::cellDoubleClicked, this, [this]() { retrieveSelected(true); });
    connect(m_serverButton, &QPushButton::clicked, this, &StudyBrowser::toggleServer);
    if (m_server) {
        connect(m_server, &StoreServer::associationFinished, this, [this]() { refreshLocal(); });
        connect(m_server, &QThread::finished, this, &StudyBrowser::updateServerStatus);
    }

    reloadNodes();
    updateServerStatus();
    refreshLocal();
}

void StudyBrowser::reloadNodes()
{
    const QString cur = m_node->currentText();
    m_node->clear();
    for (const DicomNode& d : appSettings().nodes)
        m_node->addItem(QStringLiteral("%1 (%2@%3:%4)%5")
                            .arg(d.name, d.aeTitle, d.host)
                            .arg(d.port)
                            .arg(d.useGet ? QStringLiteral(" · C-GET") : QString()));
    if (m_node->count() == 0)
        m_node->addItem(QStringLiteral("Nenhuma estação: cadastre em Configurações › Banco e rede"));
    const int i = m_node->findText(cur);
    if (i >= 0)
        m_node->setCurrentIndex(i);
}

DicomNode StudyBrowser::currentNode(bool* ok) const
{
    const auto& nodes = appSettings().nodes;
    const int i = m_node->currentIndex();
    *ok = i >= 0 && i < int(nodes.size());
    return *ok ? nodes[size_t(i)] : DicomNode{};
}

void StudyBrowser::setNameFilter(const QString& text)
{
    m_name->setText(text);
    refreshLocal();
}

void StudyBrowser::setPeriod(int index)
{
    m_period->setCurrentIndex(index);
}

void StudyBrowser::selectTab(int index)
{
    m_tabs->setCurrentIndex(index);
}

StudyQuery StudyBrowser::currentQuery() const
{
    StudyQuery q;
    q.patientName = m_name->text();
    q.patientId = m_id->text();
    q.text = m_text->text();
    if (m_modality->currentIndex() > 0)
        q.modality = m_modality->currentText();
    const QDate today = QDate::currentDate();
    switch (m_period->currentIndex()) {
    case 1: q.from = q.to = today; break;
    case 2: q.from = q.to = today.addDays(-1); break;
    case 3: q.from = today.addDays(-6); break;
    case 4: q.from = today.addDays(-29); break;
    case 5: q.from = today.addYears(-1); break;
    case 6:
        q.from = m_from->date();
        q.to = m_to->date();
        break;
    default: break;
    }
    return q;
}

void StudyBrowser::fillTable(QTableWidget* t, const std::vector<StudyRow>& rows, bool remote)
{
    t->setSortingEnabled(false);
    t->setRowCount(0);
    for (const StudyRow& r : rows) {
        const int row = t->rowCount();
        t->insertRow(row);
        auto* name = new QTableWidgetItem(r.patientName);
        name->setData(Qt::UserRole, r.studyUid);
        name->setToolTip(QStringLiteral("%1\nInstituição: %2\nUID: %3").arg(r.patientName, r.institution, r.studyUid));
        t->setItem(row, 0, name);
        t->setItem(row, 1, new QTableWidgetItem(r.patientId));
        t->setItem(row, 2, new SortItem(formatDate(r.birthDate), r.birthDate));
        t->setItem(row, 3, new SortItem((formatDate(r.studyDate) + QLatin1Char(' ') + formatTime(r.studyTime)).trimmed(),
                                        r.studyDate + r.studyTime));
        t->setItem(row, 4, new QTableWidgetItem(r.modalities));
        t->setItem(row, 5, new QTableWidgetItem(r.description));
        t->setItem(row, 6, new SortItem(r.numSeries ? QString::number(r.numSeries) : QString(), r.numSeries));
        t->setItem(row, 7, new SortItem(r.numImages ? QString::number(r.numImages) : QString(), r.numImages));
        if (remote) {
            t->setItem(row, rAccession, new QTableWidgetItem(r.accession));
            const int local = m_db ? m_db->instanceCount(r.studyUid) : 0;
            t->setItem(row, rLocal, new SortItem(local ? QStringLiteral("Sim (%1)").arg(local) : QStringLiteral("—"), local));
        } else {
            t->setItem(row, cSource, new QTableWidgetItem(r.source));
        }
    }
    t->setSortingEnabled(true);
    t->sortByColumn(3, Qt::DescendingOrder);
}

void StudyBrowser::refreshLocal()
{
    if (!m_db)
        return;
    const auto rows = m_db->search(currentQuery());
    fillTable(m_local, rows, false);
    if (!m_busy && m_tabs->currentIndex() == 0)
        m_status->setText(QStringLiteral("%1 exame(s) neste computador").arg(rows.size()));
}

QString StudyBrowser::selectedLocalStudy() const
{
    const int r = m_local->currentRow();
    if (r < 0 || !m_local->item(r, 0))
        return {};
    return m_local->item(r, 0)->data(Qt::UserRole).toString();
}

void StudyBrowser::setBusy(bool on, const QString& message)
{
    m_busy = on;
    m_progress->setVisible(on);
    m_progress->setRange(0, 0);
    m_status->setText(message);
}

void StudyBrowser::openSelected()
{
    const QString uid = selectedLocalStudy();
    if (uid.isEmpty())
        return;
    QStringList files = m_db->studyFiles(uid);
    QStringList missing;
    for (const QString& f : files)
        if (!QFile::exists(f))
            missing << f;
    if (!missing.isEmpty() && missing.size() == files.size()) {
        QMessageBox::warning(this, windowTitle(),
                             QStringLiteral("Os arquivos deste exame não estão mais disponíveis (CD removido ou pasta "
                                            "apagada?).\n%1").arg(QFileInfo(missing.first()).absolutePath()));
        return;
    }
    emit openStudyRequested(files);
}

void StudyBrowser::importFolder()
{
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("Importar pasta para o banco"));
    if (!dir.isEmpty())
        importPaths({dir}, appSettings().importCopy);
}

void StudyBrowser::importCd()
{
    // Procura discos/pendrives com DICOMDIR na raiz
    QStringList roots;
    for (const QStorageInfo& v : QStorageInfo::mountedVolumes())
        if (v.isValid() && v.isReady() && QFile::exists(QDir(v.rootPath()).filePath(QStringLiteral("DICOMDIR"))))
            roots << v.rootPath();
    QString root;
    if (roots.size() == 1) {
        root = roots.first();
    } else if (roots.size() > 1) {
        bool ok = false;
        root = QInputDialog::getItem(this, QStringLiteral("Importar CD/DVD"), QStringLiteral("Unidade:"), roots, 0, false, &ok);
        if (!ok)
            return;
    } else {
        root = QFileDialog::getExistingDirectory(this, QStringLiteral("Nenhum CD com DICOMDIR encontrado: escolha a pasta"));
    }
    if (!root.isEmpty())
        importPaths({root}, true); // o CD vai sair da gaveta: sempre copia
}

void StudyBrowser::importPaths(const QStringList& paths, bool copy)
{
    if (m_busy || !m_db)
        return;
    setBusy(true, copy ? QStringLiteral("Importando (copiando arquivos)...") : QStringLiteral("Importando..."));
    auto progress = std::make_shared<std::atomic<int>>(0);
    auto total = std::make_shared<std::atomic<int>>(0);
    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this, progress, total]() {
        if (total->load() > 0) {
            m_progress->setRange(0, total->load());
            m_progress->setValue(progress->load());
        }
    });
    timer->start(150);
    auto* watcher = new QFutureWatcher<ImportResult>(this);
    connect(watcher, &QFutureWatcher<ImportResult>::finished, this, [this, watcher, timer]() {
        timer->deleteLater();
        const ImportResult r = watcher->result();
        watcher->deleteLater();
        setBusy(false);
        m_tabs->setCurrentIndex(0);
        refreshLocal();
        m_status->setText(QStringLiteral("Importação: %1 imagem(ns) nova(s), %2 já existia(m)%3")
                              .arg(r.imported)
                              .arg(r.skipped)
                              .arg(r.failed ? QStringLiteral(", %1 com erro").arg(r.failed) : QString()));
        if (r.failed)
            QMessageBox::warning(this, windowTitle(), r.errors.mid(0, 10).join(QLatin1Char('\n')));
        emit importFinished(r.imported, r.skipped);
    });
    StudyDatabase* db = m_db;
    watcher->setFuture(QtConcurrent::run([db, paths, copy, progress, total]() {
        bool fromZip = false;
        const QStringList files = DicomIndexer::collectFiles(paths, nullptr, &fromZip);
        total->store(int(files.size()));
        // Arquivos extraídos de zip são temporários: sempre copiados para a biblioteca
        const bool doCopy = copy || fromZip;
        ImportResult r = db->importFiles(files, doCopy, progress.get(), nullptr,
                                         doCopy ? QStringLiteral("importado (cópia)") : QStringLiteral("importado (local)"));
        db->releaseThreadConnection();
        return r;
    }));
}

QStringList StudyBrowser::selectedLocalStudies() const
{
    QStringList uids;
    for (const QModelIndex& i : m_local->selectionModel()->selectedRows())
        if (m_local->item(i.row(), 0))
            uids << m_local->item(i.row(), 0)->data(Qt::UserRole).toString();
    return uids;
}

void StudyBrowser::askSend()
{
    const auto& nodes = appSettings().nodes;
    if (selectedLocalStudies().isEmpty())
        return;
    if (nodes.empty()) {
        QMessageBox::information(this, windowTitle(), QStringLiteral("Cadastre o PACS em Configurações › Banco e rede."));
        return;
    }
    int index = 0;
    if (nodes.size() > 1) {
        QStringList names;
        for (const DicomNode& d : nodes)
            names << d.name;
        bool ok = false;
        const QString n = QInputDialog::getItem(this, QStringLiteral("Enviar"), QStringLiteral("Destino:"), names, 0, false, &ok);
        if (!ok)
            return;
        index = int(names.indexOf(n));
    }
    sendSelected(index);
}

void StudyBrowser::sendSelected(int nodeIndex)
{
    const auto& nodes = appSettings().nodes;
    const QStringList uids = selectedLocalStudies();
    if (m_busy || uids.isEmpty() || nodeIndex < 0 || nodeIndex >= int(nodes.size()))
        return;
    const DicomNode node = nodes[size_t(nodeIndex)];
    QStringList files;
    for (const QString& uid : uids)
        files << m_db->studyFiles(uid);
    setBusy(true, QStringLiteral("Enviando %1 imagem(ns) para %2...").arg(files.size()).arg(node.name));
    auto progress = std::make_shared<dicomnet::RetrieveProgress>();
    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this, progress]() {
        const int done = progress->completed.load(), rem = progress->remaining.load();
        if (rem >= 0) {
            m_progress->setRange(0, done + rem);
            m_progress->setValue(done);
        }
    });
    timer->start(200);
    using Out = std::pair<int, QString>;
    auto* watcher = new QFutureWatcher<Out>(this);
    connect(watcher, &QFutureWatcher<Out>::finished, this, [this, watcher, timer, node]() {
        timer->deleteLater();
        const Out r = watcher->result();
        watcher->deleteLater();
        setBusy(false, r.second.isEmpty() ? QStringLiteral("%1 imagem(ns) enviada(s) para %2").arg(r.first).arg(node.name)
                                          : r.second);
        if (!r.second.isEmpty())
            QMessageBox::warning(this, windowTitle(), r.second);
        emit sendFinished(r.first, r.second);
    });
    const QString ae = appSettings().localAeTitle;
    watcher->setFuture(QtConcurrent::run([ae, node, files, progress]() {
        QString err;
        dicomnet::sendFiles(ae, node, files, progress.get(), &err);
        return Out(progress->completed.load(), err);
    }));
}

void StudyBrowser::askExportMedia()
{
    const QStringList uids = selectedLocalStudies();
    if (uids.isEmpty() || m_busy)
        return;
    QStringList files;
    for (const QString& uid : uids)
        files << m_db->studyFiles(uid);
    const double mb = media::totalSize(files) / (1024.0 * 1024.0);
    const QString dir = QFileDialog::getExistingDirectory(
        this, QStringLiteral("Destino: raiz do pendrive ou pasta vazia para gravar no CD (%1 MB)").arg(qRound(mb)));
    if (dir.isEmpty())
        return;
    const auto answer = QMessageBox::question(
        this, QStringLiteral("Gravar CD/pendrive"),
        QStringLiteral("Incluir o visualizador Natila Dicom Viewer (cerca de 60 MB), para abrir os exames em qualquer computador "
                       "com Windows?%1")
            .arg(mb > 650 ? QStringLiteral("\n\nAtenção: %1 MB não cabem num CD de 700 MB; use DVD ou pendrive.")
                                .arg(qRound(mb))
                          : QString()),
        QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);
    if (answer == QMessageBox::Cancel)
        return;
    exportMediaSelected(dir, answer == QMessageBox::Yes);
}

void StudyBrowser::exportMediaSelected(const QString& outDir, bool includeViewer)
{
    const QStringList uids = selectedLocalStudies();
    if (uids.isEmpty() || m_busy)
        return;
    QStringList files;
    for (const QString& uid : uids)
        files << m_db->studyFiles(uid);
    media::Options opt;
    if (includeViewer)
        opt.viewerDir = QCoreApplication::applicationDirPath();
    setBusy(true, QStringLiteral("Gravando %1 imagem(ns)...").arg(files.size()));
    auto progress = std::make_shared<std::atomic<int>>(0);
    const int total = int(files.size());
    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this, progress, total]() {
        m_progress->setRange(0, total);
        m_progress->setValue(progress->load());
    });
    timer->start(150);
    auto* watcher = new QFutureWatcher<media::Result>(this);
    connect(watcher, &QFutureWatcher<media::Result>::finished, this, [this, watcher, timer, outDir]() {
        timer->deleteLater();
        const media::Result r = watcher->result();
        watcher->deleteLater();
        const QString err = r.errors.mid(0, 10).join(QLatin1Char('\n'));
        setBusy(false, r.dicomDir.isEmpty() ? QStringLiteral("Falha ao gravar")
                                            : QStringLiteral("%1 imagem(ns) gravada(s) em %2").arg(r.files).arg(outDir));
        if (r.dicomDir.isEmpty())
            QMessageBox::warning(this, windowTitle(), err);
        else
            QMessageBox::information(
                this, windowTitle(),
                QStringLiteral("%1 imagem(ns) gravada(s), com DICOMDIR.\n\nPendrive: já está pronto.\nCD/DVD: abra a pasta "
                               "no Explorer, selecione tudo e use \"Enviar para › Unidade de DVD\".%2")
                    .arg(r.files)
                    .arg(err.isEmpty() ? QString() : QStringLiteral("\n\nAvisos:\n") + err));
        emit mediaExportFinished(r.files, r.dicomDir, err);
    });
    watcher->setFuture(QtConcurrent::run([files, outDir, opt, progress]() {
        return media::exportFiles(files, outDir, opt, progress.get());
    }));
}

void StudyBrowser::exportAnonymized()
{
    const QString uid = selectedLocalStudy();
    if (uid.isEmpty() || m_busy)
        return;
    const StudyRow row = m_db->study(uid);
    bool ok = false;
    const QString name = QInputDialog::getText(this, QStringLiteral("Exportar anonimizado"),
                                               QStringLiteral("Nome que vai substituir o do paciente:"),
                                               QLineEdit::Normal, QStringLiteral("ANONIMO"), &ok);
    if (!ok)
        return;
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("Pasta de destino"));
    if (dir.isEmpty())
        return;
    if (row.modalities.contains(QLatin1String("US")) || row.modalities.contains(QLatin1String("OT"))
        || row.modalities.contains(QLatin1String("SC")))
        QMessageBox::information(this, windowTitle(),
                                 QStringLiteral("Atenção: ultrassom e capturas de tela costumam ter o nome do paciente "
                                                "gravado na própria imagem, e isso não é removido. Confira antes de "
                                                "compartilhar."));
    anonymize::Options opt;
    opt.patientName = name.trimmed().isEmpty() ? QStringLiteral("ANONIMO") : name.trimmed();
    opt.patientId = opt.patientName.left(16);
    const QString outDir = QDir(dir).filePath(QStringLiteral("anonimo_") + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss")));
    const QStringList files = m_db->studyFiles(uid);
    setBusy(true, QStringLiteral("Exportando..."));
    auto* watcher = new QFutureWatcher<anonymize::Result>(this);
    connect(watcher, &QFutureWatcher<anonymize::Result>::finished, this, [this, watcher, outDir]() {
        const anonymize::Result r = watcher->result();
        watcher->deleteLater();
        setBusy(false, QStringLiteral("%1 arquivo(s) exportado(s) em %2").arg(r.written).arg(outDir));
        if (r.failed)
            QMessageBox::warning(this, windowTitle(), r.errors.mid(0, 10).join(QLatin1Char('\n')));
    });
    watcher->setFuture(QtConcurrent::run([files, outDir, opt]() { return anonymize::anonymizeFiles(files, outDir, opt); }));
}

void StudyBrowser::deleteSelected()
{
    const auto sel = m_local->selectionModel()->selectedRows();
    if (sel.isEmpty() || m_busy)
        return;
    QStringList uids, names;
    for (const QModelIndex& i : sel) {
        uids << m_local->item(i.row(), 0)->data(Qt::UserRole).toString();
        names << m_local->item(i.row(), 0)->text() + QStringLiteral(" — ") + m_local->item(i.row(), cDate)->text();
    }
    if (QMessageBox::question(this, QStringLiteral("Apagar"),
                              QStringLiteral("Apagar %1 exame(s) do banco?\n\n%2\n\nArquivos copiados para a biblioteca "
                                             "serão apagados; arquivos em outras pastas ficam onde estão.")
                                  .arg(uids.size())
                                  .arg(names.mid(0, 8).join(QLatin1Char('\n'))))
        != QMessageBox::Yes)
        return;
    for (const QString& uid : uids)
        m_db->deleteStudy(uid, true);
    refreshLocal();
}

void StudyBrowser::showFiles()
{
    const QString uid = selectedLocalStudy();
    if (uid.isEmpty())
        return;
    const QStringList files = m_db->studyFiles(uid);
    if (!files.isEmpty())
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(files.first()).absolutePath()));
}

void StudyBrowser::testNode()
{
    bool ok = false;
    const DicomNode node = currentNode(&ok);
    if (!ok)
        return;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QString err;
    const bool up = dicomnet::echo(appSettings().localAeTitle, node, &err, 5);
    QApplication::restoreOverrideCursor();
    m_status->setText(up ? QStringLiteral("%1 respondeu ao C-ECHO").arg(node.name) : err);
}

void StudyBrowser::queryRemote()
{
    bool ok = false;
    const DicomNode node = currentNode(&ok);
    if (!ok) {
        QMessageBox::information(this, windowTitle(), QStringLiteral("Cadastre o PACS em Configurações › Banco e rede."));
        return;
    }
    if (m_busy)
        return;
    StudyQuery q = currentQuery();
    if (q.patientName.trimmed().isEmpty() && q.patientId.trimmed().isEmpty() && !q.from.isValid()
        && q.text.trimmed().isEmpty()) {
        // Sem filtro, a consulta traria o PACS inteiro: limita a hoje
        q.from = q.to = QDate::currentDate();
        m_status->setText(QStringLiteral("Sem filtros: consultando só os exames de hoje"));
    }
    m_tabs->setCurrentIndex(1);
    setBusy(true, QStringLiteral("Consultando %1...").arg(node.name));
    const QString ae = appSettings().localAeTitle;
    using Out = std::pair<std::vector<StudyRow>, QString>;
    auto* watcher = new QFutureWatcher<Out>(this);
    connect(watcher, &QFutureWatcher<Out>::finished, this, [this, watcher]() {
        const Out r = watcher->result();
        watcher->deleteLater();
        m_remoteRows = r.first;
        fillTable(m_remote, m_remoteRows, true);
        setBusy(false, r.second.isEmpty() ? QStringLiteral("%1 exame(s) encontrado(s) no PACS").arg(r.first.size())
                                          : r.second);
        emit queryFinished(int(r.first.size()), r.second);
    });
    watcher->setFuture(QtConcurrent::run([ae, node, q]() {
        QString err;
        auto rows = dicomnet::findStudies(ae, node, q, &err);
        return Out(rows, err);
    }));
}

void StudyBrowser::retrieveSelected(bool openAfter)
{
    bool ok = false;
    const DicomNode node = currentNode(&ok);
    const auto sel = m_remote->selectionModel()->selectedRows();
    if (!ok || sel.isEmpty() || m_busy)
        return;
    QStringList uids;
    for (const QModelIndex& i : sel)
        uids << m_remote->item(i.row(), 0)->data(Qt::UserRole).toString();
    const QString ae = appSettings().localAeTitle;
    if (!node.useGet && m_server && !m_server->isListening()) {
        // C-MOVE: o PACS conecta de volta nesta estação
        QString err;
        if (!m_server->startServer(ae, appSettings().localPort, &err)) {
            QMessageBox::warning(this, windowTitle(), err);
            return;
        }
        updateServerStatus();
        emit serverStateChanged();
    }
    setBusy(true, QStringLiteral("Baixando %1 exame(s)...").arg(uids.size()));
    auto progress = std::make_shared<dicomnet::RetrieveProgress>();
    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this, progress]() {
        const int done = progress->completed.load(), rem = progress->remaining.load();
        if (rem >= 0) {
            m_progress->setRange(0, done + rem);
            m_progress->setValue(done);
        }
    });
    timer->start(200);
    using Out = std::pair<QStringList, QString>; // estudos baixados, erro
    auto* watcher = new QFutureWatcher<Out>(this);
    connect(watcher, &QFutureWatcher<Out>::finished, this, [this, watcher, timer, openAfter]() {
        timer->deleteLater();
        const Out r = watcher->result();
        watcher->deleteLater();
        setBusy(false, r.second.isEmpty() ? QStringLiteral("Download concluído") : r.second);
        refreshLocal();
        fillTable(m_remote, m_remoteRows, true);
        for (const QString& uid : r.first)
            emit retrieveFinished(uid, true, {});
        if (!r.second.isEmpty()) {
            emit retrieveFinished({}, false, r.second);
            QMessageBox::warning(this, windowTitle(), r.second);
        }
        if (openAfter && !r.first.isEmpty())
            emit openStudyRequested(m_db->studyFiles(r.first.first()));
    });
    StudyDatabase* db = m_db;
    StoreServer* server = node.useGet ? nullptr : m_server;
    const int port = appSettings().localPort;
    watcher->setFuture(QtConcurrent::run([ae, node, uids, db, progress, server, port]() {
        QStringList done;
        QString error;
        for (const QString& uid : uids) {
            QString err;
            progress->completed = 0;
            progress->remaining = -1;
            progress->failed = 0;
            const dicomnet::ReceiverStats before = server ? server->stats() : dicomnet::ReceiverStats{};
            if (dicomnet::retrieveStudy(ae, node, uid, db, progress.get(), &err)) {
                done << uid;
            } else {
                // C-MOVE: o que o recebimento viu diz onde parou (conexão, gravação ou compressão)
                const QString why = server && err != QStringLiteral("Cancelado")
                                        ? dicomnet::moveDiagnosis(before, server->stats(), ae, port)
                                        : QString();
                const QString code = err.section(QStringLiteral(" (C-MOVE, status"), 1);
                error = why.isEmpty() ? err
                                      : why + (code.isEmpty() ? QString() : QStringLiteral(" (C-MOVE, status") + code);
            }
        }
        db->releaseThreadConnection();
        return Out(done, error);
    }));
}

void StudyBrowser::toggleServer()
{
    if (!m_server)
        return;
    if (m_server->isListening()) {
        m_server->stopServer();
    } else {
        QString err;
        if (!m_server->startServer(appSettings().localAeTitle, appSettings().localPort, &err))
            QMessageBox::warning(this, windowTitle(), err);
    }
    updateServerStatus();
    emit serverStateChanged();
}

void StudyBrowser::updateServerStatus()
{
    reloadNodes();
    if (m_server && m_server->isListening()) {
        m_serverLabel->setText(QStringLiteral("● Recebendo como %1, porta %2").arg(m_server->aeTitle()).arg(m_server->port()));
        m_serverLabel->setStyleSheet(QStringLiteral("color: #6c6"));
        m_serverButton->setText(QStringLiteral("Desligar recebimento"));
    } else {
        m_serverLabel->setText(QStringLiteral("○ Recebimento desligado"));
        m_serverLabel->setStyleSheet(QStringLiteral("color: #aaa"));
        m_serverButton->setText(QStringLiteral("Ligar recebimento"));
    }
    m_serverButton->setEnabled(m_server != nullptr);
}
