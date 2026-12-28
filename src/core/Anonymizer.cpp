#include "Anonymizer.h"
#include "DicomUtils.h"

#include <QDir>
#include <QHash>
#include <QMap>

using namespace dicomutil;

namespace {

// Atributos que identificam paciente, profissionais ou instituição (subconjunto prático do perfil básico do
// PS3.15 anexo E).
const DcmTagKey kRemove[] = {
    DCM_PatientBirthDate, DCM_PatientBirthTime, DCM_PatientAddress, DCM_PatientTelephoneNumbers,
    DcmTagKey(0x0010, 0x1000) /* OtherPatientIDs */, DCM_OtherPatientNames, DCM_OtherPatientIDsSequence, DCM_PatientBirthName,
    DCM_PatientMotherBirthName, DcmTagKey(0x0010, 0x1090) /* MedicalRecordLocator */, DcmTagKey(0x0010, 0x2160) /* EthnicGroup */, DCM_Occupation,
    DCM_AdditionalPatientHistory, DCM_PatientComments, DCM_IssuerOfPatientID, DCM_MilitaryRank,
    DCM_InstitutionName, DCM_InstitutionAddress, DCM_InstitutionalDepartmentName, DCM_StationName,
    DCM_DeviceSerialNumber, DCM_ReferringPhysicianName, DCM_ReferringPhysicianAddress,
    DCM_ReferringPhysicianTelephoneNumbers, DCM_PerformingPhysicianName, DCM_NameOfPhysiciansReadingStudy,
    DCM_OperatorsName, DCM_PhysiciansOfRecord, DCM_RequestingPhysician, DCM_ScheduledPerformingPhysicianName,
    DCM_ReferencedPatientSequence, DCM_RequestAttributesSequence, DCM_PerformedProcedureStepID,
    DCM_RequestedProcedureID, DCM_ImageComments, DcmTagKey(0x0032, 0x4000) /* StudyComments */, DCM_InstanceCreatorUID,
    DCM_PersonName, DCM_ContentCreatorName, DCM_PatientInsurancePlanCodeSequence, DCM_RegionOfResidence,
    DCM_CountryOfResidence, DCM_PatientReligiousPreference, DCM_ResponsiblePerson,
    DCM_ResponsibleOrganization, DCM_ReferringPhysicianIdentificationSequence,
    DCM_PerformingPhysicianIdentificationSequence, DCM_ReferencedStudySequence,
    DCM_ReferencedPerformedProcedureStepSequence,
};

const DcmTagKey kEmpty[] = {DCM_AccessionNumber, DCM_StudyID};

const DcmTagKey kDates[] = {DCM_StudyDate, DCM_SeriesDate, DCM_AcquisitionDate, DCM_ContentDate,
                            DCM_StudyTime, DCM_SeriesTime, DCM_AcquisitionTime, DCM_ContentTime,
                            DCM_AcquisitionDateTime};

const DcmTagKey kUids[] = {DCM_StudyInstanceUID, DCM_SeriesInstanceUID, DCM_SOPInstanceUID,
                           DCM_FrameOfReferenceUID};

void removePrivate(DcmItem* item)
{
    for (unsigned long i = item->card(); i-- > 0;) {
        DcmElement* el = item->getElement(i);
        if (el->getTag().isPrivate()) {
            delete item->remove(el);
            continue;
        }
        if (el->ident() == EVR_SQ) {
            auto* sq = static_cast<DcmSequenceOfItems*>(el);
            for (unsigned long k = 0; k < sq->card(); ++k)
                removePrivate(sq->getItem(k));
        }
    }
}

} // namespace

anonymize::Result anonymize::anonymizeFiles(const QStringList& files, const QString& outDir, const Options& opt,
                                            std::atomic<int>* progress)
{
    Result r;
    QHash<QString, QString> uidMap;
    QMap<QString, int> perSeriesCount;
    auto mapUid = [&](const QString& old) {
        if (old.isEmpty())
            return old;
        auto it = uidMap.find(old);
        if (it == uidMap.end()) {
            char buf[100];
            it = uidMap.insert(old, QString::fromLatin1(dcmGenerateUniqueIdentifier(buf, SITE_INSTANCE_UID_ROOT)));
        }
        return it.value();
    };
    QDir().mkpath(outDir);
    for (const QString& path : files) {
        if (progress)
            ++(*progress);
        DcmFileFormat ff;
        if (ff.loadFile(toOFFilename(path)).bad()) {
            ++r.failed;
            r.errors << QStringLiteral("Não foi possível ler %1").arg(path);
            continue;
        }
        DcmDataset* ds = ff.getDataset();
        // Idade antes de remover a data de nascimento
        if (getString(ds, DCM_PatientAge).isEmpty()) {
            const QString birth = getString(ds, DCM_PatientBirthDate), study = getString(ds, DCM_StudyDate);
            if (birth.size() == 8 && study.size() == 8) {
                const int years = study.left(4).toInt() - birth.left(4).toInt() - (study.mid(4) < birth.mid(4) ? 1 : 0);
                ds->putAndInsertString(DCM_PatientAge, QStringLiteral("%1Y").arg(years, 3, 10, QLatin1Char('0')).toLatin1());
            }
        }
        for (const DcmTagKey& t : kRemove)
            delete ds->remove(t);
        for (const DcmTagKey& t : kEmpty)
            if (ds->tagExists(t))
                ds->putAndInsertString(t, "");
        if (!opt.keepDates)
            for (const DcmTagKey& t : kDates)
                delete ds->remove(t);
        // Mantém o conjunto de caracteres original (as outras descrições continuam nele)
        const bool utf8 = getString(ds, DCM_SpecificCharacterSet).contains(QLatin1String("192"));
        auto enc = [utf8](const QString& s) { return utf8 ? s.toUtf8() : s.toLatin1(); };
        ds->putAndInsertString(DCM_PatientName, enc(opt.patientName).constData());
        ds->putAndInsertString(DCM_PatientID, enc(opt.patientId).constData());
        ds->putAndInsertString(DCM_PatientIdentityRemoved, "YES");
        ds->putAndInsertString(DCM_DeidentificationMethod, "Natila Dicom Viewer: perfil basico (sem limpeza de pixels)");
        if (opt.removePrivateTags)
            removePrivate(ds);
        const QString seriesKey = getString(ds, DCM_SeriesInstanceUID);
        if (opt.newUids)
            for (const DcmTagKey& t : kUids) {
                const QString old = getString(ds, t);
                if (!old.isEmpty())
                    ds->putAndInsertString(t, mapUid(old).toLatin1().constData());
            }
        const int seriesNo = getInt(ds, DCM_SeriesNumber);
        const int n = ++perSeriesCount[seriesKey];
        const QString sub = QStringLiteral("S%1").arg(seriesNo, 4, 10, QLatin1Char('0'));
        QDir(outDir).mkpath(sub);
        QString dst = QDir(outDir).filePath(QStringLiteral("%1/IM%2.dcm").arg(sub).arg(n, 4, 10, QLatin1Char('0')));
        for (int k = 2; QFile::exists(dst); ++k) // séries diferentes com o mesmo número
            dst = QDir(outDir).filePath(QStringLiteral("%1/IM%2_%3.dcm").arg(sub).arg(n, 4, 10, QLatin1Char('0')).arg(k));
        // Atualiza o cabeçalho de arquivo (Media Storage SOP Instance UID) a partir do conjunto de dados
        const OFCondition c = ff.saveFile(toOFFilename(dst), EXS_Unknown, EET_UndefinedLength, EGL_recalcGL,
                                          EPD_noChange, 0, 0, EWM_updateMeta);
        if (c.good()) {
            ++r.written;
        } else {
            ++r.failed;
            r.errors << QStringLiteral("Falha ao gravar %1: %2").arg(dst, QString::fromLatin1(c.text()));
        }
    }
    return r;
}
