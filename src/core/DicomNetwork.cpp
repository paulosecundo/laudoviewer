#include "DicomNetwork.h"
#include <QNetworkInterface>
#include <QHostAddress>
#include "Jpeg2000.h"
#include "DicomUtils.h"

#include <QSet>

#include "dcmtk/dcmnet/scp.h"
#include "dcmtk/dcmnet/scu.h"
#include "dcmtk/dcmnet/dstorscu.h"

using namespace dicomutil;

static OFString ofs(const QString& s)
{
    return OFString(s.toLatin1().constData());
}

static OFList<OFString> uncompressedSyntaxes()
{
    OFList<OFString> l;
    l.push_back(UID_LittleEndianExplicitTransferSyntax);
    l.push_back(UID_BigEndianExplicitTransferSyntax);
    l.push_back(UID_LittleEndianImplicitTransferSyntax);
    return l;
}

QStringList dicomnet::acceptedTransferSyntaxes()
{
    // Ordem de preferência: sem perda e comprimido primeiro (economiza disco), depois sem compressão,
    // por último os com perda (só escolhidos se o remetente não oferecer outra coisa).
    QStringList l = {QStringLiteral(UID_JPEGLSLosslessTransferSyntax),
                     QStringLiteral(UID_JPEGProcess14SV1TransferSyntax),
                     QStringLiteral(UID_JPEGProcess14TransferSyntax),
                     QStringLiteral(UID_RLELosslessTransferSyntax)};
    const QStringList jp2 = j2k::supportedSyntaxes();
    // JPEG 2000 sem perda (Part 1, e HTJ2K sem perda se o DCMTK conhecer)
    for (const char* uid : {"1.2.840.10008.1.2.4.90", "1.2.840.10008.1.2.4.201", "1.2.840.10008.1.2.4.202"})
        if (jp2.contains(QLatin1String(uid)))
            l << QString::fromLatin1(uid);
    l << QStringLiteral(UID_LittleEndianExplicitTransferSyntax) << QStringLiteral(UID_BigEndianExplicitTransferSyntax)
      << QStringLiteral(UID_LittleEndianImplicitTransferSyntax) << QStringLiteral(UID_JPEGLSLossyTransferSyntax)
      << QStringLiteral(UID_JPEGProcess1TransferSyntax) << QStringLiteral(UID_JPEGProcess2_4TransferSyntax);
    for (const char* uid : {"1.2.840.10008.1.2.4.91", "1.2.840.10008.1.2.4.203"})
        if (jp2.contains(QLatin1String(uid)))
            l << QString::fromLatin1(uid);
    return l;
}

// Todos os formatos aceitos, sem compressão primeiro (para contextos que oferecem vários formatos de uma vez)
static OFList<OFString> uncompressedFirstList()
{
    OFList<OFString> l = uncompressedSyntaxes();
    for (const QString& t : dicomnet::acceptedTransferSyntaxes())
        if (t != QLatin1String(UID_LittleEndianExplicitTransferSyntax) && t != QLatin1String(UID_BigEndianExplicitTransferSyntax)
            && t != QLatin1String(UID_LittleEndianImplicitTransferSyntax))
            l.push_back(ofs(t));
    return l;
}

static void configureScu(DcmSCU& scu, const QString& localAe, const DicomNode& node, int timeoutSec)
{
    scu.setAETitle(ofs(localAe));
    scu.setPeerAETitle(ofs(node.aeTitle));
    scu.setPeerHostName(ofs(node.host));
    scu.setPeerPort(Uint16(node.port));
    scu.setACSETimeout(Uint32(timeoutSec));
    scu.setDIMSEBlockingMode(DIMSE_NONBLOCKING);
    scu.setDIMSETimeout(Uint32(std::max(timeoutSec, 60)));
    scu.setMaxReceivePDULength(ASC_DEFAULTMAXPDU);
}

static bool connectScu(DcmSCU& scu, QString* error)
{
    OFCondition c = scu.initNetwork();
    if (c.good())
        c = scu.negotiateAssociation();
    if (c.bad()) {
        if (error)
            *error = QStringLiteral("Falha ao conectar: %1").arg(QString::fromLatin1(c.text()));
        return false;
    }
    return true;
}

bool dicomnet::echo(const QString& localAe, const DicomNode& node, QString* error, int timeoutSec)
{
    DcmSCU scu;
    configureScu(scu, localAe, node, timeoutSec);
    scu.addPresentationContext(UID_VerificationSOPClass, uncompressedSyntaxes());
    if (!connectScu(scu, error))
        return false;
    const OFCondition c = scu.sendECHORequest(0);
    scu.releaseAssociation();
    if (c.bad() && error)
        *error = QStringLiteral("Sem resposta ao C-ECHO: %1").arg(QString::fromLatin1(c.text()));
    return c.good();
}

static QString pnWildcard(const QString& name)
{
    // Letras acentuadas viram curinga: cada PACS codifica acentos de um jeito (Latin-1, UTF-8 ou sem acento)
    QString n;
    for (QChar c : name.trimmed().toUpper()) {
        const QChar out = c.unicode() > 127 || c == QLatin1Char(' ') || c == QLatin1Char('^') ? QLatin1Char('*') : c;
        if (!(out == QLatin1Char('*') && n.endsWith(QLatin1Char('*'))))
            n += out;
    }
    if (n.isEmpty())
        return {};
    if (!n.startsWith(QLatin1Char('*')))
        n.prepend(QLatin1Char('*'));
    if (!n.endsWith(QLatin1Char('*')))
        n.append(QLatin1Char('*'));
    return n;
}

std::vector<StudyRow> dicomnet::findStudies(const QString& localAe, const DicomNode& node, const StudyQuery& qy,
                                            QString* error)
{
    std::vector<StudyRow> out;
    DcmSCU scu;
    configureScu(scu, localAe, node, 15);
    scu.addPresentationContext(UID_FINDStudyRootQueryRetrieveInformationModel, uncompressedSyntaxes());
    if (!connectScu(scu, error))
        return out;
    const T_ASC_PresentationContextID pc = scu.findPresentationContextID(UID_FINDStudyRootQueryRetrieveInformationModel, "");
    if (pc == 0) {
        if (error)
            *error = QStringLiteral("O PACS não aceitou a consulta (Study Root C-FIND)");
        scu.releaseAssociation();
        return out;
    }
    DcmDataset keys;
    keys.putAndInsertString(DCM_QueryRetrieveLevel, "STUDY");
    keys.putAndInsertString(DCM_PatientName, pnWildcard(qy.patientName).toLatin1().constData());
    keys.putAndInsertString(DCM_PatientID, ofs(qy.patientId.trimmed()).c_str());
    QString range;
    if (qy.from.isValid() || qy.to.isValid())
        range = (qy.from.isValid() ? qy.from.toString(QStringLiteral("yyyyMMdd")) : QString()) + QLatin1Char('-')
                + (qy.to.isValid() ? qy.to.toString(QStringLiteral("yyyyMMdd")) : QString());
    if (qy.from.isValid() && qy.to.isValid() && qy.from == qy.to)
        range = qy.from.toString(QStringLiteral("yyyyMMdd"));
    keys.putAndInsertString(DCM_StudyDate, ofs(range).c_str());
    keys.putAndInsertString(DCM_ModalitiesInStudy, ofs(qy.modality).c_str());
    keys.putAndInsertString(DCM_AccessionNumber, "");
    for (const DcmTagKey& t : {DCM_StudyInstanceUID, DCM_StudyTime, DCM_StudyDescription, DCM_PatientBirthDate,
                               DCM_PatientSex, DCM_InstitutionName, DCM_NumberOfStudyRelatedSeries,
                               DCM_NumberOfStudyRelatedInstances, DCM_SpecificCharacterSet})
        keys.insertEmptyElement(t);

    OFList<QRResponse*> responses;
    const OFCondition c = scu.sendFINDRequest(pc, &keys, &responses);
    for (QRResponse* r : responses) {
        if (r->m_dataset && DICOM_PENDING_STATUS(r->m_status)) {
            DcmDataset* ds = r->m_dataset;
            const QString cs = getString(ds, DCM_SpecificCharacterSet);
            StudyRow row;
            row.studyUid = getString(ds, DCM_StudyInstanceUID);
            row.patientName = formatPersonName(getString(ds, DCM_PatientName, cs));
            row.patientId = getString(ds, DCM_PatientID, cs);
            row.birthDate = getString(ds, DCM_PatientBirthDate);
            row.sex = getString(ds, DCM_PatientSex);
            row.studyDate = getString(ds, DCM_StudyDate);
            row.studyTime = getString(ds, DCM_StudyTime);
            row.description = getString(ds, DCM_StudyDescription, cs);
            row.accession = getString(ds, DCM_AccessionNumber, cs);
            row.institution = getString(ds, DCM_InstitutionName, cs);
            row.modalities = getString(ds, DCM_ModalitiesInStudy).replace(QLatin1Char('\\'), QLatin1Char('/'));
            row.numSeries = getInt(ds, DCM_NumberOfStudyRelatedSeries);
            row.numImages = getInt(ds, DCM_NumberOfStudyRelatedInstances);
            row.source = node.name.isEmpty() ? node.aeTitle : node.name;
            if (!row.studyUid.isEmpty())
                out.push_back(row);
        }
        delete r;
    }
    scu.releaseAssociation();
    if (c.bad() && error)
        *error = QStringLiteral("Erro na consulta: %1").arg(QString::fromLatin1(c.text()));
    std::sort(out.begin(), out.end(), [](const StudyRow& a, const StudyRow& b) {
        return a.studyDate + a.studyTime > b.studyDate + b.studyTime;
    });
    if (int(out.size()) > qy.limit)
        out.resize(size_t(qy.limit));
    return out;
}

namespace {

// SCU que acompanha o progresso e grava as imagens recebidas por C-GET no banco
class RetrieveScu : public DcmSCU {
public:
    StudyDatabase* db = nullptr;
    dicomnet::RetrieveProgress* progress = nullptr;
    QString source;
    bool cancelSent = false;
    int storeFailures = 0;
    QString lastStoreError;

    void track(T_ASC_PresentationContextID pc, RetrieveResponse* r)
    {
        if (!progress)
            return;
        progress->completed = r->m_numberOfCompletedSubops;
        progress->remaining = r->m_numberOfRemainingSubops;
        progress->failed = r->m_numberOfFailedSubops;
        progress->warning = r->m_numberOfWarningSubops;
        if (progress->cancel && !cancelSent) {
            sendCANCELRequest(pc);
            cancelSent = true;
        }
    }

    OFCondition handleMOVEResponse(const T_ASC_PresentationContextID pc, RetrieveResponse* r, OFBool& wait) override
    {
        track(pc, r);
        return DcmSCU::handleMOVEResponse(pc, r, wait);
    }

    OFCondition handleCGETResponse(const T_ASC_PresentationContextID pc, RetrieveResponse* r, OFBool& cont) override
    {
        track(pc, r);
        return DcmSCU::handleCGETResponse(pc, r, cont);
    }

    OFCondition handleSTORERequest(const T_ASC_PresentationContextID, DcmDataset* ds, OFBool& cont,
                                   Uint16& status) override
    {
        cont = OFTrue;
        status = STATUS_STORE_Refused_OutOfResources;
        QString err;
        if (ds && db && !db->storeDataset(ds, source, &err).isEmpty()) {
            status = STATUS_Success;
        } else {
            ++storeFailures;
            lastStoreError = err.isEmpty() ? QStringLiteral("falha ao gravar no banco") : err;
        }
        delete ds;
        return EC_Normal;
    }
};

} // namespace

QStringList dicomnet::transferSyntaxNames()
{
    return {QStringLiteral("Automático"), QStringLiteral("Explicit VR Little Endian"),
            QStringLiteral("Implicit VR Little Endian"), QStringLiteral("JPEG sem perda")};
}

namespace {

// Tipos de imagem mais comuns: no modo automático cada um ganha contextos separados (sem compressão, comprimido sem
// perda, comprimido com perda). Assim o PACS acha sempre um contexto com o formato em que guardou a imagem ou, se não
// tiver esse, converte para sem compressão. Um contexto único com todos os formatos deixa o PACS escolher uma
// compressão que ele não sabe gerar, e as imagens falham.
const char* const kMainImageClasses[] = {
    UID_CTImageStorage, UID_EnhancedCTImageStorage, UID_LegacyConvertedEnhancedCTImageStorage, UID_MRImageStorage,
    UID_EnhancedMRImageStorage, UID_LegacyConvertedEnhancedMRImageStorage, UID_ComputedRadiographyImageStorage,
    UID_DigitalXRayImageStorageForPresentation, UID_DigitalXRayImageStorageForProcessing,
    UID_DigitalMammographyXRayImageStorageForPresentation, UID_DigitalMammographyXRayImageStorageForProcessing,
    UID_BreastTomosynthesisImageStorage, UID_UltrasoundImageStorage, UID_UltrasoundMultiframeImageStorage,
    UID_SecondaryCaptureImageStorage, UID_MultiframeGrayscaleByteSecondaryCaptureImageStorage,
    UID_MultiframeGrayscaleWordSecondaryCaptureImageStorage, UID_MultiframeTrueColorSecondaryCaptureImageStorage,
    UID_NuclearMedicineImageStorage, UID_PositronEmissionTomographyImageStorage, UID_XRayAngiographicImageStorage,
    UID_XRayRadiofluoroscopicImageStorage, UID_EnhancedXAImageStorage, UID_VLPhotographicImageStorage};

// Documentos sem pixels: só sem compressão
const char* const kDocumentClasses[] = {
    UID_BasicTextSRStorage, UID_EnhancedSRStorage, UID_ComprehensiveSRStorage, UID_XRayRadiationDoseSRStorage,
    UID_KeyObjectSelectionDocumentStorage, UID_GrayscaleSoftcopyPresentationStateStorage, UID_EncapsulatedPDFStorage};

OFList<OFString> syntaxList(std::initializer_list<const char*> uids)
{
    OFList<OFString> l;
    for (const char* u : uids)
        l.push_back(u);
    return l;
}

OFList<OFString> losslessSyntaxes()
{
    OFList<OFString> l = syntaxList({UID_JPEGProcess14SV1TransferSyntax, UID_JPEGProcess14TransferSyntax,
                                     UID_JPEGLSLosslessTransferSyntax, UID_RLELosslessTransferSyntax});
    const QStringList jp2 = j2k::supportedSyntaxes();
    for (const char* uid : {"1.2.840.10008.1.2.4.90", "1.2.840.10008.1.2.4.201", "1.2.840.10008.1.2.4.202"})
        if (jp2.contains(QLatin1String(uid)))
            l.push_back(uid);
    return l;
}

OFList<OFString> lossySyntaxes()
{
    OFList<OFString> l = syntaxList({UID_JPEGProcess1TransferSyntax, UID_JPEGProcess2_4TransferSyntax,
                                     UID_JPEGLSLossyTransferSyntax});
    const QStringList jp2 = j2k::supportedSyntaxes();
    for (const char* uid : {"1.2.840.10008.1.2.4.91", "1.2.840.10008.1.2.4.203"})
        if (jp2.contains(QLatin1String(uid)))
            l.push_back(uid);
    return l;
}

} // namespace

// Contextos de armazenamento propostos no C-GET (esta estação no papel de SCP). Limite: 128 contextos por conexão,
// um já é o do C-GET.
static void addGetStorageContexts(DcmSCU& scu, int mode)
{
    const int maxContexts = 126;
    int used = 0;
    QSet<QString> done;
    auto add = [&](const char* sop, const OFList<OFString>& xfers) {
        if (used >= maxContexts)
            return;
        scu.addPresentationContext(sop, xfers, ASC_SC_ROLE_SCP);
        ++used;
        done.insert(QString::fromLatin1(sop));
    };
    const OFList<OFString> uncompressed = syntaxList({UID_LittleEndianExplicitTransferSyntax,
                                                      UID_LittleEndianImplicitTransferSyntax});
    const OFList<OFString> explicitOnly = syntaxList({UID_LittleEndianExplicitTransferSyntax});
    const OFList<OFString> implicitOnly = syntaxList({UID_LittleEndianImplicitTransferSyntax});
    const OFList<OFString> jpegLossless = syntaxList({UID_JPEGProcess14SV1TransferSyntax});
    if (mode == 1 || mode == 2) {
        // Um só formato, sem compressão: o PACS converte o que tiver guardado (como em outros visualizadores)
        const OFList<OFString>& only = mode == 1 ? explicitOnly : implicitOnly;
        for (const char* sop : kMainImageClasses)
            add(sop, only);
        for (const char* sop : kDocumentClasses)
            add(sop, only);
        for (int i = 0; i < numberOfDcmLongSCUStorageSOPClassUIDs; ++i)
            if (!done.contains(QString::fromLatin1(dcmLongSCUStorageSOPClassUIDs[i])))
                add(dcmLongSCUStorageSOPClassUIDs[i], only);
        return;
    }
    if (mode == 3) {
        for (const char* sop : kMainImageClasses)
            add(sop, jpegLossless);
        for (const char* sop : kDocumentClasses)
            add(sop, uncompressed);
        return;
    }
    // Automático
    const OFList<OFString> lossless = losslessSyntaxes();
    const OFList<OFString> lossy = lossySyntaxes();
    for (const char* sop : kMainImageClasses) {
        scu.addPresentationContext(sop, uncompressed, ASC_SC_ROLE_SCP);
        scu.addPresentationContext(sop, lossless, ASC_SC_ROLE_SCP);
        add(sop, lossy);
        used += 2;
    }
    for (const char* sop : kDocumentClasses)
        add(sop, uncompressed);
    const OFList<OFString> all = uncompressedFirstList();
    for (int i = 0; i < numberOfDcmLongSCUStorageSOPClassUIDs; ++i) {
        const char* sop = dcmLongSCUStorageSOPClassUIDs[i];
        if (!done.contains(QString::fromLatin1(sop)) && !QByteArray(dcmFindNameOfUID(sop, "")).startsWith("RETIRED_"))
            add(sop, all);
    }
}

namespace {

struct RetrieveAttempt {
    OFCondition cond = EC_Normal;
    Uint16 status = 0;
    int failed = 0;
    int completed = 0;
    int storeFailures = 0;
    QString lastStoreError;
    bool noContext = false;
};

RetrieveAttempt runRetrieve(const QString& localAe, const DicomNode& node, const QString& studyUid, StudyDatabase* db,
                            dicomnet::RetrieveProgress* progress, int mode, QString* error)
{
    RetrieveAttempt out;
    RetrieveScu scu;
    scu.db = db;
    scu.progress = progress;
    scu.source = node.name.isEmpty() ? node.aeTitle : node.name;
    configureScu(scu, localAe, node, 15);
    scu.setDIMSETimeout(300);
    const char* model = node.useGet ? UID_GETStudyRootQueryRetrieveInformationModel
                                    : UID_MOVEStudyRootQueryRetrieveInformationModel;
    scu.addPresentationContext(model, uncompressedSyntaxes());
    if (node.useGet)
        addGetStorageContexts(scu, mode);
    if (!connectScu(scu, error)) {
        out.cond = EC_IllegalCall;
        return out;
    }
    const T_ASC_PresentationContextID pc = scu.findPresentationContextID(model, "");
    if (pc == 0) {
        out.noContext = true;
        scu.releaseAssociation();
        return out;
    }
    DcmDataset keys;
    keys.putAndInsertString(DCM_QueryRetrieveLevel, "STUDY");
    keys.putAndInsertString(DCM_StudyInstanceUID, ofs(studyUid).c_str());
    OFList<RetrieveResponse*> responses;
    out.cond = node.useGet ? scu.sendCGETRequest(pc, &keys, &responses)
                           : scu.sendMOVERequest(pc, ofs(localAe), &keys, &responses);
    for (RetrieveResponse* r : responses) {
        out.status = r->m_status;
        out.failed = r->m_numberOfFailedSubops;
        out.completed = r->m_numberOfCompletedSubops;
        delete r;
    }
    out.storeFailures = scu.storeFailures;
    out.lastStoreError = scu.lastStoreError;
    scu.releaseAssociation();
    if (out.cond.bad() && error)
        *error = QStringLiteral("Erro ao baixar: %1").arg(QString::fromLatin1(out.cond.text()));
    return out;
}

} // namespace

bool dicomnet::retrieveStudy(const QString& localAe, const DicomNode& node, const QString& studyUid, StudyDatabase* db,
                             RetrieveProgress* progress, QString* error)
{
    const int mode = qBound(0, node.transferSyntax, 3);
    QString connectError;
    RetrieveAttempt a = runRetrieve(localAe, node, studyUid, db, progress, mode, &connectError);
    if (node.useGet && mode == 0 && a.cond.good() && !a.noContext && a.failed > 0 && a.storeFailures == 0
        && a.status != STATUS_GET_Cancel_SubOperationsTerminatedDueToCancelIndication
        && !(progress && progress->cancel)) {
        // O PACS não entregou parte das imagens com os formatos oferecidos: tenta de novo pedindo só sem compressão,
        // que todo PACS sabe gerar (as imagens já recebidas são regravadas sem duplicar)
        QString err2;
        const RetrieveAttempt b = runRetrieve(localAe, node, studyUid, db, progress, 1, &err2);
        if (b.cond.good() && !b.noContext && b.failed < a.failed) {
            a = b;
            connectError = err2;
        }
    }
    if (a.cond.bad()) {
        if (error)
            *error = connectError;
        return false;
    }
    if (a.noContext) {
        if (error)
            *error = node.useGet ? QStringLiteral("O PACS não aceita C-GET; desmarque a opção para usar C-MOVE")
                                 : QStringLiteral("O PACS não aceitou o C-MOVE");
        return false;
    }
    const Uint16 finalStatus = a.status;
    const int failed = a.failed, completed = a.completed;
    if (finalStatus != STATUS_Success) {
        if (error) {
            if (finalStatus == STATUS_MOVE_Cancel_SubOperationsTerminatedDueToCancelIndication)
                *error = QStringLiteral("Cancelado");
            else if (finalStatus == STATUS_MOVE_Failed_MoveDestinationUnknown)
                *error = QStringLiteral("O PACS não conhece o destino %1. Cadastre esta estação (AE, IP e porta) no PACS "
                                        "ou use C-GET.").arg(localAe);
            else {
                const QString code = QStringLiteral("%1, status 0x%2, %3 falha(s), %4 recebida(s)")
                                         .arg(node.useGet ? QStringLiteral("C-GET") : QStringLiteral("C-MOVE"))
                                         .arg(finalStatus, 4, 16, QLatin1Char('0'))
                                         .arg(failed)
                                         .arg(completed);
                if (a.storeFailures > 0)
                    *error = QStringLiteral("As imagens chegaram, mas %1 não puderam ser gravadas neste computador (%2). "
                                            "Confira o espaço em disco e a pasta da biblioteca. (%3)")
                                 .arg(a.storeFailures)
                                 .arg(a.lastStoreError, code);
                else if (failed > 0 && node.useGet)
                    *error = QStringLiteral("O PACS achou o exame, mas não conseguiu enviar as imagens pela conexão do "
                                            "C-GET, provavelmente por causa do formato (compressão) das imagens. Em "
                                            "Configurações › Banco e rede, troque a coluna \"Formato\" deste PACS "
                                            "(tente \"Explicit VR Little Endian\" ou \"Implicit VR Little Endian\"). "
                                            "Se não resolver, desmarque \"C-GET\" para usar C-MOVE e peça à TI o "
                                            "cadastro desta estação (AE %1). (%2)")
                                 .arg(localAe, code);
                else if (failed > 0)
                    *error = QStringLiteral("O PACS achou o exame, mas não conseguiu entregar as imagens nesta estação "
                                            "(AE %1). No C-MOVE o PACS abre uma conexão de volta para este computador: "
                                            "confira no PACS o AE, o IP e a porta desta estação e o Firewall do Windows, "
                                            "ou marque \"C-GET\" no cadastro do PACS. (%2)")
                                 .arg(localAe, code);
                else
                    *error = QStringLiteral("O PACS respondeu com %1").arg(code);
            }
        }
        return finalStatus == 0xB000 && failed == 0; // aviso sem falhas também vale
    }
    return true;
}

namespace {

class SendScu : public DcmStorageSCU {
public:
    dicomnet::RetrieveProgress* progress = nullptr;
    int sent = 0, failed = 0;
    QString lastFailure;

protected:
    void notifySOPInstanceSent(const TransferEntry& e) override
    {
        if (e.RequestSent && (e.ResponseStatusCode == STATUS_Success || (e.ResponseStatusCode & 0xF000) == 0xB000)) {
            ++sent;
        } else {
            ++failed;
            lastFailure = QStringLiteral("status 0x%1").arg(e.ResponseStatusCode, 4, 16, QLatin1Char('0'));
        }
        if (progress) {
            progress->completed = sent;
            progress->failed = failed;
            progress->remaining = int(getNumberOfSOPInstancesToBeSent());
        }
    }
};

} // namespace

bool dicomnet::sendFiles(const QString& localAe, const DicomNode& node, const QStringList& files,
                         RetrieveProgress* progress, QString* error)
{
    SendScu scu;
    scu.progress = progress;
    configureScu(scu, localAe, node, 15);
    scu.setDecompressionMode(DcmStorageSCU::DM_losslessOnly); // se o destino não aceitar a compressão sem perda
    int unreadable = 0;
    for (const QString& f : files)
        if (scu.addDicomFile(toOFFilename(f), ERM_fileOnly, OFFalse).bad())
            ++unreadable;
    if (scu.getNumberOfSOPInstances() == 0) {
        if (error)
            *error = QStringLiteral("Nenhum arquivo DICOM para enviar");
        return false;
    }
    if (progress) {
        progress->completed = 0;
        progress->remaining = int(scu.getNumberOfSOPInstances());
    }
    OFCondition c = scu.addPresentationContexts();
    if (c.good())
        c = scu.initNetwork();
    if (c.bad()) {
        if (error)
            *error = QStringLiteral("Falha ao preparar o envio: %1").arg(QString::fromLatin1(c.text()));
        return false;
    }
    // Mais de 128 tipos de imagem exigem várias associações
    for (int round = 0; round < 64 && scu.getNumberOfSOPInstancesToBeSent() > 0; ++round) {
        if (progress && progress->cancel)
            break;
        c = scu.negotiateAssociation();
        if (c.bad())
            break;
        c = scu.sendSOPInstances();
        scu.releaseAssociation();
        if (c.bad())
            break;
    }
    const int notSent = int(scu.getNumberOfSOPInstancesToBeSent());
    if (progress)
        progress->remaining = 0;
    QStringList problems;
    if (c.bad() && scu.sent == 0)
        problems << QStringLiteral("Falha ao conectar: %1").arg(QString::fromLatin1(c.text()));
    if (scu.failed)
        problems << QStringLiteral("%1 imagem(ns) recusada(s) (%2)").arg(scu.failed).arg(scu.lastFailure);
    if (notSent && !(c.bad() && scu.sent == 0))
        problems << QStringLiteral("%1 imagem(ns) não enviada(s)").arg(notSent);
    if (unreadable)
        problems << QStringLiteral("%1 arquivo(s) ilegível(is)").arg(unreadable);
    if (error)
        *error = problems.join(QStringLiteral("; "));
    return problems.isEmpty() || (unreadable && problems.size() == 1);
}

std::vector<StudyRow> dicomnet::findPriorStudies(const QString& localAe, const DicomNode& node, const QString& patientId,
                                                 const QString& excludeStudyUid, const QString& beforeDate, QString* error)
{
    std::vector<StudyRow> out;
    if (patientId.trimmed().isEmpty())
        return out;
    StudyQuery q;
    q.patientId = patientId.trimmed();
    if (beforeDate.size() == 8)
        q.to = QDate::fromString(beforeDate, QStringLiteral("yyyyMMdd"));
    for (StudyRow& r : findStudies(localAe, node, q, error))
        if (r.studyUid != excludeStudyUid && r.patientId == patientId.trimmed())
            out.push_back(std::move(r));
    return out;
}

// ---------------------------------------------------------------- servidor

class LaudoStoreSCP : public DcmSCP {
public:
    explicit LaudoStoreSCP(StoreServer* owner) : m_owner(owner) {}

    OFCondition handleIncomingCommand(T_DIMSE_Message* msg, const DcmPresentationContextInfo& info) override
    {
        if (msg->CommandField != DIMSE_C_STORE_RQ)
            return DcmSCP::handleIncomingCommand(msg, info);
        T_DIMSE_C_StoreRQ& req = msg->msg.CStoreRQ;
        DcmDataset* ds = nullptr;
        OFCondition c = receiveSTORERequest(req, info.presentationContextID, ds);
        Uint16 status = STATUS_STORE_Error_CannotUnderstand;
        if (c.good() && ds) {
            const QString caller = QString::fromLatin1(getPeerAETitle().c_str());
            QString err;
            if (!m_owner->m_db->storeDataset(ds, QStringLiteral("rede: ") + caller, &err).isEmpty()) {
                status = STATUS_Success;
                const QString study = getString(ds, DCM_StudyInstanceUID);
                const QString cs = getString(ds, DCM_SpecificCharacterSet);
                m_studies.insert(study);
                ++m_count;
                m_caller = caller;
                ++m_owner->m_stored;
                emit m_owner->instanceStored(study, formatPersonName(getString(ds, DCM_PatientName, cs)));
            } else {
                status = STATUS_STORE_Refused_OutOfResources;
                ++m_owner->m_storeFailures;
                const QMutexLocker lock(&m_owner->m_errorMutex);
                m_owner->m_lastStoreError = err.isEmpty() ? QStringLiteral("falha ao gravar no banco") : err;
            }
        }
        delete ds;
        if (c.good())
            c = sendSTOREResponse(info.presentationContextID, req, status);
        return c;
    }

    void notifyAssociationRequest(const T_ASC_Parameters& params, DcmSCPActionType& desiredAction) override
    {
        ++m_owner->m_associations;
        DcmSCP::notifyAssociationRequest(params, desiredAction);
    }

    void notifyAssociationTermination() override
    {
        if (m_count > 0)
            emit m_owner->associationFinished(QStringList(m_studies.begin(), m_studies.end()), m_count, m_caller);
        m_studies.clear();
        m_count = 0;
        DcmSCP::notifyAssociationTermination();
    }

    OFBool stopAfterConnectionTimeout() override { return m_owner->m_stop.load(); }
    OFBool stopAfterCurrentAssociation() override { return m_owner->m_stop.load(); }

private:
    StoreServer* m_owner;
    QSet<QString> m_studies;
    int m_count = 0;
    QString m_caller;
};

StoreServer::StoreServer(StudyDatabase* db, QObject* parent) : QThread(parent), m_db(db) {}

dicomnet::ReceiverStats StoreServer::stats() const
{
    dicomnet::ReceiverStats s;
    s.associations = m_associations.load();
    s.stored = m_stored.load();
    s.storeFailures = m_storeFailures.load();
    const QMutexLocker lock(&m_errorMutex);
    s.lastStoreError = m_lastStoreError;
    return s;
}

QStringList dicomnet::localAddresses()
{
    QStringList out;
    for (const QHostAddress& a : QNetworkInterface::allAddresses())
        if (a.protocol() == QAbstractSocket::IPv4Protocol && !a.isLoopback() && !a.isLinkLocal())
            out << a.toString();
    return out;
}

QString dicomnet::moveDiagnosis(const ReceiverStats& before, const ReceiverStats& after, const QString& localAe, int port)
{
    const int conns = after.associations - before.associations;
    const int stored = after.stored - before.stored;
    const int failed = after.storeFailures - before.storeFailures;
    if (failed > 0)
        return QStringLiteral("As imagens chegaram, mas %1 não puderam ser gravadas neste computador (%2). Confira o "
                              "espaço em disco e a pasta da biblioteca em Configurações.")
            .arg(failed)
            .arg(after.lastStoreError);
    if (conns == 0) {
        const QStringList ips = localAddresses();
        return QStringLiteral("O PACS não conseguiu se conectar a este computador para entregar as imagens. No C-MOVE "
                              "é o PACS que abre a conexão de volta: confira no cadastro do PACS o destino %1 com o IP "
                              "%2 e a porta %3, e libere a porta %3 no Firewall do Windows. Alternativa: marque "
                              "\"C-GET\" no cadastro do PACS (Configurações › Banco e rede), que não precisa disso.")
            .arg(localAe, ips.isEmpty() ? QStringLiteral("deste computador") : ips.join(QStringLiteral(" ou ")))
            .arg(port);
    }
    if (stored == 0)
        return QStringLiteral("O PACS se conectou a este computador, mas não enviou imagens: provavelmente usa uma "
                              "compressão que o programa não aceita, ou chamou outro AE Title (configurado aqui: %1). "
                              "Peça à TI para enviar sem compressão ou em JPEG/JPEG 2000 sem perda.")
            .arg(localAe);
    return QString();
}

StoreServer::~StoreServer()
{
    stopServer();
}

bool StoreServer::startServer(const QString& aeTitle, int port, QString* error)
{
    stopServer();
    m_ae = aeTitle;
    m_port = port;
    m_stop = false;
    m_startError.clear();
    start();
    m_started.acquire();
    if (!m_listening) {
        wait();
        if (error)
            *error = m_startError;
        return false;
    }
    return true;
}

void StoreServer::stopServer()
{
    if (!isRunning())
        return;
    m_stop = true;
    wait(); // o laço verifica o pedido a cada 1 s
    m_listening = false;
}

void StoreServer::run()
{
    LaudoStoreSCP scp(this);
    scp.setAETitle(ofs(m_ae));
    scp.setPort(Uint16(m_port));
    scp.setConnectionBlockingMode(DUL_NOBLOCK);
    scp.setConnectionTimeout(1);
    scp.setHostLookupEnabled(OFFalse);
    scp.setACSETimeout(30);
    scp.setDIMSETimeout(60);
    scp.setRespondWithCalledAETitle(OFFalse);
    // Preferência: sem compressão primeiro. Quando o PACS oferece vários formatos no mesmo contexto, escolher uma
    // compressão faz o PACS que não sabe gerá-la falhar em todas as imagens; sem compressão todo PACS entrega.
    // Os formatos comprimidos continuam aceitos quando o PACS os oferece em contexto próprio.
    const OFList<OFString> xfers = uncompressedFirstList();
    scp.addPresentationContext(UID_VerificationSOPClass, uncompressedSyntaxes());
    for (int i = 0; i < numberOfDcmAllStorageSOPClassUIDs; ++i)
        scp.addPresentationContext(dcmAllStorageSOPClassUIDs[i], xfers);

    OFCondition c = scp.openListenPort();
    if (c.bad()) {
        m_startError = QStringLiteral("Não foi possível abrir a porta %1: %2").arg(m_port).arg(QString::fromLatin1(c.text()));
        m_listening = false;
        m_started.release();
        return;
    }
    m_listening = true;
    m_started.release();
    scp.acceptAssociations();
    m_listening = false;
    m_db->releaseThreadConnection();
}
