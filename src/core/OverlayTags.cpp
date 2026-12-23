#include "OverlayTags.h"
#include "DicomUtils.h"
#include "ImageLoader.h"

#include <QDate>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QRegularExpression>
#include <cmath>
#include <cstring>

namespace overlaytags {

namespace {

constexpr quint32 kTr = 0x00180080, kTe = 0x00180081, kEffectiveTe = 0x00189082;

const Known* findKnown(quint32 key)
{
    for (const Known& k : known())
        if (k.key == key)
            return &k;
    return nullptr;
}

void addItem(DcmItem* item, const QString& charset, TagMap& out, bool nested)
{
    for (unsigned long i = 0; i < item->card(); ++i) {
        DcmElement* el = item->getElement(i);
        const DcmTag& tag = el->getTag();
        const DcmEVR vr = el->ident();
        if (vr == EVR_SQ) {
            auto* sq = static_cast<DcmSequenceOfItems*>(el);
            if (nested && sq->card() > 0)
                addItem(sq->getItem(0), charset, out, true);
            continue;
        }
        // dados binários (pixels, tabelas) e textos longos não servem para o canto da imagem
        switch (vr) {
        case EVR_OB: case EVR_OW: case EVR_OF: case EVR_OD: case EVR_ox: case EVR_UN: case EVR_PixelData: case EVR_OverlayData:
            continue;
        default:
            break;
        }
        if (el->getLength() == 0 || el->getLength() > 128 || tag.getETag() == 0)
            continue;
        OFString s;
        if (el->getOFStringArray(s).bad())
            continue;
        Value v;
        v.text = (charset.contains(QLatin1String("192")) ? QString::fromUtf8(s.c_str()) : QString::fromLatin1(s.c_str())).trimmed();
        if (v.text.isEmpty())
            continue;
        const char* name = DcmVR(vr).getValidVRName();
        if (name && std::strlen(name) >= 2) {
            v.vr[0] = name[0];
            v.vr[1] = name[1];
        }
        out.insert(quint32(tag.getGTag()) << 16 | tag.getETag(), v);
    }
}

QString formatOne(const QString& s, const char* vr)
{
    const QLocale br(QLocale::Portuguese, QLocale::Brazil);
    if (!std::strcmp(vr, "TM")) {
        QString d = s.section(QLatin1Char('.'), 0, 0);
        d.remove(QLatin1Char(':'));
        if (d.size() >= 6)
            return d.mid(0, 2) + QLatin1Char(':') + d.mid(2, 2) + QLatin1Char(':') + d.mid(4, 2);
        return d.size() == 4 ? d.mid(0, 2) + QLatin1Char(':') + d.mid(2, 2) : s;
    }
    if (!std::strcmp(vr, "DA")) {
        const QDate d = QDate::fromString(s, QStringLiteral("yyyyMMdd"));
        return d.isValid() ? d.toString(QStringLiteral("dd/MM/yyyy")) : s;
    }
    if (!std::strcmp(vr, "PN"))
        return dicomutil::formatPersonName(s);
    if (!std::strcmp(vr, "DS") || !std::strcmp(vr, "FD") || !std::strcmp(vr, "FL")) {
        bool ok = false;
        const double v = s.toDouble(&ok);
        if (!ok)
            return s;
        if (v != 0 && std::abs(v) < 0.001)
            return br.toString(v, 'g', 3);
        QString t = br.toString(v, 'f', 3);
        while (t.endsWith(QLatin1Char('0')))
            t.chop(1);
        if (t.endsWith(QLatin1Char(',')))
            t.chop(1);
        return t;
    }
    return s;
}

} // namespace

const std::vector<Known>& known()
{
    const auto q = [](const char* s) { return QString::fromUtf8(s); };
    static const std::vector<Known> list = {
        {kTr, q("RepetitionTime"), q("Tempo de repetição"), q("TR"), q("ms")},
        {kTe, q("EchoTime"), q("Tempo de eco"), q("TE"), q("ms")},
        {0x00180082, q("InversionTime"), q("Tempo de inversão"), q("TI"), q("ms")},
        {0x00080031, q("SeriesTime"), q("Hora da série"), q("Hora da série"), q("")},
        {0x00180088, q("SpacingBetweenSlices"), q("Espaçamento entre cortes"), q("Espaç. entre cortes"), q("mm")},
        {0x00180050, q("SliceThickness"), q("Espessura do corte"), q("Espessura"), q("mm")},
        {0x00181314, q("FlipAngle"), q("Ângulo de inclinação"), q("Flip"), q("°")},
        {0x00180087, q("MagneticFieldStrength"), q("Campo magnético"), q("Campo"), q("T")},
        {0x00189087, q("DiffusionBValue"), q("Valor de b da difusão"), q("b"), q("s/mm²")},
        {0x00180091, q("EchoTrainLength"), q("Trem de ecos"), q("ETL"), q("")},
        {0x00180083, q("NumberOfAverages"), q("Número de aquisições"), q("NEX"), q("")},
        {0x00180095, q("PixelBandwidth"), q("Largura de banda por pixel"), q("Banda"), q("Hz/px")},
        {0x00180024, q("SequenceName"), q("Nome da sequência"), q("Sequência"), q("")},
        {0x00180020, q("ScanningSequence"), q("Tipo de sequência"), q("Tipo"), q("")},
        {0x00180023, q("MRAcquisitionType"), q("Aquisição 2D ou 3D"), q("Aquisição"), q("")},
        {0x00181250, q("ReceiveCoilName"), q("Bobina"), q("Bobina"), q("")},
        {0x00181030, q("ProtocolName"), q("Protocolo"), q("Protocolo"), q("")},
        {0x00180015, q("BodyPartExamined"), q("Região do corpo"), q("Região"), q("")},
        {0x00185100, q("PatientPosition"), q("Posição do paciente no aparelho"), q("Posição"), q("")},
        {0x00180010, q("ContrastBolusAgent"), q("Contraste"), q("Contraste"), q("")},
        {0x00180060, q("KVP"), q("Quilovoltagem"), q("kV"), q("")},
        {0x00181151, q("XRayTubeCurrent"), q("Corrente do tubo"), q("mA"), q("")},
        {0x00181152, q("Exposure"), q("Exposição"), q("mAs"), q("")},
        {0x00181150, q("ExposureTime"), q("Tempo de exposição"), q("Tempo"), q("ms")},
        {0x00181210, q("ConvolutionKernel"), q("Filtro de reconstrução"), q("Filtro"), q("")},
        {0x00189311, q("SpiralPitchFactor"), q("Pitch"), q("Pitch"), q("")},
        {0x00180090, q("DataCollectionDiameter"), q("Campo de aquisição"), q("SFOV"), q("mm")},
        {0x00181100, q("ReconstructionDiameter"), q("Campo de reconstrução"), q("DFOV"), q("mm")},
        {0x001811A0, q("BodyPartThickness"), q("Espessura da mama comprimida"), q("Compressão"), q("mm")},
        {0x001811A2, q("CompressionForce"), q("Força de compressão"), q("Força"), q("N")},
        {0x00080021, q("SeriesDate"), q("Data da série"), q("Data da série"), q("")},
        {0x00080032, q("AcquisitionTime"), q("Hora da aquisição"), q("Aquisição"), q("")},
        {0x00080033, q("ContentTime"), q("Hora da imagem"), q("Hora"), q("")},
        {0x00280030, q("PixelSpacing"), q("Tamanho do pixel"), q("Pixel"), q("mm")},
        {0x00080070, q("Manufacturer"), q("Fabricante"), q("Fabricante"), q("")},
        {0x00081090, q("ManufacturerModelName"), q("Modelo do aparelho"), q("Aparelho"), q("")},
        {0x00081010, q("StationName"), q("Nome da estação"), q("Estação"), q("")},
        {0x00080050, q("AccessionNumber"), q("Número do pedido"), q("Pedido"), q("")},
        {0x00080090, q("ReferringPhysicianName"), q("Médico solicitante"), q("Solicitante"), q("")},
        {0x00081070, q("OperatorsName"), q("Operador"), q("Operador"), q("")},
        {0x00101030, q("PatientWeight"), q("Peso do paciente"), q("Peso"), q("kg")},
    };
    return list;
}

const std::vector<Builtin>& builtins()
{
    const auto q = [](const char* s) { return QString::fromUtf8(s); };
    static const std::vector<Builtin> list = {
        {q("nome"), q("Nome do paciente")},     {q("id"), q("ID do paciente")},
        {q("demografia"), q("Nascimento, idade e sexo")}, {q("dataEstudo"), q("Data e hora do exame")},
        {q("descricaoEstudo"), q("Descrição do exame")},  {q("serie"), q("Número e nome da série")},
        {q("modalidade"), q("Modalidade")},     {q("imagem"), q("Número da imagem")},
        {q("espessura"), q("Espessura")},       {q("posicao"), q("Posição do corte")},
        {q("instituicao"), q("Instituição")},   {q("janela"), q("Janela (WL e WW)")},
        {q("zoom"), q("Zoom")},                 {q("matriz"), q("Matriz")},
    };
    return list;
}

std::vector<OverlayTag> defaults()
{
    return {make(kTr, BottomLeft), make(kTe, BottomLeft), make(0x00080031, TopRight), make(0x00180088, TopRight)};
}

OverlayTag make(quint32 key, int corner)
{
    const Known* k = findKnown(key);
    return {key, corner, k ? k->label : keyName(key)};
}

QString keyText(quint32 key)
{
    return QString::asprintf("(%04X,%04X)", key >> 16, key & 0xFFFF);
}

QString keyName(quint32 key)
{
    if (const Known* k = findKnown(key))
        return k->name;
    DcmTag tag(Uint16(key >> 16), Uint16(key & 0xFFFF));
    const QString name = QString::fromLatin1(tag.getTagName());
    return name.isEmpty() || name.startsWith(QLatin1String("Unknown")) ? keyText(key) : name;
}

bool parseKey(const QString& text, quint32* key)
{
    static const QRegularExpression hex(QStringLiteral("^\\s*\\(?\\s*([0-9A-Fa-f]{4})\\s*,?\\s*([0-9A-Fa-f]{4})\\s*\\)?\\s*$"));
    if (const auto m = hex.match(text); m.hasMatch()) {
        *key = m.captured(1).toUInt(nullptr, 16) << 16 | m.captured(2).toUInt(nullptr, 16);
        return true;
    }
    const QString name = text.trimmed();
    if (name.isEmpty())
        return false;
    for (const Known& k : known())
        if (!name.compare(k.name, Qt::CaseInsensitive) || !name.compare(k.description, Qt::CaseInsensitive)) {
            *key = k.key;
            return true;
        }
    DcmTag tag;
    if (DcmTag::findTagFromName(name.toLatin1().constData(), tag).bad())
        return false;
    *key = quint32(tag.getGTag()) << 16 | tag.getETag();
    return true;
}

std::shared_ptr<const TagMap> collect(DcmItem* ds)
{
    auto out = std::make_shared<TagMap>();
    if (ds)
        addItem(ds, dicomutil::getString(ds, DCM_SpecificCharacterSet), *out, false);
    return out;
}

std::shared_ptr<const TagMap> collectGroup(DcmItem* group, const QString& charset, const TagMap* base)
{
    auto out = base ? std::make_shared<TagMap>(*base) : std::make_shared<TagMap>();
    if (group)
        addItem(group, charset, *out, true);
    return out;
}

QString format(quint32 key, const Value& v)
{
    QStringList parts;
    for (const QString& s : v.text.split(QLatin1Char('\\')))
        parts << formatOne(s.trimmed(), v.vr);
    QString t = parts.join(QStringLiteral(" / "));
    if (const Known* k = findKnown(key); k && !k->unit.isEmpty() && !t.isEmpty())
        t += (k->unit == QStringLiteral("°") ? QString() : QStringLiteral(" ")) + k->unit;
    return t;
}

bool isTechnical(quint32 key)
{
    const quint32 group = key >> 16;
    if (group == 0x0018)   // fora: número de série do aparelho e comentários da aquisição
        return key != 0x00181000 && key != 0x00184000;
    if (group == 0x0020)
        return key != 0x00200010 && key != 0x00204000;
    if (group == 0x0008)
        return (key >= 0x00080020 && key <= 0x00080033) || key == 0x00080060 || key == 0x00080070 || key == 0x00081090;
    return group == 0x0028 || group == 0x0054;
}

QString line(const OverlayTag& t, const LoadedImage& img, bool hidePatient, bool derived)
{
    if (hidePatient && !isTechnical(t.key))
        return {};
    // Calculadas (ADC, subtração, mapas) herdam os dados da imagem de origem: o valor de b dela não vale aqui
    if (derived && (t.key == 0x00189087 || (t.key >> 16) % 2 == 1))
        return {};
    const auto find = [&](quint32 key) -> const Value* {
        for (const TagMap* m : {img.frameTags.get(), img.tags.get()})
            if (m)
                if (const auto it = m->constFind(key); it != m->constEnd())
                    return &*it;
        return nullptr;
    };
    const Value* v = find(t.key);
    if (!v && t.key == kTe)   // Enhanced: o tempo de eco tem outra TAG
        v = find(kEffectiveTe);
    if (!v)
        return {};
    const QString text = format(t.key, *v);
    if (text.isEmpty())
        return {};
    return t.label.trimmed().isEmpty() ? text : t.label.trimmed() + QStringLiteral(": ") + text;
}

QString toJson(const std::vector<OverlayTag>& tags)
{
    QJsonArray a;
    for (const OverlayTag& t : tags)
        a.append(QJsonObject{{QStringLiteral("tag"), keyText(t.key)}, {QStringLiteral("canto"), t.corner}, {QStringLiteral("rotulo"), t.label}});
    return QString::fromUtf8(QJsonDocument(a).toJson(QJsonDocument::Compact));
}

std::vector<OverlayTag> fromJson(const QString& json)
{
    const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
    if (!doc.isArray())
        return defaults();
    std::vector<OverlayTag> out;
    for (const QJsonValue& v : doc.array()) {
        OverlayTag t;
        if (parseKey(v[QStringLiteral("tag")].toString(), &t.key)) {
            t.corner = qBound(0, v[QStringLiteral("canto")].toInt(TopRight), 3);
            t.label = v[QStringLiteral("rotulo")].toString();
            out.push_back(t);
        }
    }
    return out;
}

} // namespace overlaytags
