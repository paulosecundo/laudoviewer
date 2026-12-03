#pragma once
#include <QString>
#include <vector>

#include "dcmtk/config/osconfig.h"
#include "dcmtk/dcmdata/dctk.h"

namespace dicomutil {

// Registra decodificadores JPEG, JPEG-LS e RLE (chamar uma vez no início).
void registerCodecs();
void cleanupCodecs();

// Converte caminho do Qt para o tipo de arquivo do DCMTK (suporta acentos no Windows).
OFFilename toOFFilename(const QString& path);

// Lê uma string, decodificando o conjunto de caracteres (UTF-8 ou Latin-1).
QString getString(DcmItem* item, const DcmTagKey& tag, const QString& charset = {});
// Lê um valor multivalorado (DS/IS) como números.
bool getDoubles(DcmItem* item, const DcmTagKey& tag, std::vector<double>& out);
bool getDouble(DcmItem* item, const DcmTagKey& tag, double& out);
int getInt(DcmItem* item, const DcmTagKey& tag, int fallback = 0);

QString formatDate(const QString& yyyymmdd);    // 20240131 -> 31/01/2024
QString formatTime(const QString& hhmmss);      // 143005.123 -> 14:30
QString formatPersonName(const QString& pn);    // SILVA^JOAO -> SILVA JOAO
QString formatAge(const QString& birthDate, const QString& studyDate);

} // namespace dicomutil
