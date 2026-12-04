#pragma once
#include <QString>
#include <QStringList>
#include <atomic>
#include <functional>

// Exames compactados em .zip (como os enviados por clínicas e portais de laudo). Os arquivos são extraídos para uma
// pasta temporária, que vale até o programa fechar, e lidos de lá como uma pasta comum.
namespace ziparchive {

// Começa com a assinatura de arquivo zip ("PK\3\4") ou é um zip vazio
bool isZip(const QString& path);

struct Result {
    QStringList files;      // arquivos extraídos (caminhos absolutos)
    int skipped = 0;        // entradas criptografadas ou com compressão não suportada
    QString error;          // falha geral (arquivo corrompido, disco cheio...)
};

// Extrai para destDir mantendo as subpastas (nomes saneados: sem "..", sem caracteres inválidos no Windows).
// Aceita "stored" e "deflate", ZIP64 e descritor de dados.
// onFile: chamado a cada arquivo extraído (permite ler o exame enquanto a extração continua)
using FileFn = std::function<void(const QString& path)>;
Result extract(const QString& zipPath, const QString& destDir, std::atomic<bool>* cancel = nullptr,
               const FileFn& onFile = {});

// Extrai para uma pasta temporária própria do programa, apagada ao fechar.
Result extractToTemp(const QString& zipPath, std::atomic<bool>* cancel = nullptr, const FileFn& onFile = {});

} // namespace ziparchive
