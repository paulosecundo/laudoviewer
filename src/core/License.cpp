#include "License.h"
#include "LicensePublicKey.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStringList>
#include <QSysInfo>

extern "C" {
#include "monocypher.h"
}

namespace license {

namespace {

const QString kPrefix = QStringLiteral("LV1-");
constexpr int kSigSize = 64;

QByteArray payloadOf(const Info& i)
{
    const QStringList lines{QStringLiteral("1"), i.id.trimmed(), i.name.trimmed(),
                            i.issued.toString(Qt::ISODate), i.expires.toString(Qt::ISODate), i.machine.trimmed()};
    return lines.join(QLatin1Char('\n')).toUtf8();
}

QByteArray randomBytes(int n)
{
    QByteArray b(n, Qt::Uninitialized);
    QRandomGenerator* g = QRandomGenerator::system();   // gerador do sistema operacional
    for (int i = 0; i < n; ++i)
        b[i] = char(g->bounded(256));
    return b;
}

QString settingsKey(const char* k)
{
    return QStringLiteral("licenca/") + QLatin1String(k);
}

} // namespace

QString formatDate(const QDate& d)
{
    return d.isValid() ? d.toString(QStringLiteral("dd/MM/yyyy")) : QStringLiteral("—");
}

QString Check::message() const
{
    switch (status) {
    case Status::Valid:
        if (daysLeft == 0)
            return QStringLiteral("Licença de %1 válida até hoje (%2).").arg(info.name, formatDate(info.expires));
        return QStringLiteral("Licença de %1 válida até %2 (%3 dia(s)).")
            .arg(info.name, formatDate(info.expires))
            .arg(daysLeft);
    case Status::Missing:
        return QStringLiteral("Nenhuma licença ativada neste computador.");
    case Status::Malformed:
        return QStringLiteral("O texto informado não é uma chave de licença do Natila Dicom Viewer. Copie a chave inteira, "
                              "começando por LV1-.");
    case Status::BadSignature:
        return QStringLiteral("Chave de licença inválida (alterada ou não emitida pelo autor do Natila Dicom Viewer).");
    case Status::Expired:
        return QStringLiteral("A licença de %1 venceu em %2. Peça uma nova chave ao autor.")
            .arg(info.name, formatDate(info.expires));
    case Status::OtherMachine:
        return QStringLiteral("Esta licença foi emitida para outro computador (%1). O identificador deste é %2.")
            .arg(info.machine, machineId());
    case Status::ClockBack:
        return QStringLiteral("A data do computador está anterior à emissão da licença ou ao último uso do programa. "
                              "Acerte a data e a hora do Windows.");
    }
    return {};
}

bool generateKeyPair(QByteArray* secretKey, QByteArray* publicKey)
{
    QByteArray seed = randomBytes(32);
    QByteArray sk(64, Qt::Uninitialized), pk(32, Qt::Uninitialized);
    crypto_eddsa_key_pair(reinterpret_cast<uint8_t*>(sk.data()), reinterpret_cast<uint8_t*>(pk.data()),
                          reinterpret_cast<uint8_t*>(seed.data()));   // a semente é apagada pela biblioteca
    if (secretKey)
        *secretKey = sk;
    if (publicKey)
        *publicKey = pk;
    crypto_wipe(sk.data(), size_t(sk.size()));
    return true;
}

QByteArray publicKeyOf(const QByteArray& secretKey)
{
    return secretKey.size() == 64 ? secretKey.right(32) : QByteArray();
}

QString encode(const Info& info, const QByteArray& secretKey)
{
    if (secretKey.size() != 64 || !info.expires.isValid() || !info.issued.isValid())
        return {};
    const QByteArray payload = payloadOf(info);
    QByteArray sig(kSigSize, Qt::Uninitialized);
    crypto_eddsa_sign(reinterpret_cast<uint8_t*>(sig.data()), reinterpret_cast<const uint8_t*>(secretKey.constData()),
                      reinterpret_cast<const uint8_t*>(payload.constData()), size_t(payload.size()));
    return kPrefix + QString::fromLatin1((payload + sig).toBase64(QByteArray::Base64UrlEncoding |
                                                                  QByteArray::OmitTrailingEquals));
}

namespace {
Status decodeExact(const QString& rawKey, const QByteArray& publicKey, Info* info);
}

Status decode(const QString& rawKey, const QByteArray& publicKey, Info* info)
{
    // Colaram a mensagem inteira (ou o arquivo da licença): procura a chave LV1-..., que pode vir quebrada em várias
    // linhas, e junta os pedaços seguintes enquanto a assinatura não confere (o texto depois da chave fica de fora).
    const QRegularExpressionMatch m =
        QRegularExpression(QStringLiteral("LV1-[A-Za-z0-9_=-]+(\\s+[A-Za-z0-9_=-]+)*"), QRegularExpression::CaseInsensitiveOption)
            .match(rawKey);
    if (!m.hasMatch() || m.captured(0).trimmed() == rawKey.trimmed())
        return decodeExact(rawKey, publicKey, info);
    const QStringList parts = m.captured(0).split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    Status first = Status::Malformed;
    QString acc;
    for (int i = 0; i < parts.size(); ++i) {
        acc += parts[i];
        const Status st = decodeExact(acc, publicKey, info);
        if (st != Status::Malformed && st != Status::BadSignature)
            return st;
        if (i == 0 || st == Status::BadSignature)
            first = st;
    }
    return first;
}

namespace {
Status decodeExact(const QString& rawKey, const QByteArray& publicKey, Info* info)
{
    QString key = rawKey;
    key.remove(QRegularExpression(QStringLiteral("\\s")));   // tolera quebras de linha e espaços ao colar
    if (key.isEmpty())
        return Status::Missing;
    if (!key.startsWith(kPrefix, Qt::CaseInsensitive))
        return Status::Malformed;
    auto decoded = QByteArray::fromBase64Encoding(key.mid(kPrefix.size()).toLatin1(),
                                                  QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors);
    if (!decoded || decoded.decoded.size() <= kSigSize)
        return Status::Malformed;
    const QByteArray& all = decoded.decoded;
    const QByteArray payload = all.left(all.size() - kSigSize), sig = all.right(kSigSize);
    const QStringList lines = QString::fromUtf8(payload).split(QLatin1Char('\n'));
    if (lines.size() != 6 || lines[0] != QLatin1String("1"))
        return Status::Malformed;
    if (publicKey.size() != 32 ||
        crypto_eddsa_check(reinterpret_cast<const uint8_t*>(sig.constData()),
                           reinterpret_cast<const uint8_t*>(publicKey.constData()),
                           reinterpret_cast<const uint8_t*>(payload.constData()), size_t(payload.size())) != 0)
        return Status::BadSignature;
    Info i{lines[1], lines[2], QDate::fromString(lines[3], Qt::ISODate), QDate::fromString(lines[4], Qt::ISODate),
           lines[5]};
    if (!i.issued.isValid() || !i.expires.isValid())
        return Status::Malformed;
    if (info)
        *info = i;
    return Status::Valid;
}
} // namespace

Check verify(const QString& key, const QByteArray& publicKey, const QDate& today, const QString& machine,
             const QDate& lastSeenDay)
{
    Check c;
    c.status = decode(key, publicKey, &c.info);
    if (c.status != Status::Valid)
        return c;
    c.daysLeft = int(today.daysTo(c.info.expires));
    // um dia de folga para fuso horário
    if (today < c.info.issued.addDays(-1) || (lastSeenDay.isValid() && today < lastSeenDay.addDays(-1)))
        c.status = Status::ClockBack;
    else if (today > c.info.expires)
        c.status = Status::Expired;
    else if (!c.info.machine.isEmpty() && c.info.machine.compare(machine, Qt::CaseInsensitive) != 0)
        c.status = Status::OtherMachine;
    return c;
}

QString machineId()
{
    QByteArray raw = QSysInfo::machineUniqueId();   // Windows: MachineGuid; Linux: /etc/machine-id
    if (raw.isEmpty())
        raw = QSysInfo::machineHostName().toUtf8();
    raw.prepend("LaudoViewer/maquina/");
    uint8_t h[8];
    crypto_blake2b(h, sizeof h, reinterpret_cast<const uint8_t*>(raw.constData()), size_t(raw.size()));
    // 12 caracteres em base 32 sem letras ambíguas (sem I, O, 0, 1)
    static const char* alphabet = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
    quint64 v = 0;
    for (uint8_t b : h)
        v = (v << 8) | b;
    QString out;
    for (int i = 0; i < 12; ++i) {
        if (i && i % 4 == 0)
            out += QLatin1Char('-');
        out += QLatin1Char(alphabet[v & 31]);
        v >>= 5;
    }
    return out;
}

QString newLicenseId()
{
    static const char* alphabet = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
    QString s;
    for (int i = 0; i < 8; ++i)
        s += QLatin1Char(alphabet[QRandomGenerator::system()->bounded(32)]);
    return s;
}

QByteArray productionPublicKey()
{
    return QByteArray::fromHex(kProductionPublicKeyHex);
}

QString storedKey()
{
    return QSettings().value(settingsKey("chave")).toString();
}

void store(const QString& key)
{
    QSettings s;
    QString k = key;
    k.remove(QRegularExpression(QStringLiteral("\\s")));
    s.setValue(settingsKey("chave"), k);
    s.sync();
}

QDate lastSeen()
{
    return QDate::fromString(QSettings().value(settingsKey("ultimoUso")).toString(), Qt::ISODate);
}

void touch(const QDate& today)
{
    const QDate last = lastSeen();
    if (!last.isValid() || today > last) {
        QSettings s;
        s.setValue(settingsKey("ultimoUso"), today.toString(Qt::ISODate));
    }
}

QString usageNotice()
{
    return QStringLiteral(
        "AVISO DE USO NÃO MÉDICO\n\n"
        "O Natila Dicom Viewer é um programa experimental, compartilhado entre colegas para estudo, ensino e pesquisa.\n\n"
        "• Não é dispositivo médico e não tem registro na ANVISA nem em outra agência reguladora.\n"
        "• Não deve ser usado como meio de diagnóstico, para emitir laudos ou para apoiar qualquer decisão clínica. "
        "Para isso, use uma estação de trabalho ou um visualizador regularizado.\n"
        "• Medidas, volumes, valores de densidade ou de sinal, reconstruções e ferramentas automáticas (volumetria, "
        "medição de lesões, contagem de vértebras e outras) podem conter erros.\n"
        "• Quem usa o programa é responsável pelo uso que faz dele e pela proteção dos dados dos pacientes (LGPD).\n"
        "• O programa é fornecido como está, sem garantia de qualquer tipo. O autor não responde por danos "
        "decorrentes do uso.\n\n"
        "Ao instalar ou ativar o Natila Dicom Viewer, você declara que leu e concorda com este aviso.");
}

bool noticeAccepted()
{
    return QSettings().value(settingsKey("avisoAceito"), false).toBool();
}

void setNoticeAccepted(bool accepted)
{
    QSettings s;
    s.setValue(settingsKey("avisoAceito"), accepted);
    s.sync();
}

Check current()
{
    return verify(storedKey(), productionPublicKey(), QDate::currentDate(), machineId(), lastSeen());
}

bool saveSecretKeyFile(const QString& path, const QByteArray& secretKey, QString* error)
{
    if (secretKey.size() != 64) {
        if (error)
            *error = QStringLiteral("Chave privada inválida.");
        return false;
    }
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    const QString text = QStringLiteral(
                             "Natila Dicom Viewer: chave privada de licenças. NÃO COMPARTILHE este arquivo; guarde cópias "
                             "de segurança.\nQuem tiver este arquivo consegue emitir licenças.\n"
                             "privada: %1\npublica: %2\n")
                             .arg(QString::fromLatin1(secretKey.toHex()), QString::fromLatin1(publicKeyOf(secretKey).toHex()));
    f.write(text.toUtf8());
    if (!f.commit()) {
        if (error)
            *error = f.errorString();
        return false;
    }
    return true;
}

QByteArray loadSecretKeyFile(const QString& path, QString* error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error)
            *error = f.errorString();
        return {};
    }
    QByteArray sk, pk;
    QByteArray all = f.readAll();
    if (all.startsWith("\xEF\xBB\xBF"))   // salvo pelo Bloco de Notas com BOM
        all.remove(0, 3);
    for (const QByteArray& line : all.split('\n')) {
        QByteArray l = line.trimmed();
        if (l.startsWith("\xEF\xBB\xBF"))
            l.remove(0, 3);
        if (l.startsWith("privada:"))
            sk = QByteArray::fromHex(l.mid(8).trimmed());
        else if (l.startsWith("publica:"))
            pk = QByteArray::fromHex(l.mid(8).trimmed());
    }
    if (sk.size() != 64 || (!pk.isEmpty() && pk != publicKeyOf(sk))) {
        if (error)
            *error = QStringLiteral("O arquivo não contém uma chave privada do Natila Dicom Viewer válida.");
        return {};
    }
    // confere se a parte pública corresponde à privada (assina e verifica um texto qualquer)
    const QByteArray msg("teste");
    uint8_t sig[64];
    crypto_eddsa_sign(sig, reinterpret_cast<const uint8_t*>(sk.constData()),
                      reinterpret_cast<const uint8_t*>(msg.constData()), size_t(msg.size()));
    if (crypto_eddsa_check(sig, reinterpret_cast<const uint8_t*>(sk.constData()) + 32,
                           reinterpret_cast<const uint8_t*>(msg.constData()), size_t(msg.size())) != 0) {
        if (error)
            *error = QStringLiteral("Chave privada corrompida.");
        return {};
    }
    return sk;
}

QVector<Issued> loadRegistry(const QString& path, QString* error)
{
    QVector<Issued> out;
    QFile f(path);
    if (!f.exists())
        return out;
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = f.errorString();
        return out;
    }
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (pe.error != QJsonParseError::NoError) {
        if (error)
            *error = pe.errorString();
        return out;
    }
    for (const QJsonValue& v : doc.object().value(QStringLiteral("licencas")).toArray()) {
        const QJsonObject o = v.toObject();
        Issued it;
        it.info.id = o.value(QStringLiteral("id")).toString();
        it.info.name = o.value(QStringLiteral("nome")).toString();
        it.info.issued = QDate::fromString(o.value(QStringLiteral("emitida")).toString(), Qt::ISODate);
        it.info.expires = QDate::fromString(o.value(QStringLiteral("vence")).toString(), Qt::ISODate);
        it.info.machine = o.value(QStringLiteral("computador")).toString();
        it.contact = o.value(QStringLiteral("contato")).toString();
        it.note = o.value(QStringLiteral("observacao")).toString();
        it.key = o.value(QStringLiteral("chave")).toString();
        out.push_back(it);
    }
    return out;
}

bool saveRegistry(const QString& path, const QVector<Issued>& items, QString* error)
{
    QJsonArray arr;
    for (const Issued& it : items)
        arr.append(QJsonObject{{QStringLiteral("id"), it.info.id},
                               {QStringLiteral("nome"), it.info.name},
                               {QStringLiteral("emitida"), it.info.issued.toString(Qt::ISODate)},
                               {QStringLiteral("vence"), it.info.expires.toString(Qt::ISODate)},
                               {QStringLiteral("computador"), it.info.machine},
                               {QStringLiteral("contato"), it.contact},
                               {QStringLiteral("observacao"), it.note},
                               {QStringLiteral("chave"), it.key}});
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    f.write(QJsonDocument(QJsonObject{{QStringLiteral("formato"), 1}, {QStringLiteral("licencas"), arr}})
                .toJson(QJsonDocument::Indented));
    if (!f.commit()) {
        if (error)
            *error = f.errorString();
        return false;
    }
    return true;
}

QString situation(const Info& info, const QDate& today)
{
    const int d = int(today.daysTo(info.expires));
    if (d < 0)
        return -d == 1 ? QStringLiteral("Vencida ontem") : QStringLiteral("Vencida há %1 dias").arg(-d);
    if (d == 0)
        return QStringLiteral("Vence hoje");
    if (d <= 15)
        return d == 1 ? QStringLiteral("Vence amanhã") : QStringLiteral("Vence em %1 dias").arg(d);
    return QStringLiteral("Válida (%1 dias)").arg(d);
}

QString shareMessage(const Issued& it)
{
    return QStringLiteral(
               "Olá, %1!\n\n"
               "Segue sua licença do Natila Dicom Viewer, válida até %2%3.\n\n"
               "Chave de licença:\n%4\n\n"
               "Como ativar: rode o instalador e cole a chave quando ele pedir, ou abra o programa e cole a chave na "
               "janela de ativação (depois, em Ajuda › Licença e aviso de uso).\n\n"
               "Lembrete: o Natila Dicom Viewer é de uso não médico (estudo, ensino e pesquisa). Não é dispositivo médico, não "
               "tem registro na ANVISA e não deve ser usado para diagnóstico ou laudo.\n")
        .arg(it.info.name, formatDate(it.info.expires),
             it.info.machine.isEmpty() ? QString() : QStringLiteral(", só no computador %1").arg(it.info.machine),
             it.key);
}

} // namespace license
