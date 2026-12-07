#pragma once
#include <QString>
#include <QStringList>
#include <memory>
#include <vector>
#include "Vec3.h"

// Referência a uma imagem (um quadro) dentro de um arquivo DICOM.
struct ImageRef {
    QString filePath;
    int frame = 0;            // índice do quadro em arquivos multiframe
    int numberOfFrames = 1;
    QString sopInstanceUid;
    int instanceNumber = 0;
    bool hasPosition = false;
    Vec3 position;            // ImagePositionPatient
    double sortKey = 0;       // posição ao longo da normal do plano
    // Mamografia / RX
    QString laterality;       // R, L
    QString viewPosition;     // CC, MLO, ML...
    QString patientOrientation; // ex.: "A\\R": direção para a direita da imagem \ para baixo
    // RM: difusão e dinâmico
    double bValue = -1;          // s/mm² (-1 = desconhecido)
    double acquisitionTime = -1; // segundos desde a meia-noite (-1 = desconhecido)
    int temporalIndex = 0;       // fase dinâmica (0 = desconhecida)
    double echoTime = -1;        // TE em ms (-1 = desconhecido): em fase / fora de fase, multieco
    QString imageType;           // ImageType, ex.: "ORIGINAL\\PRIMARY\\M\\IN_PHASE"
    // Orientação da própria imagem (séries com planos misturados, ex.: localizador em 3 planos)
    bool hasOrientation = false;
    Vec3 rowDir, colDir;

    QString key() const { return filePath + QLatin1Char('#') + QString::number(frame); }
};

struct SeriesInfo {
    QString seriesUid, studyUid, modality, description, frameOfReferenceUid, bodyPart;
    int seriesNumber = 0;
    bool hasOrientation = false;
    Vec3 rowDir, colDir, normal;
    std::vector<ImageRef> images;
};
using SeriesPtr = std::shared_ptr<SeriesInfo>;

struct StudyInfo {
    QString studyUid, patientName, patientId, patientBirthDate, patientSex;
    QString studyDate, studyTime, studyDescription, accessionNumber, institution;
    QStringList modalities;
    bool hasModality(const QString& m) const { return modalities.contains(m); }
    std::vector<SeriesPtr> series;
};
using StudyPtr = std::shared_ptr<StudyInfo>;
