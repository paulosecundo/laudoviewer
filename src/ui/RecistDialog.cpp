#include "RecistDialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDate>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>
#include <cmath>

using namespace recist;

namespace {
constexpr int kFixedCols = 3;   // Lesão, Local, Linfonodo
const QLocale kBr(QLocale::Portuguese, QLocale::Brazil);

QString num(double v, int prec = 1)
{
    return kBr.toString(v, 'f', prec);
}

QString dateBr(const QString& d)
{
    const QDate x = QDate::fromString(d, QStringLiteral("yyyyMMdd"));
    return x.isValid() ? x.toString(QStringLiteral("dd/MM/yyyy")) : d;
}
} // namespace

RecistDialog::RecistDialog(QWidget* parent) : QDialog(parent)
{
    setObjectName(QStringLiteral("recist"));
    setWindowTitle(QStringLiteral("Acompanhamento de lesões (RECIST)"));
    resize(900, 560);
    auto* lay = new QVBoxLayout(this);
    auto* top = new QHBoxLayout;
    m_patient = new QLabel;
    m_patient->setStyleSheet(QStringLiteral("font-weight:bold"));
    m_criteria = new QComboBox;
    m_criteria->setObjectName(QStringLiteral("recistCriterio"));
    m_criteria->addItem(QStringLiteral("RECIST 1.1"), int(Criteria::Recist11));
    m_criteria->addItem(QStringLiteral("mRECIST (carcinoma hepatocelular)"), int(Criteria::mRecist));
    top->addWidget(m_patient, 1);
    top->addWidget(new QLabel(QStringLiteral("Critério:")));
    top->addWidget(m_criteria);
    lay->addLayout(top);

    m_table = new QTableWidget;
    m_table->setObjectName(QStringLiteral("recistTabela"));
    m_table->setSelectionBehavior(QAbstractItemView::SelectItems);
    m_table->verticalHeader()->hide();
    lay->addWidget(m_table, 1);

    auto* exam = new QGroupBox(QStringLiteral("Exame atual"));
    auto* ef = new QFormLayout(exam);
    m_nonTarget = new QComboBox;
    m_nonTarget->setObjectName(QStringLiteral("recistNaoAlvo"));
    for (NonTarget n : {NonTarget::None, NonTarget::Present, NonTarget::Absent, NonTarget::Progression, NonTarget::NotEvaluated})
        m_nonTarget->addItem(nonTargetName(n), int(n));
    m_newLesion = new QCheckBox(QStringLiteral("Lesão nova (progressão)"));
    m_newLesion->setObjectName(QStringLiteral("recistLesaoNova"));
    ef->addRow(QStringLiteral("Lesões não-alvo:"), m_nonTarget);
    ef->addRow(m_newLesion);
    m_result = new QLabel;
    m_result->setObjectName(QStringLiteral("recistResultado"));
    m_result->setWordWrap(true);
    m_result->setStyleSheet(QStringLiteral("font-size:14px"));
    ef->addRow(m_result);
    lay->addWidget(exam);
    m_warnings = new QLabel;
    m_warnings->setWordWrap(true);
    m_warnings->setStyleSheet(QStringLiteral("color:#d0a040"));
    lay->addWidget(m_warnings);

    auto* buttons = new QHBoxLayout;
    auto* add = new QPushButton(QStringLiteral("Nova lesão-alvo..."));
    add->setObjectName(QStringLiteral("recistNova"));
    auto* rem = new QPushButton(QStringLiteral("Remover lesão"));
    auto* last = new QPushButton(QStringLiteral("Usar última medida"));
    last->setObjectName(QStringLiteral("recistUltimaMedida"));
    last->setToolTip(QStringLiteral("Põe a medida mais recente (distância, bidimensional ou medição automática) na lesão "
                                    "selecionada, no exame atual. Linfonodo: eixo curto."));
    auto* toReport = new QPushButton(QStringLiteral("Inserir no laudo"));
    toReport->setObjectName(QStringLiteral("recistInserirLaudo"));
    auto* copy = new QPushButton(QStringLiteral("Copiar"));
    auto* close = new QPushButton(QStringLiteral("Fechar"));
    for (QPushButton* b : {add, rem, last, toReport, copy})
        buttons->addWidget(b);
    buttons->addStretch();
    buttons->addWidget(close);
    lay->addLayout(buttons);
    auto* note = new QLabel(QStringLiteral("Lesões-alvo: até 5 (no máximo 2 por órgão), ≥ 10 mm; linfonodos pelo eixo curto, "
                                           "≥ 15 mm no basal. RP: soma ≤ −30% do basal; DP: soma ≥ +20% do nadir e ≥ 5 mm, "
                                           "lesão nova ou progressão das não-alvo. Apoio à avaliação: o Natila Dicom Viewer não é "
                                           "dispositivo médico."));
    note->setWordWrap(true);
    note->setStyleSheet(QStringLiteral("color:#999;font-size:11px"));
    lay->addWidget(note);

    connect(m_criteria, &QComboBox::currentIndexChanged, this, [this]() {
        if (!m_building)
            setCriteria(Criteria(m_criteria->currentData().toInt()));
    });
    connect(m_nonTarget, &QComboBox::currentIndexChanged, this, [this]() {
        if (!m_building)
            setNonTarget(NonTarget(m_nonTarget->currentData().toInt()));
    });
    connect(m_newLesion, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_building)
            setNewLesion(on);
    });
    connect(m_table, &QTableWidget::cellChanged, this, &RecistDialog::onCellChanged);
    connect(add, &QPushButton::clicked, this, [this]() {
        bool ok = false;
        const QString loc = QInputDialog::getText(this, QStringLiteral("Nova lesão-alvo"),
                                                  QStringLiteral("Local (órgão, segmento):"), QLineEdit::Normal, QString(), &ok);
        if (!ok)
            return;
        const bool node = loc.contains(QStringLiteral("linfonod"), Qt::CaseInsensitive);
        const int id = addLesion(loc.trimmed(), node);
        useLastMeasurement(id);
    });
    connect(rem, &QPushButton::clicked, this, [this]() {
        const int id = selectedLesionId();
        if (id > 0 && QMessageBox::question(this, windowTitle(), QStringLiteral("Remover a lesão e as medidas dela em todos os exames?"))
                          == QMessageBox::Yes) {
            m_t.removeLesion(id);
            changed();
        }
    });
    connect(last, &QPushButton::clicked, this, [this]() {
        const int id = selectedLesionId();
        if (id <= 0)
            m_result->setText(QStringLiteral("Selecione a linha da lesão."));
        else if (!useLastMeasurement(id))
            m_result->setText(QStringLiteral("Nenhuma medida feita ainda: meça a lesão (D, bidimensional ou Shift+L)."));
    });
    connect(toReport, &QPushButton::clicked, this, [this]() {
        const QString t = reportText();
        if (!t.isEmpty())
            emit insertIntoReport(t);
    });
    connect(copy, &QPushButton::clicked, this, [this]() { QApplication::clipboard()->setText(reportText()); });
    connect(close, &QPushButton::clicked, this, &QDialog::close);
}

void RecistDialog::setPatient(const QString& key, const QString& name)
{
    if (m_t.patientKey != key) {
        m_t = load(key);
        m_t.patientKey = key;
    }
    if (!name.isEmpty())
        m_t.patientName = name;
    rebuild();
}

void RecistDialog::setCurrentStudy(const QString& uid, const QString& date)
{
    m_currentUid = uid;
    m_currentDate = date;
    rebuild();
}

int RecistDialog::currentExamIndex() const
{
    return m_t.examIndex(m_currentUid);
}

int RecistDialog::addLesion(const QString& location, bool lymphNode)
{
    const int id = m_t.addLesion(location, lymphNode);
    changed();
    return id;
}

void RecistDialog::setDiameter(int lesionId, const QString& studyUid, double mm)
{
    if (studyUid.isEmpty())
        return;
    Exam& e = m_t.examFor(studyUid, studyUid == m_currentUid ? m_currentDate : QString());
    if (std::isnan(mm))
        e.diameters.erase(lesionId);
    else
        e.diameters[lesionId] = std::max(0.0, mm);
    changed();
}

bool RecistDialog::useLastMeasurement(int lesionId)
{
    if (!m_lastMeasure || m_currentUid.isEmpty())
        return false;
    bool node = false;
    for (const Lesion& l : m_t.lesions)
        if (l.id == lesionId)
            node = l.lymphNode;
    const double d = m_lastMeasure(node);
    if (std::isnan(d))
        return false;
    setDiameter(lesionId, m_currentUid, std::round(d * 10) / 10);
    return true;
}

void RecistDialog::setNonTarget(NonTarget n)
{
    if (m_currentUid.isEmpty())
        return;
    m_t.examFor(m_currentUid, m_currentDate).nonTarget = n;
    changed();
}

void RecistDialog::setNewLesion(bool on)
{
    if (m_currentUid.isEmpty())
        return;
    m_t.examFor(m_currentUid, m_currentDate).newLesion = on;
    changed();
}

void RecistDialog::setCriteria(Criteria c)
{
    m_t.criteria = c;
    changed();
}

void RecistDialog::changed()
{
    save(m_t);
    rebuild();
}

int RecistDialog::selectedLesionId() const
{
    const int row = m_table->currentRow();
    return row >= 0 && row < int(m_t.lesions.size()) ? m_t.lesions[size_t(row)].id : -1;
}

QString RecistDialog::reportText() const
{
    const int i = currentExamIndex();
    return recist::reportText(m_t, i >= 0 ? i : int(m_t.exams.size()) - 1);
}

void RecistDialog::rebuild()
{
    m_building = true;
    const int keepRow = m_table->currentRow(), keepCol = m_table->currentColumn();
    m_patient->setText(m_t.patientName.isEmpty() ? QStringLiteral("Abra um exame") : m_t.patientName);
    m_criteria->setCurrentIndex(m_t.criteria == Criteria::mRecist ? 1 : 0);
    // colunas: exames gravados + o atual (se ainda não tiver medida)
    m_columnUids.clear();
    QStringList headers = {QStringLiteral("Lesão"), QStringLiteral("Local"), QStringLiteral("Linfonodo")};
    QStringList dates;
    for (const Exam& e : m_t.exams) {
        m_columnUids << e.studyUid;
        dates << e.date;
    }
    if (!m_currentUid.isEmpty() && !m_columnUids.contains(m_currentUid)) {
        int at = 0;
        while (at < dates.size() && dates[at] <= m_currentDate)
            ++at;
        m_columnUids.insert(at, m_currentUid);
        dates.insert(at, m_currentDate);
    }
    for (int i = 0; i < m_columnUids.size(); ++i)
        headers << dateBr(dates[i]) + (i == 0 ? QStringLiteral("\n(basal)") : QString())
                       + (m_columnUids[i] == m_currentUid ? QStringLiteral("\n(atual)") : QString());
    const int nLes = int(m_t.lesions.size());
    const QStringList summary = {QStringLiteral("Soma (mm)"), QStringLiteral("Variação do basal"),
                                 QStringLiteral("Variação do nadir"), QStringLiteral("Resposta")};
    m_table->clear();
    m_table->setColumnCount(int(headers.size()));
    m_table->setRowCount(nLes + int(summary.size()));
    m_table->setHorizontalHeaderLabels(headers);
    auto readOnly = [](const QString& text) {
        auto* it = new QTableWidgetItem(text);
        it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        return it;
    };
    for (int r = 0; r < nLes; ++r) {
        const Lesion& l = m_t.lesions[size_t(r)];
        m_table->setItem(r, 0, readOnly(l.name));
        m_table->setItem(r, 1, new QTableWidgetItem(l.location));
        auto* node = new QTableWidgetItem;
        node->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable | Qt::ItemIsSelectable);
        node->setCheckState(l.lymphNode ? Qt::Checked : Qt::Unchecked);
        m_table->setItem(r, 2, node);
        for (int c = 0; c < m_columnUids.size(); ++c) {
            const int ei = m_t.examIndex(m_columnUids[c]);
            QString text;
            if (ei >= 0) {
                const auto it = m_t.exams[size_t(ei)].diameters.find(l.id);
                if (it != m_t.exams[size_t(ei)].diameters.end())
                    text = num(it->second);
            }
            auto* it = new QTableWidgetItem(text);
            it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            m_table->setItem(r, kFixedCols + c, it);
        }
    }
    QFont bold = m_table->font();
    bold.setBold(true);
    for (int s = 0; s < summary.size(); ++s) {
        const int r = nLes + s;
        auto* label = readOnly(summary[s]);
        label->setFont(bold);
        m_table->setItem(r, 0, label);
        m_table->setItem(r, 1, readOnly(QString()));
        m_table->setItem(r, 2, readOnly(QString()));
        for (int c = 0; c < m_columnUids.size(); ++c) {
            const int ei = m_t.examIndex(m_columnUids[c]);
            QString text;
            if (ei >= 0 && nLes > 0) {
                const Evaluation ev = evaluate(m_t, ei);
                const auto pct = [](double v) { return (v > 0 ? QStringLiteral("+") : QString()) + num(v) + QStringLiteral("%"); };
                switch (s) {
                case 0: text = ev.complete ? num(ev.sum) : QStringLiteral("incompleta"); break;
                case 1: text = ei > 0 && ev.complete ? pct(ev.changeFromBaseline) : QString(); break;
                case 2: text = ei > 0 && ev.complete ? pct(ev.changeFromNadir) : QString(); break;
                default: text = responseShort(ev.overall); break;
                }
            }
            auto* it = readOnly(text);
            it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            if (s == 3) {
                it->setFont(bold);
                if (text == QLatin1String("DP"))
                    it->setForeground(QColor(230, 90, 80));
                else if (text == QLatin1String("RP") || text == QLatin1String("RC"))
                    it->setForeground(QColor(90, 190, 110));
            }
            m_table->setItem(r, kFixedCols + c, it);
        }
    }
    m_table->resizeColumnsToContents();
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    if (keepRow >= 0 && keepRow < m_table->rowCount())
        m_table->setCurrentCell(keepRow, std::clamp(keepCol, 0, m_table->columnCount() - 1));
    else if (nLes > 0)
        m_table->setCurrentCell(0, 0);

    const int ci = currentExamIndex();
    const Exam* cur = ci >= 0 ? &m_t.exams[size_t(ci)] : nullptr;
    m_nonTarget->setCurrentIndex(m_nonTarget->findData(int(cur ? cur->nonTarget : NonTarget::None)));
    m_newLesion->setChecked(cur && cur->newLesion);
    m_nonTarget->setEnabled(!m_currentUid.isEmpty());
    m_newLesion->setEnabled(!m_currentUid.isEmpty());
    if (cur && !m_t.lesions.empty()) {
        const Evaluation ev = evaluate(m_t, ci);
        m_result->setText(QStringLiteral("<b>%1</b> — %2").arg(responseName(ev.overall), ev.explanation.toHtmlEscaped()));
    } else {
        m_result->setText(m_t.lesions.empty() ? QStringLiteral("Meça a lesão no exame e clique em \"Nova lesão-alvo\".")
                                              : QStringLiteral("Meça as lesões neste exame (\"Usar última medida\" ou digite na coluna)."));
    }
    m_warnings->setText(warnings(m_t));
    m_building = false;
}

void RecistDialog::onCellChanged(int row, int col)
{
    if (m_building || row < 0 || row >= int(m_t.lesions.size()))
        return;
    Lesion& l = m_t.lesions[size_t(row)];
    if (col == 1) {
        l.location = m_table->item(row, col)->text().trimmed();
        changed();
    } else if (col == 2) {
        l.lymphNode = m_table->item(row, col)->checkState() == Qt::Checked;
        changed();
    } else if (col >= kFixedCols && col - kFixedCols < m_columnUids.size()) {
        const QString t = m_table->item(row, col)->text().trimmed();
        bool ok = false;
        double v = kBr.toDouble(t, &ok);
        if (!ok)
            v = t.toDouble(&ok);
        const QString uid = m_columnUids[col - kFixedCols];
        if (t.isEmpty())
            setDiameter(l.id, uid, std::nan(""));
        else if (ok)
            setDiameter(l.id, uid, v);
        else
            rebuild();   // texto inválido: volta ao valor anterior
    }
}
