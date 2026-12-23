#pragma once
#include <QHash>
#include <QString>
#include <QStringList>
#include <memory>
#include <vector>

class DcmItem;
struct LoadedImage;

// TAGS DICOM escolhidas pelo usuário para os cantos da imagem.
// Ao abrir um arquivo, os valores curtos de todas as TAGS ficam guardados na imagem (LoadedImage::tags), então mudar a
// escolha não exige ler o arquivo de novo.
namespace overlaytags {

enum Corner { TopLeft, TopRight, BottomLeft, BottomRight };

struct Value {
    QString text;     // como está no arquivo; vários valores separados por "\"
    char vr[3] = {};  // "DS", "TM"...
};
using TagMap = QHash<quint32, Value>;   // chave: grupo << 16 | elemento

struct OverlayTag {
    quint32 key = 0;
    int corner = TopRight;
    QString label;    // vazio = só o valor
    bool operator==(const OverlayTag& o) const { return key == o.key && corner == o.corner && label == o.label; }
};

// TAGS comuns, com nome em português, rótulo sugerido e unidade
struct Known {
    quint32 key;
    QString name, description, label, unit;
};
const std::vector<Known>& known();

// Padrão: TR e TE embaixo à esquerda; hora da série e espaçamento entre cortes em cima à direita
std::vector<OverlayTag> defaults();
OverlayTag make(quint32 key, int corner = TopRight);   // com o rótulo sugerido

// Textos próprios do programa que podem ser desligados: id e nome
struct Builtin {
    QString id, name;
};
const std::vector<Builtin>& builtins();

QString keyText(quint32 key);              // "(0018,0080)"
QString keyName(quint32 key);              // "RepetitionTime"
bool parseKey(const QString& text, quint32* key);   // "0018,0080", "(0018,0080)", "00180080" ou "RepetitionTime"

// Valores curtos do nível principal do arquivo
std::shared_ptr<const TagMap> collect(DcmItem* dataset);
// Enhanced: valores de um "functional group" (com os macros internos), somados aos de base
std::shared_ptr<const TagMap> collectGroup(DcmItem* group, const QString& charset, const TagMap* base = nullptr);

QString format(quint32 key, const Value& v);   // datas, horas, vírgula decimal e unidade
// "TR: 4.500 ms"; vazio se a imagem não tiver a TAG. hidePatient: só TAGS técnicas. derived: imagem calculada
QString line(const OverlayTag& t, const LoadedImage& img, bool hidePatient, bool derived);
bool isTechnical(quint32 key);             // não identifica paciente, profissional nem instituição

QString toJson(const std::vector<OverlayTag>& tags);
std::vector<OverlayTag> fromJson(const QString& json);

} // namespace overlaytags
