#include "CalculatorDialog.h"

#include <QApplication>
#include <cmath>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>

using namespace calc;

namespace {

template <typename T>
QComboBox* combo(const QList<QPair<QString, T>>& items, const QString& name)
{
    auto* c = new QComboBox;
    c->setObjectName(name);
    for (const auto& it : items)
        c->addItem(it.first, QVariant::fromValue(int(it.second)));
    return c;
}

QDoubleSpinBox* sizeBox(const QString& name, const QString& suffix = QStringLiteral(" mm"), double max = 300,
                        int decimals = 1)
{
    auto* s = new QDoubleSpinBox;
    s->setObjectName(name);
    s->setLocale(QLocale(QLocale::Portuguese, QLocale::Brazil));
    s->setRange(0, max);
    s->setDecimals(decimals);
    s->setSuffix(suffix);
    s->setSingleStep(decimals > 0 ? 0.5 : 1);
    return s;
}

QCheckBox* check(const QString& text, const QString& name)
{
    auto* c = new QCheckBox(text);
    c->setObjectName(name);
    return c;
}

template <typename E>
E value(const QComboBox* c)
{
    return E(c->currentData().toInt());
}

} // namespace

CalculatorDialog::CalculatorDialog(QWidget* parent) : QDialog(parent)
{
    setObjectName(QStringLiteral("calculadoras"));
    setWindowTitle(QStringLiteral("Calculadoras"));
    resize(760, 640);
    auto* lay = new QVBoxLayout(this);
    m_tabs = new QTabWidget;
    m_tabs->setObjectName(QStringLiteral("abasCalculadoras"));
    lay->addWidget(m_tabs, 1);

    addPage(buildFleischner(), QStringLiteral("Fleischner"));
    addPage(buildLungRads(), QStringLiteral("Lung-RADS"));
    addPage(buildTirads(), QStringLiteral("TI-RADS"));
    addPage(buildBirads(), QStringLiteral("BI-RADS"));
    addPage(buildLirads(), QStringLiteral("LI-RADS"));
    addPage(buildPirads(), QStringLiteral("PI-RADS"));
    addPage(buildBosniak(), QStringLiteral("Bosniak"));
    addPage(buildOrads(), QStringLiteral("O-RADS"));
    addPage(buildWashout(), QStringLiteral("Washout adrenal"));

    auto* res = new QGroupBox(QStringLiteral("Resultado"));
    auto* rl = new QVBoxLayout(res);
    m_category = new QLabel;
    m_category->setObjectName(QStringLiteral("categoriaCalculada"));
    m_category->setStyleSheet(QStringLiteral("font-size:17px;font-weight:700;color:#ffa020"));
    m_category->setWordWrap(true);
    m_risk = new QLabel;
    m_risk->setWordWrap(true);
    m_recommendation = new QLabel;
    m_recommendation->setObjectName(QStringLiteral("condutaCalculada"));
    m_recommendation->setWordWrap(true);
    m_report = new QPlainTextEdit;
    m_report->setObjectName(QStringLiteral("textoLaudo"));
    m_report->setMaximumHeight(90);
    m_report->setToolTip(QStringLiteral("Pode editar antes de copiar"));
    m_reference = new QLabel;
    m_reference->setWordWrap(true);
    m_reference->setStyleSheet(QStringLiteral("color:#9a9ea6;font-size:11px"));
    rl->addWidget(m_category);
    rl->addWidget(m_risk);
    rl->addWidget(m_recommendation);
    rl->addWidget(new QLabel(QStringLiteral("Texto para o laudo:")));
    rl->addWidget(m_report);
    rl->addWidget(m_reference);
    lay->addWidget(res);

    auto* buttons = new QHBoxLayout;
    m_useMeasure = new QPushButton(QStringLiteral("Usar última medida"));
    m_useMeasure->setObjectName(QStringLiteral("usarMedida"));
    m_useMeasure->setEnabled(false);
    m_useMeasure->setToolTip(QStringLiteral("Preenche o tamanho com a medida mais recente (distância ou bidimensional; "
                                            "para nódulo pulmonar, a média dos eixos)"));
    auto* copy = new QPushButton(QStringLiteral("Copiar para o laudo"));
    copy->setObjectName(QStringLiteral("copiarCalculo"));
    copy->setDefault(true);
    auto* close = new QPushButton(QStringLiteral("Fechar"));
    auto* toReport = new QPushButton(QStringLiteral("Inserir no laudo"));
    toReport->setObjectName(QStringLiteral("inserirNoLaudo"));
    toReport->setToolTip(QStringLiteral("Abre o laudo (Ctrl+Shift+E) e insere a frase na posição do cursor"));
    buttons->addWidget(m_useMeasure);
    buttons->addStretch(1);
    buttons->addWidget(toReport);
    buttons->addWidget(copy);
    buttons->addWidget(close);
    lay->addLayout(buttons);
    auto* note = new QLabel(QStringLiteral("Apoio à classificação; confira os critérios na publicação original. Uso não "
                                           "médico: o Natila Dicom Viewer não tem registro na ANVISA."));
    note->setWordWrap(true);
    note->setStyleSheet(QStringLiteral("color:#c8a060;font-size:11px"));
    lay->addWidget(note);

    connect(m_tabs, &QTabWidget::currentChanged, this, &CalculatorDialog::update);
    connect(m_useMeasure, &QPushButton::clicked, this, &CalculatorDialog::useMeasurement);
    connect(copy, &QPushButton::clicked, this, [this]() { QApplication::clipboard()->setText(m_report->toPlainText()); });
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    connect(toReport, &QPushButton::clicked, this, [this]() {
        if (!m_report->toPlainText().trimmed().isEmpty())
            emit insertIntoReport(m_report->toPlainText().trimmed());
    });
    update();
}

void CalculatorDialog::addPage(QWidget* w, const QString& title)
{
    m_tabs->addTab(w, title);   // os build* registram a página em m_pages, na mesma ordem das abas
    // reage a qualquer mudança nos campos da aba
    for (QComboBox* c : w->findChildren<QComboBox*>())
        connect(c, &QComboBox::currentIndexChanged, this, &CalculatorDialog::update);
    for (QDoubleSpinBox* s : w->findChildren<QDoubleSpinBox*>())
        connect(s, &QDoubleSpinBox::valueChanged, this, &CalculatorDialog::update);
    for (QSpinBox* s : w->findChildren<QSpinBox*>())
        connect(s, &QSpinBox::valueChanged, this, &CalculatorDialog::update);
    for (QCheckBox* c : w->findChildren<QCheckBox*>())
        connect(c, &QCheckBox::toggled, this, &CalculatorDialog::update);
}

calc::Result CalculatorDialog::currentResult() const
{
    const int i = m_tabs->currentIndex();
    return i >= 0 && i < m_pages.size() ? m_pages[i].compute() : calc::Result{};
}

void CalculatorDialog::update()
{
    const int i = m_tabs->currentIndex();
    if (i < 0 || i >= m_pages.size() || !m_category)
        return;
    const calc::Result r = m_pages[i].compute();
    m_category->setText(r.category);
    m_category->setStyleSheet(r.valid ? QStringLiteral("font-size:17px;font-weight:700;color:#ffa020")
                                      : QStringLiteral("font-size:14px;color:#9a9ea6"));
    m_risk->setText(r.valid && !r.risk.isEmpty() ? QStringLiteral("<b>Risco:</b> ") + r.risk.toHtmlEscaped() : QString());
    m_recommendation->setText(r.valid ? QStringLiteral("<b>Conduta sugerida:</b> ") + r.recommendation.toHtmlEscaped()
                                      : QString());
    m_report->setPlainText(r.valid ? r.reportText : QString());
    m_reference->setText(m_pages[i].reference);
    m_useMeasure->setEnabled(!m_last.empty() && m_pages[i].size);
}

void CalculatorDialog::setLastMeasurement(const std::vector<double>& d)
{
    m_last = d;
    update();
}

void CalculatorDialog::useMeasurement()
{
    const int i = m_tabs->currentIndex();
    if (m_last.empty() || i < 0 || i >= m_pages.size() || !m_pages[i].size)
        return;
    double v = m_last[0];
    if (m_last.size() >= 2)
        v = m_pages[i].sizeIsMean ? (m_last[0] + m_last[1]) / 2 : std::max(m_last[0], m_last[1]);
    m_pages[i].size->setValue(v * m_pages[i].sizeScale);
}

void CalculatorDialog::showCalculator(const QString& name)
{
    for (int i = 0; i < m_tabs->count(); ++i)
        if (m_tabs->tabText(i).compare(name, Qt::CaseInsensitive) == 0)
            m_tabs->setCurrentIndex(i);
}

// ---------------------------------------------------------------------------------------------------------------

QWidget* CalculatorDialog::buildFleischner()
{
    auto* w = new QWidget;
    auto* f = new QFormLayout(w);
    auto* type = combo<NoduleType>({{QStringLiteral("Sólido"), NoduleType::Solid},
                                    {QStringLiteral("Vidro fosco puro"), NoduleType::GroundGlass},
                                    {QStringLiteral("Parcialmente sólido"), NoduleType::PartSolid}},
                                   QStringLiteral("fleischnerTipo"));
    auto* size = sizeBox(QStringLiteral("fleischnerTamanho"));
    auto* solid = sizeBox(QStringLiteral("fleischnerSolido"));
    auto* multiple = check(QStringLiteral("Múltiplos nódulos (usar o maior ou o mais suspeito)"),
                           QStringLiteral("fleischnerMultiplos"));
    auto* risk = check(QStringLiteral("Paciente de alto risco (tabagismo, exposição, história familiar, enfisema, "
                                      "fibrose, morfologia ou localização suspeitas)"),
                       QStringLiteral("fleischnerAltoRisco"));
    risk->setStyleSheet(QStringLiteral("QCheckBox{spacing:6px}"));
    f->addRow(QStringLiteral("Tipo:"), type);
    f->addRow(QStringLiteral("Tamanho (média dos eixos):"), size);
    f->addRow(QStringLiteral("Componente sólido:"), solid);
    f->addRow(multiple);
    f->addRow(risk);
    auto* hint = new QLabel(QStringLiteral("Nódulo incidental em paciente ≥ 35 anos. Não se aplica a rastreamento de "
                                           "câncer de pulmão (use Lung-RADS), imunossuprimidos ou câncer conhecido."));
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color:#9a9ea6"));
    f->addRow(hint);
    auto sync = [=]() { solid->setEnabled(value<NoduleType>(type) == NoduleType::PartSolid); };
    connect(type, &QComboBox::currentIndexChanged, w, sync);
    sync();
    Page p;
    p.size = size;
    p.reference = QStringLiteral("MacMahon H et al. Fleischner Society 2017. Radiology 2017;284:228-243.");
    p.compute = [=]() {
        FleischnerInput in;
        in.type = value<NoduleType>(type);
        in.sizeMm = size->value();
        in.solidMm = solid->value();
        in.multiple = multiple->isChecked();
        in.highRisk = risk->isChecked();
        return fleischner(in);
    };
    m_pages.push_back(p);
    return w;
}

QWidget* CalculatorDialog::buildLungRads()
{
    auto* w = new QWidget;
    auto* f = new QFormLayout(w);
    auto* type = combo<NoduleType>({{QStringLiteral("Sólido"), NoduleType::Solid},
                                    {QStringLiteral("Parcialmente sólido"), NoduleType::PartSolid},
                                    {QStringLiteral("Vidro fosco"), NoduleType::GroundGlass}},
                                   QStringLiteral("lungTipo"));
    auto* size = sizeBox(QStringLiteral("lungTamanho"));
    auto* solid = sizeBox(QStringLiteral("lungSolido"));
    auto* status = combo<ScreenStatus>({{QStringLiteral("Exame inicial (basal)"), ScreenStatus::Baseline},
                                        {QStringLiteral("Novo"), ScreenStatus::New},
                                        {QStringLiteral("Em crescimento (> 1,5 mm em 12 meses)"), ScreenStatus::Growing},
                                        {QStringLiteral("Estável no controle"), ScreenStatus::Stable}},
                                       QStringLiteral("lungEvolucao"));
    auto* none = check(QStringLiteral("Sem nódulos"), QStringLiteral("lungSemNodulos"));
    auto* benign = check(QStringLiteral("Calcificação benigna ou gordura"), QStringLiteral("lungBenigno"));
    auto* juxta = check(QStringLiteral("Justapleural/perifissural sólido < 10 mm, liso, ovalado ou triangular"),
                        QStringLiteral("lungJustapleural"));
    auto* endo = check(QStringLiteral("Nódulo endobrônquico segmentar ou mais proximal"), QStringLiteral("lungEndo"));
    auto* incomplete = check(QStringLiteral("Incompleto: exame anterior a comparar ou achado inflamatório/infeccioso"),
                             QStringLiteral("lungIncompleto"));
    auto* suspicious = check(QStringLiteral("Características adicionais suspeitas (4X): espiculação, linfonodos..."),
                             QStringLiteral("lung4X"));
    auto* s = check(QStringLiteral("Achado significativo não relacionado (modificador S)"), QStringLiteral("lungS"));
    f->addRow(QStringLiteral("Tipo:"), type);
    f->addRow(QStringLiteral("Diâmetro médio:"), size);
    f->addRow(QStringLiteral("Componente sólido:"), solid);
    f->addRow(QStringLiteral("Evolução:"), status);
    for (QCheckBox* c : {none, benign, juxta, endo, incomplete, suspicious, s})
        f->addRow(c);
    auto sync = [=]() { solid->setEnabled(value<NoduleType>(type) == NoduleType::PartSolid); };
    connect(type, &QComboBox::currentIndexChanged, w, sync);
    sync();
    Page p;
    p.size = size;
    p.reference = QStringLiteral("ACR Lung-RADS v2022. Diâmetro médio com uma casa decimal.");
    p.compute = [=]() {
        LungRadsInput in;
        in.type = value<NoduleType>(type);
        in.sizeMm = size->value();
        in.solidMm = solid->value();
        in.status = value<ScreenStatus>(status);
        in.noNodules = none->isChecked();
        in.benignFeatures = benign->isChecked();
        in.juxtapleural = juxta->isChecked();
        in.endobronchialProximal = endo->isChecked();
        in.incomplete = incomplete->isChecked();
        in.suspiciousFeatures = suspicious->isChecked();
        in.significantOther = s->isChecked();
        return lungRads(in);
    };
    m_pages.push_back(p);
    return w;
}

QWidget* CalculatorDialog::buildTirads()
{
    auto* w = new QWidget;
    auto* f = new QFormLayout(w);
    auto* comp = combo<TrComposition>({{QStringLiteral("Cístico ou quase completamente cístico (0)"), TrComposition::Cystic},
                                       {QStringLiteral("Espongiforme (0; não soma os demais)"), TrComposition::Spongiform},
                                       {QStringLiteral("Misto cístico e sólido (1)"), TrComposition::Mixed},
                                       {QStringLiteral("Sólido ou quase completamente sólido (2)"), TrComposition::Solid}},
                                      QStringLiteral("tiradsComposicao"));
    comp->setCurrentIndex(3);
    auto* echo = combo<TrEcho>({{QStringLiteral("Anecoico (0)"), TrEcho::Anechoic},
                                {QStringLiteral("Hiperecoico ou isoecoico (1)"), TrEcho::HyperIso},
                                {QStringLiteral("Hipoecoico (2)"), TrEcho::Hypo},
                                {QStringLiteral("Muito hipoecoico (3)"), TrEcho::VeryHypo}},
                               QStringLiteral("tiradsEcogenicidade"));
    echo->setCurrentIndex(2);
    auto* shape = combo<int>({{QStringLiteral("Mais largo que alto (0)"), 0}, {QStringLiteral("Mais alto que largo (3)"), 1}},
                             QStringLiteral("tiradsForma"));
    auto* margin = combo<TrMargin>({{QStringLiteral("Lisa (0)"), TrMargin::Smooth},
                                    {QStringLiteral("Mal definida (0)"), TrMargin::IllDefined},
                                    {QStringLiteral("Lobulada ou irregular (2)"), TrMargin::Lobulated},
                                    {QStringLiteral("Extensão extratireoidiana (3)"), TrMargin::Extrathyroidal}},
                                   QStringLiteral("tiradsMargem"));
    auto* macro = check(QStringLiteral("Macrocalcificações (1)"), QStringLiteral("tiradsMacro"));
    auto* rim = check(QStringLiteral("Calcificação periférica/em anel (2)"), QStringLiteral("tiradsAnel"));
    auto* punct = check(QStringLiteral("Focos ecogênicos puntiformes (3)"), QStringLiteral("tiradsPuntiformes"));
    auto* size = sizeBox(QStringLiteral("tiradsTamanho"));
    f->addRow(QStringLiteral("Composição:"), comp);
    f->addRow(QStringLiteral("Ecogenicidade:"), echo);
    f->addRow(QStringLiteral("Forma:"), shape);
    f->addRow(QStringLiteral("Margem:"), margin);
    auto* foci = new QVBoxLayout;
    for (QCheckBox* c : {macro, rim, punct})
        foci->addWidget(c);
    f->addRow(QStringLiteral("Focos ecogênicos:"), foci);
    f->addRow(QStringLiteral("Maior dimensão:"), size);
    Page p;
    p.size = size;
    p.sizeIsMean = false;
    p.reference = QStringLiteral("Tessler FN et al. ACR TI-RADS White Paper. J Am Coll Radiol 2017;14:587-595.");
    p.compute = [=]() {
        TiradsInput in;
        in.composition = value<TrComposition>(comp);
        in.echo = value<TrEcho>(echo);
        in.tallerThanWide = shape->currentData().toInt() == 1;
        in.margin = value<TrMargin>(margin);
        in.macrocalc = macro->isChecked();
        in.rimCalc = rim->isChecked();
        in.punctate = punct->isChecked();
        in.sizeMm = size->value();
        return tirads(in);
    };
    m_pages.push_back(p);
    return w;
}

QWidget* CalculatorDialog::buildBirads()
{
    auto* w = new QWidget;
    auto* f = new QFormLayout(w);
    auto* modality = new QComboBox;
    modality->setObjectName(QStringLiteral("biradsModalidade"));
    modality->addItem(QStringLiteral("Mamografia"), QStringLiteral("MG"));
    modality->addItem(QStringLiteral("Ultrassonografia"), QStringLiteral("US"));
    modality->addItem(QStringLiteral("Ressonância magnética"), QStringLiteral("RM"));
    auto* cat = new QComboBox;
    cat->setObjectName(QStringLiteral("biradsCategoria"));
    for (const char* c : {"0", "1", "2", "3", "4A", "4B", "4C", "5", "6"})
        cat->addItem(QString::fromLatin1(c));
    cat->setCurrentIndex(2);
    auto* density = new QComboBox;
    density->setObjectName(QStringLiteral("biradsDensidade"));
    density->addItem(QStringLiteral("A: predominantemente adiposas"), QStringLiteral("a"));
    density->addItem(QStringLiteral("B: áreas esparsas de tecido fibroglandular"), QStringLiteral("b"));
    density->addItem(QStringLiteral("C: heterogeneamente densas"), QStringLiteral("c"));
    density->addItem(QStringLiteral("D: extremamente densas"), QStringLiteral("d"));
    density->addItem(QStringLiteral("Não informar"), QStringLiteral(" "));
    density->setCurrentIndex(1);
    f->addRow(QStringLiteral("Exame:"), modality);
    f->addRow(QStringLiteral("Categoria:"), cat);
    f->addRow(QStringLiteral("Composição mamária:"), density);
    auto* hint = new QLabel(QStringLiteral("0 incompleto · 1 negativo · 2 benigno · 3 provavelmente benigno · 4A/4B/4C "
                                           "suspeito (baixa, moderada, alta) · 5 altamente sugestivo · 6 malignidade "
                                           "comprovada"));
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color:#9a9ea6"));
    f->addRow(hint);
    connect(modality, &QComboBox::currentIndexChanged, w,
            [=]() { density->setEnabled(modality->currentData().toString() == QStringLiteral("MG")); });
    Page p;
    p.reference = QStringLiteral("ACR BI-RADS Atlas, 5ª edição (2013).");
    p.compute = [=]() {
        BiradsInput in;
        in.category = cat->currentText();
        in.density = density->currentData().toString().at(0);
        in.modality = modality->currentData().toString();
        return birads(in);
    };
    m_pages.push_back(p);
    return w;
}

QWidget* CalculatorDialog::buildLirads()
{
    auto* w = new QWidget;
    auto* f = new QFormLayout(w);
    auto* size = sizeBox(QStringLiteral("liradsTamanho"), QStringLiteral(" mm"), 300, 0);
    auto* aphe = check(QStringLiteral("Hiper-realce arterial não periférico (APHE)"), QStringLiteral("liradsAphe"));
    auto* wo = check(QStringLiteral("\"Washout\" não periférico"), QStringLiteral("liradsWashout"));
    auto* cap = check(QStringLiteral("Cápsula com realce"), QStringLiteral("liradsCapsula"));
    auto* gr = check(QStringLiteral("Crescimento limiar (≥ 50% em ≤ 6 meses)"), QStringLiteral("liradsCrescimento"));
    auto* am = check(QStringLiteral("Achados auxiliares a favor de malignidade"), QStringLiteral("liradsAuxMal"));
    auto* ab = check(QStringLiteral("Achados auxiliares a favor de benignidade"), QStringLiteral("liradsAuxBen"));
    auto* m = check(QStringLiteral("LR-M: aspecto em alvo ou outros achados de malignidade não-CHC"),
                    QStringLiteral("liradsM"));
    auto* tiv = check(QStringLiteral("Tumor em veia (realce de tecido mole na veia)"), QStringLiteral("liradsTiv"));
    f->addRow(QStringLiteral("Tamanho:"), size);
    auto* major = new QVBoxLayout;
    for (QCheckBox* c : {aphe, wo, cap, gr})
        major->addWidget(c);
    f->addRow(QStringLiteral("Achados maiores:"), major);
    auto* anc = new QVBoxLayout;
    for (QCheckBox* c : {am, ab})
        anc->addWidget(c);
    f->addRow(QStringLiteral("Auxiliares:"), anc);
    f->addRow(m);
    f->addRow(tiv);
    auto* hint = new QLabel(QStringLiteral("Paciente de alto risco para CHC; observação sem tratamento e sem comprovação "
                                           "histológica, que não seja definitivamente benigna (LR-1/LR-2)."));
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color:#9a9ea6"));
    f->addRow(hint);
    Page p;
    p.size = size;
    p.sizeIsMean = false;
    p.reference = QStringLiteral("ACR CT/MRI LI-RADS v2018 Core: tabela diagnóstica e achados auxiliares.");
    p.compute = [=]() {
        LiradsInput in;
        in.sizeMm = size->value();
        in.aphe = aphe->isChecked();
        in.washout = wo->isChecked();
        in.capsule = cap->isChecked();
        in.growth = gr->isChecked();
        in.ancillaryMalignancy = am->isChecked();
        in.ancillaryBenign = ab->isChecked();
        in.lrM = m->isChecked();
        in.tumorInVein = tiv->isChecked();
        return lirads(in);
    };
    m_pages.push_back(p);
    return w;
}

QWidget* CalculatorDialog::buildPirads()
{
    auto* w = new QWidget;
    auto* f = new QFormLayout(w);
    auto* zone = combo<ProstateZone>({{QStringLiteral("Periférica (difusão dominante)"), ProstateZone::Peripheral},
                                      {QStringLiteral("Transição (T2 dominante)"), ProstateZone::Transition}},
                                     QStringLiteral("piradsZona"));
    auto score = [](const QString& name) {
        auto* s = new QSpinBox;
        s->setObjectName(name);
        s->setRange(1, 5);
        return s;
    };
    auto* t2 = score(QStringLiteral("piradsT2"));
    auto* dwi = score(QStringLiteral("piradsDwi"));
    auto* dce = check(QStringLiteral("Contraste dinâmico positivo (realce focal precoce correspondente)"),
                      QStringLiteral("piradsDce"));
    f->addRow(QStringLiteral("Zona:"), zone);
    f->addRow(QStringLiteral("Escore em T2:"), t2);
    f->addRow(QStringLiteral("Escore na difusão:"), dwi);
    f->addRow(dce);
    auto* hint = new QLabel(QStringLiteral("Difusão: 1 normal · 2 hipossinal linear/difuso no ADC · 3 focal leve/moderado · "
                                           "4 focal acentuado < 1,5 cm · 5 igual ao 4 com ≥ 1,5 cm ou extensão "
                                           "extraprostática.\nZona periférica: o contraste só altera a categoria 3."));
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color:#9a9ea6"));
    f->addRow(hint);
    Page p;
    p.reference = QStringLiteral("Turkbey B et al. PI-RADS v2.1. Eur Urol 2019;76:340-351.");
    p.compute = [=]() {
        PiradsInput in;
        in.zone = value<ProstateZone>(zone);
        in.t2 = t2->value();
        in.dwi = dwi->value();
        in.dcePositive = dce->isChecked();
        return pirads(in);
    };
    m_pages.push_back(p);
    return w;
}

QWidget* CalculatorDialog::buildBosniak()
{
    auto* w = new QWidget;
    auto* f = new QFormLayout(w);
    auto* kind = combo<BosniakKind>(
        {{QStringLiteral("Cística: avaliar parede, septos e nódulos"), BosniakKind::Cystic},
         {QStringLiteral("Líquido simples homogêneo (-9 a 20 UH; líquor na RM)"), BosniakKind::HomogeneousSimple},
         {QStringLiteral("Homogênea ≥ 70 UH sem contraste"), BosniakKind::Hyperattenuating},
         {QStringLiteral("Homogênea > 20 UH sem realce (protocolo renal)"), BosniakKind::NonEnhancingHigh},
         {QStringLiteral("Homogênea de 21 a 30 UH na fase portal"), BosniakKind::PortalLow},
         {QStringLiteral("Homogênea hipoatenuante pequena demais para caracterizar"), BosniakKind::TooSmall},
         {QStringLiteral("RM: T1 homogeneamente muito hiperintensa (sem contraste)"), BosniakKind::MrT1Bright},
         {QStringLiteral("RM: T1 com saturação de gordura heterogeneamente hiperintensa"), BosniakKind::MrT1Heterogeneous}},
        QStringLiteral("bosniakTipo"));
    auto* wall = new QSpinBox;
    wall->setObjectName(QStringLiteral("bosniakParede"));
    wall->setRange(1, 20);
    wall->setValue(2);
    wall->setSuffix(QStringLiteral(" mm"));
    auto* septa = new QSpinBox;
    septa->setObjectName(QStringLiteral("bosniakSeptos"));
    septa->setRange(0, 30);
    auto* septaMm = new QSpinBox;
    septaMm->setObjectName(QStringLiteral("bosniakEspSepto"));
    septaMm->setRange(1, 20);
    septaMm->setValue(2);
    septaMm->setSuffix(QStringLiteral(" mm"));
    auto* irregular = check(QStringLiteral("Parede ou septo irregular (protrusão convexa ≤ 3 mm, margens obtusas)"),
                            QStringLiteral("bosniakIrregular"));
    auto* nodule = check(QStringLiteral("Nódulo com realce (≥ 4 mm com margens obtusas, ou qualquer tamanho com margem "
                                        "aguda)"),
                         QStringLiteral("bosniakNodulo"));
    f->addRow(QStringLiteral("Aspecto:"), kind);
    f->addRow(QStringLiteral("Espessura da parede:"), wall);
    f->addRow(QStringLiteral("Septos com realce:"), septa);
    f->addRow(QStringLiteral("Espessura dos septos:"), septaMm);
    f->addRow(irregular);
    f->addRow(nodule);
    auto sync = [=]() {
        const bool cystic = value<BosniakKind>(kind) == BosniakKind::Cystic;
        for (QWidget* x : std::initializer_list<QWidget*>{wall, septa, septaMm, irregular, nodule})
            x->setEnabled(cystic);
    };
    connect(kind, &QComboBox::currentIndexChanged, w, sync);
    sync();
    Page p;
    p.reference = QStringLiteral("Silverman SG et al. Bosniak Classification, Version 2019. Radiology 2019;292:475-488.");
    p.compute = [=]() {
        BosniakInput in;
        in.kind = value<BosniakKind>(kind);
        in.wallMm = wall->value();
        in.septa = septa->value();
        in.septaMm = septaMm->value();
        in.irregular = irregular->isChecked();
        in.nodule = nodule->isChecked();
        return bosniak(in);
    };
    m_pages.push_back(p);
    return w;
}

QWidget* CalculatorDialog::buildOrads()
{
    auto* w = new QWidget;
    auto* f = new QFormLayout(w);
    auto* lesion = combo<OradsLesion>(
        {{QStringLiteral("Folículo ou corpo lúteo (≤ 3 cm)"), OradsLesion::NormalFollicle},
         {QStringLiteral("Cisto simples"), OradsLesion::SimpleCyst},
         {QStringLiteral("Lesão benigna clássica (hemorrágico, dermoide, endometrioma, paraovariano, inclusão peritoneal, "
                         "hidrossalpinge)"),
          OradsLesion::ClassicBenign},
         {QStringLiteral("Cisto uni ou bilocular liso, não simples, sem sólido"), OradsLesion::UniBiSmooth},
         {QStringLiteral("Cisto unilocular com parede interna irregular (< 3 mm)"), OradsLesion::UniIrregular},
         {QStringLiteral("Cisto multilocular liso, sem sólido"), OradsLesion::MultiSmooth},
         {QStringLiteral("Cisto multilocular com parede/septo irregular"), OradsLesion::MultiIrregular},
         {QStringLiteral("Cisto unilocular com componente sólido"), OradsLesion::UniSolid},
         {QStringLiteral("Cisto bi ou multilocular com componente sólido"), OradsLesion::BiMultiSolid},
         {QStringLiteral("Sólida de contorno liso"), OradsLesion::SolidSmooth},
         {QStringLiteral("Sólida de contorno irregular"), OradsLesion::SolidIrregular}},
        QStringLiteral("oradsLesao"));
    lesion->setCurrentIndex(1);
    auto* size = sizeBox(QStringLiteral("oradsTamanho"), QStringLiteral(" cm"), 50, 1);
    auto* cs = new QSpinBox;
    cs->setObjectName(QStringLiteral("oradsCor"));
    cs->setRange(1, 4);
    cs->setToolTip(QStringLiteral("1 sem fluxo · 2 fluxo mínimo · 3 moderado · 4 acentuado"));
    auto* pap = new QSpinBox;
    pap->setObjectName(QStringLiteral("oradsPapilares"));
    pap->setRange(0, 20);
    auto* post = check(QStringLiteral("Pós-menopausa"), QStringLiteral("oradsPos"));
    auto* asc = check(QStringLiteral("Ascite e/ou nódulos peritoneais"), QStringLiteral("oradsAscite"));
    f->addRow(QStringLiteral("Lesão:"), lesion);
    f->addRow(QStringLiteral("Maior diâmetro:"), size);
    f->addRow(QStringLiteral("Escore de cor (1 a 4):"), cs);
    f->addRow(QStringLiteral("Projeções papilares:"), pap);
    f->addRow(post);
    f->addRow(asc);
    Page p;
    p.size = size;
    p.sizeIsMean = false;
    p.sizeScale = 0.1;
    p.reference = QStringLiteral("ACR O-RADS US v2022 Assessment Categories.");
    p.compute = [=]() {
        OradsInput in;
        in.lesion = value<OradsLesion>(lesion);
        in.sizeCm = size->value();
        in.colorScore = cs->value();
        in.papillary = pap->value();
        in.postmenopausal = post->isChecked();
        in.ascitesOrNodules = asc->isChecked();
        return orads(in);
    };
    m_pages.push_back(p);
    return w;
}

QWidget* CalculatorDialog::buildWashout()
{
    auto* w = new QWidget;
    auto* f = new QFormLayout(w);
    auto hu = [](const QString& name) {
        auto* s = sizeBox(name, QStringLiteral(" UH"), 1000, 0);
        s->setRange(-200, 1000);
        return s;
    };
    m_woHasPre = check(QStringLiteral("Tem fase sem contraste"), QStringLiteral("washoutTemPre"));
    m_woHasPre->setChecked(true);
    m_woPre = hu(QStringLiteral("washoutPre"));
    m_woPortal = hu(QStringLiteral("washoutPortal"));
    m_woDelayed = hu(QStringLiteral("washoutTardia"));
    auto* note = new QLabel(QStringLiteral("Densidade média de uma ROI no nódulo em cada fase (portal ~60-70 s e tardia de "
                                           "15 min). Em Ferramentas › Estatísticas das ROIs, selecione as três ROIs e use "
                                           "\"Washout adrenal\" para preencher."));
    note->setWordWrap(true);
    f->addRow(m_woHasPre);
    f->addRow(QStringLiteral("Sem contraste:"), m_woPre);
    f->addRow(QStringLiteral("Portal:"), m_woPortal);
    f->addRow(QStringLiteral("Tardia (15 min):"), m_woDelayed);
    f->addRow(note);
    connect(m_woHasPre, &QCheckBox::toggled, m_woPre, &QWidget::setEnabled);
    Page p;
    p.reference = QStringLiteral("Mayo-Smith WW et al. Management of Incidental Adrenal Masses (ACR). J Am Coll Radiol "
                                 "2017;14:1038-1044.");
    QDoubleSpinBox* pre = m_woPre;
    QDoubleSpinBox* portal = m_woPortal;
    QDoubleSpinBox* delayed = m_woDelayed;
    QCheckBox* hasPre = m_woHasPre;
    p.compute = [=]() {
        WashoutInput in;
        in.hasUnenhanced = hasPre->isChecked();
        in.unenhancedHu = pre->value();
        in.portalHu = portal->value();
        in.delayedHu = delayed->value();
        return adrenalWashout(in);
    };
    m_pages.push_back(p);
    return w;
}

void CalculatorDialog::setWashoutValues(double unenhanced, double portal, double delayed)
{
    showCalculator(QStringLiteral("Washout adrenal"));
    m_woHasPre->setChecked(!std::isnan(unenhanced));
    if (!std::isnan(unenhanced))
        m_woPre->setValue(unenhanced);
    m_woPortal->setValue(portal);
    m_woDelayed->setValue(delayed);
    update();
}
