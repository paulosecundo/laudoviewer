#pragma once
#include <QByteArray>
#include <QString>
#include <cstdint>
#include <vector>
#include "DicomUtils.h"

// JPEG 2000 (e HTJ2K, se o DCMTK conhecer a sintaxe) decodificado com o OpenJPEG. O DCMTK livre não traz esse
// codec, então os quadros comprimidos são extraídos do Pixel Data encapsulado e decodificados aqui.
namespace j2k {

bool isJpeg2000Syntax(const QString& transferSyntaxUid);
// UIDs de sintaxe JPEG 2000 que o DCMTK instalado sabe ler (para aceitar na rede)
QStringList supportedSyntaxes();

struct Frame {
    int width = 0, height = 0, components = 0;
    int precision = 0;
    bool isSigned = false;
    std::vector<int32_t> data;   // intercalado (componente mais rápido)
};

// Codestream (J2K) ou arquivo JP2 em memória
bool decode(const QByteArray& stream, Frame& out, QString* error = nullptr);
// Separa os quadros do Pixel Data encapsulado (tabela de offsets ou fragmentos)
bool extractFrames(DcmDataset* dataset, int numberOfFrames, std::vector<QByteArray>& frames, QString* error = nullptr);
// Para os testes: comprime sem perda (5/3 reversível)
QByteArray encodeLossless(const std::vector<int32_t>& samples, int width, int height, int components, int precision,
                          bool isSigned);

} // namespace j2k
