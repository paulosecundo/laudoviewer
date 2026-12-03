#pragma once
// Gerador mínimo de arquivos DICOM para os testes.
#include <QByteArray>
#include <QString>
#include <functional>
#include <vector>

#include "core/DicomUtils.h"

struct TestImage {
    QByteArray sopClass = UID_CTImageStorage;
    QByteArray studyUid = "1.2.826.0.1.99.1", seriesUid = "1.2.826.0.1.99.1.1", frameOfRef;
    QByteArray modality = "CT", patientName = "TESTE^PACIENTE", patientId = "999", studyDate = "20261203";
    QByteArray charset, studyDescription, accession, institution, birthDate;
    QByteArray description, laterality, viewPosition, patientOrientation;
    int seriesNumber = 1, instanceNumber = 1;
    QByteArray orientation, position;          // vazio = sem geometria (RX/MG)
    QByteArray pixelSpacing = "0.5\\0.5";
    int rows = 32, cols = 32;
    std::function<Uint16(int x, int y)> pixel = [](int, int) { return Uint16(100); };
    std::function<void(DcmDataset*)> extra;   // tags adicionais (valor de b, horário...)
};

inline bool writeTestImage(const QString& path, const TestImage& t)
{
    DcmFileFormat ff;
    DcmDataset* ds = ff.getDataset();
    char uid[100];
    auto put = [ds](const DcmTagKey& k, const QByteArray& v) {
        if (!v.isEmpty())
            ds->putAndInsertString(k, v.constData());
    };
    put(DCM_SpecificCharacterSet, t.charset);
    put(DCM_StudyDescription, t.studyDescription);
    put(DCM_AccessionNumber, t.accession);
    put(DCM_InstitutionName, t.institution);
    put(DCM_PatientBirthDate, t.birthDate);
    put(DCM_SOPClassUID, t.sopClass);
    ds->putAndInsertString(DCM_SOPInstanceUID, dcmGenerateUniqueIdentifier(uid, SITE_INSTANCE_UID_ROOT));
    put(DCM_StudyInstanceUID, t.studyUid);
    put(DCM_SeriesInstanceUID, t.seriesUid);
    put(DCM_FrameOfReferenceUID, t.frameOfRef);
    put(DCM_Modality, t.modality);
    put(DCM_PatientName, t.patientName);
    put(DCM_PatientID, t.patientId);
    put(DCM_StudyDate, t.studyDate);
    put(DCM_SeriesDescription, t.description);
    put(DCM_ImageLaterality, t.laterality);
    put(DCM_ViewPosition, t.viewPosition);
    put(DCM_PatientOrientation, t.patientOrientation);
    put(DCM_SeriesNumber, QByteArray::number(t.seriesNumber));
    put(DCM_InstanceNumber, QByteArray::number(t.instanceNumber));
    put(DCM_ImageOrientationPatient, t.orientation);
    put(DCM_ImagePositionPatient, t.position);
    put(t.orientation.isEmpty() ? DCM_ImagerPixelSpacing : DCM_PixelSpacing, t.pixelSpacing);
    ds->putAndInsertUint16(DCM_Rows, Uint16(t.rows));
    ds->putAndInsertUint16(DCM_Columns, Uint16(t.cols));
    ds->putAndInsertUint16(DCM_SamplesPerPixel, 1);
    ds->putAndInsertString(DCM_PhotometricInterpretation, "MONOCHROME2");
    ds->putAndInsertUint16(DCM_BitsAllocated, 16);
    ds->putAndInsertUint16(DCM_BitsStored, 12);
    ds->putAndInsertUint16(DCM_HighBit, 11);
    ds->putAndInsertUint16(DCM_PixelRepresentation, 0);
    std::vector<Uint16> px(size_t(t.rows) * t.cols);
    for (int y = 0; y < t.rows; ++y)
        for (int x = 0; x < t.cols; ++x)
            px[size_t(y) * t.cols + x] = t.pixel(x, y);
    ds->putAndInsertUint16Array(DCM_PixelData, px.data(), unsigned(px.size()));
    if (t.extra)
        t.extra(ds);
    return ff.saveFile(dicomutil::toOFFilename(path), EXS_LittleEndianExplicit).good();
}
