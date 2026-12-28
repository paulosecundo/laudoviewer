#include "Report.h"

#include <QAbstractTextDocumentLayout>
#include <QBuffer>
#include <QDataStream>
#include <QDate>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPdfWriter>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextFragment>
#include <QTextImageFormat>
#include <memory>
#include <zlib.h>

namespace report {

// ---------------------------------------------------------------------------------------------- modelos e macros

QVector<Template> defaultTemplates()
{
    // Textos de exame normal, para editar. Os campos entre chaves são preenchidos com os dados do exame.
    return {
        {QStringLiteral("TC de crânio"), QStringLiteral("CT"),
         QStringLiteral("TOMOGRAFIA COMPUTADORIZADA DO CRÂNIO\n\n"
                        "TÉCNICA:\nAquisição helicoidal sem contraste intravenoso, com reconstruções multiplanares.\n\n"
                        "ANÁLISE:\nParênquima encefálico com coeficientes de atenuação preservados, sem evidências de "
                        "lesões expansivas, hemorragia ou alterações isquêmicas agudas detectáveis por este método.\n"
                        "Diferenciação córtico-subcortical preservada.\n"
                        "Sistema ventricular de dimensões e morfologia normais, centrado.\n"
                        "Cisternas da base e sulcos corticais de aspecto habitual.\n"
                        "Estruturas da linha média centradas.\n"
                        "Calota craniana íntegra.\n\n"
                        "IMPRESSÃO:\nTomografia computadorizada do crânio sem alterações significativas.")},
        {QStringLiteral("TC de tórax"), QStringLiteral("CT"),
         QStringLiteral("TOMOGRAFIA COMPUTADORIZADA DO TÓRAX\n\n"
                        "TÉCNICA:\nAquisição helicoidal com reconstruções multiplanares, em janelas para mediastino e "
                        "parênquima pulmonar.\n\n"
                        "ANÁLISE:\nParênquima pulmonar com atenuação preservada, sem nódulos, consolidações ou opacidades "
                        "em vidro fosco.\n"
                        "Vias aéreas centrais pérvias.\n"
                        "Ausência de derrame pleural ou pneumotórax.\n"
                        "Mediastino centrado, sem linfonodomegalias.\n"
                        "Coração de dimensões normais, sem derrame pericárdico.\n"
                        "Estruturas ósseas sem alterações significativas.\n"
                        "{medidas}\n\n"
                        "IMPRESSÃO:\nTomografia computadorizada do tórax sem alterações significativas.")},
        {QStringLiteral("TC de abdome total"), QStringLiteral("CT"),
         QStringLiteral("TOMOGRAFIA COMPUTADORIZADA DO ABDOME TOTAL\n\n"
                        "TÉCNICA:\nAquisição helicoidal antes e após a administração de contraste intravenoso, com "
                        "reconstruções multiplanares.\n\n"
                        "ANÁLISE:\nFígado de dimensões e contornos normais, com atenuação homogênea, sem lesões focais.\n"
                        "Vias biliares não dilatadas. Vesícula biliar de paredes finas, sem cálculos radiodensos.\n"
                        "Pâncreas, baço e adrenais sem alterações.\n"
                        "Rins de dimensões e posição normais, com realce simétrico, sem hidronefrose ou cálculos.\n"
                        "Bexiga com repleção adequada e paredes regulares.\n"
                        "Alças intestinais sem distensão ou espessamento parietal.\n"
                        "Ausência de líquido livre ou linfonodomegalias.\n"
                        "Aorta abdominal de calibre normal.\n"
                        "{medidas}\n\n"
                        "IMPRESSÃO:\nTomografia computadorizada do abdome total sem alterações significativas.")},
        {QStringLiteral("RM de crânio"), QStringLiteral("MR"),
         QStringLiteral("RESSONÂNCIA MAGNÉTICA DO CRÂNIO\n\n"
                        "TÉCNICA:\nSequências multiplanares ponderadas em T1, T2, FLAIR, difusão e suscetibilidade "
                        "magnética, antes e após contraste paramagnético.\n\n"
                        "ANÁLISE:\nParênquima encefálico com intensidade de sinal preservada, sem lesões focais.\n"
                        "Ausência de restrição à difusão.\n"
                        "Sistema ventricular de dimensões normais.\n"
                        "Sulcos corticais e cisternas de aspecto habitual.\n"
                        "Ausência de realce anômalo após o contraste.\n"
                        "Estruturas vasculares com fluxo habitual.\n\n"
                        "IMPRESSÃO:\nRessonância magnética do crânio sem alterações significativas.")},
        {QStringLiteral("US de abdome total"), QStringLiteral("US"),
         QStringLiteral("ULTRASSONOGRAFIA DO ABDOME TOTAL\n\n"
                        "ANÁLISE:\nFígado de dimensões normais, contornos regulares e ecotextura homogênea, sem lesões "
                        "focais.\n"
                        "Vesícula biliar normodistendida, de paredes finas, sem cálculos.\n"
                        "Vias biliares não dilatadas.\n"
                        "Pâncreas visualizado sem alterações.\n"
                        "Baço de dimensões e ecotextura normais.\n"
                        "Rins tópicos, de dimensões normais, com boa diferenciação córtico-medular, sem cálculos ou "
                        "hidronefrose.\n"
                        "Bexiga com repleção adequada, paredes finas e conteúdo anecoico.\n"
                        "Aorta de calibre normal. Ausência de líquido livre.\n"
                        "{medidas}\n\n"
                        "IMPRESSÃO:\nUltrassonografia do abdome total sem alterações significativas.")},
        {QStringLiteral("US de tireoide"), QStringLiteral("US"),
         QStringLiteral("ULTRASSONOGRAFIA DA TIREOIDE\n\n"
                        "ANÁLISE:\nTireoide tópica, de dimensões normais, contornos regulares e ecotextura homogênea.\n"
                        "Ausência de nódulos.\n"
                        "Vascularização habitual ao Doppler.\n"
                        "Ausência de linfonodomegalias cervicais.\n"
                        "{medidas}\n\n"
                        "IMPRESSÃO:\nUltrassonografia da tireoide sem alterações significativas.")},
        {QStringLiteral("Mamografia"), QStringLiteral("MG"),
         QStringLiteral("MAMOGRAFIA BILATERAL\n\n"
                        "TÉCNICA:\nIncidências crânio-caudais e médio-laterais oblíquas bilaterais.\n\n"
                        "ANÁLISE:\nMamas com áreas esparsas de tecido fibroglandular (padrão B).\n"
                        "Ausência de nódulos, distorções arquiteturais ou calcificações suspeitas.\n"
                        "Pele e complexos areolopapilares sem alterações.\n"
                        "Linfonodos axilares de aspecto habitual.\n\n"
                        "IMPRESSÃO:\nBI-RADS 1: negativo. Recomenda-se rastreamento de rotina.")},
        {QStringLiteral("RX de tórax"), QStringLiteral("CR/DX"),
         QStringLiteral("RADIOGRAFIA DO TÓRAX\n\n"
                        "ANÁLISE:\nCampos pulmonares com transparência preservada, sem consolidações.\n"
                        "Seios costofrênicos livres.\n"
                        "Área cardíaca dentro dos limites da normalidade.\n"
                        "Mediastino centrado.\n"
                        "Arcabouço ósseo sem alterações significativas.\n\n"
                        "IMPRESSÃO:\nRadiografia do tórax sem alterações significativas.")},
    };
}

QVector<Macro> defaultMacros()
{
    return {
        {QStringLiteral("normal"), QStringLiteral("Exame dentro dos limites da normalidade.")},
        {QStringLiteral("sas"), QStringLiteral("Sem alterações significativas.")},
        {QStringLiteral("esteatose"), QStringLiteral("Fígado com redução difusa da atenuação, compatível com esteatose.")},
        {QStringLiteral("colelitiase"), QStringLiteral("Vesícula biliar com cálculos no seu interior, sem sinais de "
                                                       "colecistite aguda.")},
        {QStringLiteral("cisto"), QStringLiteral("Cisto renal simples (Bosniak I), sem significado clínico.")},
        {QStringLiteral("ateroma"), QStringLiteral("Ateromatose aórtica calcificada.")},
        {QStringLiteral("divert"), QStringLiteral("Divertículos colônicos, sem sinais de diverticulite.")},
        {QStringLiteral("espondilo"), QStringLiteral("Alterações degenerativas da coluna, com osteófitos marginais.")},
        {QStringLiteral("correl"), QStringLiteral("Sugere-se correlação com dados clínicos e laboratoriais.")},
        {QStringLiteral("controle"), QStringLiteral("Sugere-se controle evolutivo por imagem.")},
        {QStringLiteral("anterior"), QStringLiteral("Comparativamente ao exame anterior, não há alterações "
                                                    "significativas.")},
    };
}

namespace {

QJsonArray toJson(const QVector<Template>& list)
{
    QJsonArray a;
    for (const Template& t : list)
        a.append(QJsonObject{{QStringLiteral("nome"), t.name}, {QStringLiteral("modalidade"), t.modality},
                             {QStringLiteral("texto"), t.body}});
    return a;
}

} // namespace

QVector<Template> loadTemplates()
{
    const QByteArray raw = QSettings().value(QStringLiteral("laudo/modelos")).toByteArray();
    if (raw.isEmpty())
        return defaultTemplates();
    QVector<Template> out;
    for (const QJsonValue& v : QJsonDocument::fromJson(raw).array()) {
        const QJsonObject o = v.toObject();
        out.push_back({o.value(QStringLiteral("nome")).toString(), o.value(QStringLiteral("modalidade")).toString(),
                       o.value(QStringLiteral("texto")).toString()});
    }
    return out;
}

void saveTemplates(const QVector<Template>& list)
{
    QSettings().setValue(QStringLiteral("laudo/modelos"), QJsonDocument(toJson(list)).toJson(QJsonDocument::Compact));
}

QVector<Macro> loadMacros()
{
    const QByteArray raw = QSettings().value(QStringLiteral("laudo/macros")).toByteArray();
    if (raw.isEmpty())
        return defaultMacros();
    QVector<Macro> out;
    for (const QJsonValue& v : QJsonDocument::fromJson(raw).array()) {
        const QJsonObject o = v.toObject();
        out.push_back({o.value(QStringLiteral("chave")).toString(), o.value(QStringLiteral("texto")).toString()});
    }
    return out;
}

void saveMacros(const QVector<Macro>& list)
{
    QJsonArray a;
    for (const Macro& m : list)
        a.append(QJsonObject{{QStringLiteral("chave"), m.key}, {QStringLiteral("texto"), m.text}});
    QSettings().setValue(QStringLiteral("laudo/macros"), QJsonDocument(a).toJson(QJsonDocument::Compact));
}

namespace {

QString plain(const QString& s)
{
    QString d = s.normalized(QString::NormalizationForm_D);
    d.remove(QRegularExpression(QStringLiteral("[\\x{0300}-\\x{036f}]")));
    return d.toLower();
}

} // namespace

int suggestTemplate(const QVector<Template>& list, const QString& modality, const QString& description)
{
    int best = -1, bestScore = -1;
    const QString desc = plain(description);
    for (int i = 0; i < list.size(); ++i) {
        const Template& t = list[i];
        int score = 0;
        if (!t.modality.isEmpty()) {
            if (!t.modality.split(QLatin1Char('/')).contains(modality, Qt::CaseInsensitive))
                continue;
            score += 1;
        }
        // palavras do nome do modelo que aparecem na descrição (crânio, tórax, abdome...)
        for (const QString& w : plain(t.name).split(QLatin1Char(' '), Qt::SkipEmptyParts))
            if (w.size() >= 4 && desc.contains(w))
                score += 3;
        if (score > bestScore) {
            bestScore = score;
            best = i;
        }
    }
    return best;
}

QStringList fieldNames()
{
    return {QStringLiteral("{paciente}"), QStringLiteral("{id}"),       QStringLiteral("{idade}"),
            QStringLiteral("{sexo}"),     QStringLiteral("{nascimento}"), QStringLiteral("{data_exame}"),
            QStringLiteral("{exame}"),    QStringLiteral("{modalidade}"), QStringLiteral("{instituicao}"),
            QStringLiteral("{hoje}"),     QStringLiteral("{medidas}"),   QStringLiteral("{medico}")};
}

QString fill(const QString& body, const Context& c)
{
    const QString sex = c.sex == QLatin1String("M")   ? QStringLiteral("masculino")
                        : c.sex == QLatin1String("F") ? QStringLiteral("feminino")
                                                      : c.sex;
    const QList<QPair<QString, QString>> map = {
        {QStringLiteral("{paciente}"), c.patientName},
        {QStringLiteral("{id}"), c.patientId},
        {QStringLiteral("{idade}"), c.age},
        {QStringLiteral("{sexo}"), sex},
        {QStringLiteral("{nascimento}"), c.birthDate},
        {QStringLiteral("{data_exame}"), c.studyDate},
        {QStringLiteral("{exame}"), c.studyDescription},
        {QStringLiteral("{modalidade}"), c.modality},
        {QStringLiteral("{instituicao}"), c.institution},
        {QStringLiteral("{hoje}"), QDate::currentDate().toString(QStringLiteral("dd/MM/yyyy"))},
        {QStringLiteral("{medico}"), c.physician},
    };
    QString out = body;
    // {medidas} sozinho numa linha: sai a linha inteira quando não há medidas
    if (c.measurements.trimmed().isEmpty())
        out.remove(QRegularExpression(QStringLiteral("^[ \\t]*\\{medidas\\}[ \\t]*\\n?"),
                                      QRegularExpression::MultilineOption));
    out.replace(QStringLiteral("{medidas}"), c.measurements.trimmed());
    for (const auto& kv : map)
        out.replace(kv.first, kv.second);
    return out;
}

QString toHtml(const QString& text)
{
    QStringList blocks;
    const QRegularExpression heading(QStringLiteral("^[^a-zà-ÿ]*[A-ZÀ-Þ][^a-zà-ÿ]*:?$"));
    QStringList para;
    auto flush = [&]() {
        if (!para.isEmpty())
            blocks << QStringLiteral("<p>") + para.join(QStringLiteral("<br>")) + QStringLiteral("</p>");
        para.clear();
    };
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (int i = 0; i < lines.size(); ++i) {
        const QString l = lines[i].trimmed();
        if (l.isEmpty()) {
            flush();
            continue;
        }
        if (heading.match(l).hasMatch() && l.size() >= 3) {
            flush();
            // primeiro título (nome do exame) centrado
            const bool first = blocks.isEmpty();
            blocks << QStringLiteral("<p%1><b>%2</b></p>")
                          .arg(first ? QStringLiteral(" align=\"center\"") : QString(), l.toHtmlEscaped());
            continue;
        }
        para << l.toHtmlEscaped();
    }
    flush();
    return blocks.join(QString());
}

QString expandMacro(const QVector<Macro>& macros, const QString& word)
{
    const QString key = word.startsWith(QLatin1Char('@')) ? word.mid(1) : word;
    for (const Macro& m : macros)
        if (m.key.compare(key, Qt::CaseInsensitive) == 0)
            return m.text;
    return {};
}

// ---------------------------------------------------------------------------------------------- PDF

bool writePdf(const QTextDocument& doc, const QString& path, const QStringList& header, const QString& footer,
              QString* error)
{
    QPdfWriter w(path);
    if (!w.setPageSize(QPageSize(QPageSize::A4)) ||
        !w.setPageMargins(QMarginsF(18, 15, 18, 15), QPageLayout::Millimeter)) {
        if (error)
            *error = QStringLiteral("Não foi possível configurar a página.");
        return false;
    }
    w.setResolution(300);
    w.setTitle(QStringLiteral("Laudo"));
    w.setCreator(QStringLiteral("Natila Dicom Viewer"));
    QPainter p;
    if (!p.begin(&w)) {
        if (error)
            *error = QStringLiteral("Não foi possível criar o arquivo (está aberto em outro programa?).");
        return false;
    }
    const QRectF page = w.pageLayout().paintRectPixels(w.resolution()).translated(
        -w.pageLayout().paintRectPixels(w.resolution()).topLeft());
    const double mm = w.resolution() / 25.4;

    // cabeçalho (todas as páginas)
    QTextDocument head;
    head.documentLayout()->setPaintDevice(&w);
    head.setDefaultFont(doc.defaultFont());
    head.setTextWidth(page.width());
    QString hh;
    for (int i = 0; i < header.size(); ++i)
        hh += i == 0 ? QStringLiteral("<div style=\"font-size:13pt\"><b>%1</b></div>").arg(header[i].toHtmlEscaped())
                     : QStringLiteral("<div style=\"font-size:9pt\">%1</div>").arg(header[i].toHtmlEscaped());
    head.setHtml(hh);
    const double headH = header.isEmpty() ? 0 : head.size().height() + 4 * mm;

    QFont ff = doc.defaultFont();
    ff.setPointSizeF(7.5);
    const double footH = QFontMetricsF(ff, &w).height() * 2 + 3 * mm;

    std::unique_ptr<QTextDocument> body(doc.clone());
    body->documentLayout()->setPaintDevice(&w);
    const double bodyH = page.height() - headH - footH;
    body->setPageSize(QSizeF(page.width(), bodyH));
    const int pages = std::max(1, body->pageCount());
    for (int i = 0; i < pages; ++i) {
        if (i > 0)
            w.newPage();
        if (!header.isEmpty()) {
            head.drawContents(&p);
            p.setPen(QPen(QColor(120, 120, 120), 0.3 * mm));
            p.drawLine(QPointF(0, headH - 2 * mm), QPointF(page.width(), headH - 2 * mm));
        }
        p.save();
        p.translate(0, headH - i * bodyH);
        body->drawContents(&p, QRectF(0, i * bodyH, page.width(), bodyH));
        p.restore();
        p.setFont(ff);
        p.setPen(QColor(110, 110, 110));
        const QRectF foot(0, page.height() - footH + 2 * mm, page.width(), footH - 2 * mm);
        p.drawText(foot, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, footer);
        p.drawText(foot, Qt::AlignRight | Qt::AlignBottom, QStringLiteral("Página %1 de %2").arg(i + 1).arg(pages));
    }
    p.end();
    return true;
}

// ---------------------------------------------------------------------------------------------- DOCX

namespace {

// Zip mínimo (sem compressão), suficiente para o Word e o LibreOffice
class ZipWriter {
public:
    void add(const QString& name, const QByteArray& data)
    {
        Entry e;
        e.name = name.toUtf8();
        e.crc = crc32(0L, reinterpret_cast<const Bytef*>(data.constData()), uInt(data.size()));
        e.size = quint32(data.size());
        e.offset = quint32(m_out.size());
        QDataStream s(&m_out, QIODevice::Append);
        s.setByteOrder(QDataStream::LittleEndian);
        s << quint32(0x04034b50) << quint16(20) << quint16(0x0800) << quint16(0) << m_time << m_date << e.crc << e.size
          << e.size << quint16(e.name.size()) << quint16(0);
        s.writeRawData(e.name.constData(), int(e.name.size()));
        s.writeRawData(data.constData(), int(data.size()));
        m_entries.push_back(e);
    }
    QByteArray finish()
    {
        const quint32 cdStart = quint32(m_out.size());
        QDataStream s(&m_out, QIODevice::Append);
        s.setByteOrder(QDataStream::LittleEndian);
        for (const Entry& e : m_entries) {
            s << quint32(0x02014b50) << quint16(20) << quint16(20) << quint16(0x0800) << quint16(0) << m_time << m_date
              << e.crc << e.size << e.size << quint16(e.name.size()) << quint16(0) << quint16(0) << quint16(0)
              << quint16(0) << quint32(0) << e.offset;
            s.writeRawData(e.name.constData(), int(e.name.size()));
        }
        const quint32 cdSize = quint32(m_out.size()) - cdStart;
        s << quint32(0x06054b50) << quint16(0) << quint16(0) << quint16(m_entries.size()) << quint16(m_entries.size())
          << cdSize << cdStart << quint16(0);
        return m_out;
    }
    ZipWriter()
    {
        const QDateTime now = QDateTime::currentDateTime();
        m_time = quint16((now.time().hour() << 11) | (now.time().minute() << 5) | (now.time().second() / 2));
        m_date = quint16(((now.date().year() - 1980) << 9) | (now.date().month() << 5) | now.date().day());
    }

private:
    struct Entry {
        QByteArray name;
        quint32 crc = 0, size = 0, offset = 0;
    };
    QByteArray m_out;
    QVector<Entry> m_entries;
    quint16 m_time = 0, m_date = 0;
};

QString xmlEscape(const QString& s)
{
    QString o = s.toHtmlEscaped();
    // remove caracteres de controle não permitidos em XML
    o.remove(QRegularExpression(QStringLiteral("[\\x00-\\x08\\x0B\\x0C\\x0E-\\x1F]")));
    return o;
}

QString runProps(const QTextCharFormat& f, double defaultPt)
{
    QString r;
    if (f.fontWeight() >= QFont::DemiBold)
        r += QStringLiteral("<w:b/>");
    if (f.fontItalic())
        r += QStringLiteral("<w:i/>");
    if (f.fontUnderline())
        r += QStringLiteral("<w:u w:val=\"single\"/>");
    const double pt = f.hasProperty(QTextFormat::FontPointSize) ? f.fontPointSize() : defaultPt;
    if (pt > 0)
        r += QStringLiteral("<w:sz w:val=\"%1\"/>").arg(int(std::round(pt * 2)));
    return r.isEmpty() ? QString() : QStringLiteral("<w:rPr>") + r + QStringLiteral("</w:rPr>");
}

QString textRun(const QString& text, const QString& props)
{
    QString out;
    const QStringList parts = text.split(QChar::LineSeparator);
    for (int i = 0; i < parts.size(); ++i) {
        if (i > 0)
            out += QStringLiteral("<w:r>%1<w:br/></w:r>").arg(props);
        if (!parts[i].isEmpty())
            out += QStringLiteral("<w:r>%1<w:t xml:space=\"preserve\">%2</w:t></w:r>").arg(props, xmlEscape(parts[i]));
    }
    return out;
}

QString paragraph(const QString& runs, const QString& jc = QString(), bool bottomBorder = false)
{
    QString ppr;
    if (!jc.isEmpty())
        ppr += QStringLiteral("<w:jc w:val=\"%1\"/>").arg(jc);
    if (bottomBorder)
        ppr += QStringLiteral("<w:pBdr><w:bottom w:val=\"single\" w:sz=\"6\" w:space=\"1\" w:color=\"808080\"/></w:pBdr>");
    return QStringLiteral("<w:p>%1%2</w:p>")
        .arg(ppr.isEmpty() ? QString() : QStringLiteral("<w:pPr>") + ppr + QStringLiteral("</w:pPr>"), runs);
}

} // namespace

bool writeDocx(const QTextDocument& doc, const QString& path, const QStringList& header, const QString& footer,
               QString* error)
{
    const double defaultPt = doc.defaultFont().pointSizeF() > 0 ? doc.defaultFont().pointSizeF() : 11;
    QString body;
    for (int i = 0; i < header.size(); ++i) {
        const QString props = i == 0 ? QStringLiteral("<w:rPr><w:b/><w:sz w:val=\"26\"/></w:rPr>")
                                     : QStringLiteral("<w:rPr><w:sz w:val=\"18\"/></w:rPr>");
        body += paragraph(textRun(header[i], props), QString(), i == header.size() - 1);
    }
    QVector<QPair<QString, QByteArray>> media;   // nome, PNG
    int imageId = 0;
    for (QTextBlock b = doc.begin(); b.isValid(); b = b.next()) {
        QString runs;
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment frag = it.fragment();
            if (!frag.isValid())
                continue;
            const QTextCharFormat f = frag.charFormat();
            if (f.isImageFormat()) {
                const QTextImageFormat imf = f.toImageFormat();
                QImage img = doc.resource(QTextDocument::ImageResource, QUrl(imf.name())).value<QImage>();
                if (img.isNull())
                    continue;
                ++imageId;
                QByteArray png;
                QBuffer buf(&png);
                buf.open(QIODevice::WriteOnly);
                img.save(&buf, "PNG");
                const QString name = QStringLiteral("image%1.png").arg(imageId);
                media.push_back({name, png});
                // tamanho como no editor (px a 96 ppp), limitado à largura da página (16 cm)
                double wpx = imf.width() > 0 ? imf.width() : img.width();
                double hpx = imf.height() > 0 ? imf.height() : wpx * img.height() / std::max(1, img.width());
                const double maxPx = 16.0 / 2.54 * 96;
                if (wpx > maxPx) {
                    hpx *= maxPx / wpx;
                    wpx = maxPx;
                }
                const qint64 cx = qint64(wpx * 9525), cy = qint64(hpx * 9525);
                runs += QStringLiteral(
                            "<w:r><w:drawing><wp:inline distT=\"0\" distB=\"0\" distL=\"0\" distR=\"0\">"
                            "<wp:extent cx=\"%1\" cy=\"%2\"/><wp:docPr id=\"%3\" name=\"Imagem %3\"/>"
                            "<a:graphic><a:graphicData uri=\"http://schemas.openxmlformats.org/drawingml/2006/picture\">"
                            "<pic:pic><pic:nvPicPr><pic:cNvPr id=\"%3\" name=\"%4\"/><pic:cNvPicPr/></pic:nvPicPr>"
                            "<pic:blipFill><a:blip r:embed=\"rIdImg%3\"/><a:stretch><a:fillRect/></a:stretch>"
                            "</pic:blipFill><pic:spPr><a:xfrm><a:off x=\"0\" y=\"0\"/><a:ext cx=\"%1\" cy=\"%2\"/>"
                            "</a:xfrm><a:prstGeom prst=\"rect\"><a:avLst/></a:prstGeom></pic:spPr></pic:pic>"
                            "</a:graphicData></a:graphic></wp:inline></w:drawing></w:r>")
                            .arg(cx).arg(cy).arg(imageId).arg(name);
                continue;
            }
            runs += textRun(frag.text().remove(QChar::ObjectReplacementCharacter), runProps(f, defaultPt));
        }
        const Qt::Alignment a = b.blockFormat().alignment();
        const QString jc = (a & Qt::AlignHCenter) ? QStringLiteral("center")
                           : (a & Qt::AlignRight) ? QStringLiteral("right")
                           : (a & Qt::AlignJustify) ? QStringLiteral("both")
                                                    : QString();
        body += paragraph(runs, jc);
    }

    const QString ns = QStringLiteral(
        "xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\" "
        "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\" "
        "xmlns:wp=\"http://schemas.openxmlformats.org/drawingml/2006/wordprocessingDrawing\" "
        "xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" "
        "xmlns:pic=\"http://schemas.openxmlformats.org/drawingml/2006/picture\"");
    const QString document =
        QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<w:document %1><w:body>%2"
                       "<w:sectPr><w:footerReference w:type=\"default\" r:id=\"rIdFooter\"/>"
                       "<w:pgSz w:w=\"11906\" w:h=\"16838\"/>"
                       "<w:pgMar w:top=\"851\" w:right=\"1021\" w:bottom=\"851\" w:left=\"1021\" w:header=\"425\" "
                       "w:footer=\"425\" w:gutter=\"0\"/></w:sectPr></w:body></w:document>")
            .arg(ns, body);
    const QString footerXml =
        QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<w:ftr %1>%2</w:ftr>")
            .arg(ns, paragraph(textRun(footer, QStringLiteral("<w:rPr><w:color w:val=\"6E6E6E\"/><w:sz w:val=\"15\"/>"
                                                              "</w:rPr>"))));
    const QString styles = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<w:styles xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">"
        "<w:docDefaults><w:rPrDefault><w:rPr><w:rFonts w:ascii=\"Calibri\" w:hAnsi=\"Calibri\" w:cs=\"Calibri\"/>"
        "<w:sz w:val=\"%1\"/><w:lang w:val=\"pt-BR\"/></w:rPr></w:rPrDefault>"
        "<w:pPrDefault><w:pPr><w:spacing w:after=\"120\" w:line=\"276\" w:lineRule=\"auto\"/></w:pPr></w:pPrDefault>"
        "</w:docDefaults></w:styles>").arg(int(std::round(defaultPt * 2)));
    QString rels = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rIdStyles\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" "
        "Target=\"styles.xml\"/>"
        "<Relationship Id=\"rIdFooter\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/footer\" "
        "Target=\"footer1.xml\"/>");
    for (int i = 0; i < media.size(); ++i)
        rels += QStringLiteral("<Relationship Id=\"rIdImg%1\" "
                               "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/image\" "
                               "Target=\"media/%2\"/>").arg(i + 1).arg(media[i].first);
    rels += QStringLiteral("</Relationships>");
    const QString types = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Default Extension=\"png\" ContentType=\"image/png\"/>"
        "<Override PartName=\"/word/document.xml\" "
        "ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/>"
        "<Override PartName=\"/word/styles.xml\" "
        "ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.styles+xml\"/>"
        "<Override PartName=\"/word/footer1.xml\" "
        "ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.footer+xml\"/>"
        "</Types>");
    const QString rootRels = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" "
        "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" "
        "Target=\"word/document.xml\"/></Relationships>");

    ZipWriter zip;
    zip.add(QStringLiteral("[Content_Types].xml"), types.toUtf8());
    zip.add(QStringLiteral("_rels/.rels"), rootRels.toUtf8());
    zip.add(QStringLiteral("word/document.xml"), document.toUtf8());
    zip.add(QStringLiteral("word/styles.xml"), styles.toUtf8());
    zip.add(QStringLiteral("word/footer1.xml"), footerXml.toUtf8());
    zip.add(QStringLiteral("word/_rels/document.xml.rels"), rels.toUtf8());
    for (const auto& m : media)
        zip.add(QStringLiteral("word/media/") + m.first, m.second);
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    f.write(zip.finish());
    if (!f.commit()) {
        if (error)
            *error = QStringLiteral("Não foi possível gravar o arquivo (está aberto em outro programa?).");
        return false;
    }
    return true;
}

} // namespace report
