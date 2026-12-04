#pragma once
#include <QString>

// Registro de erros para diagnóstico em campo: mensagens do Qt (avisos, erros) vão para log.txt e, se o programa
// travar (exceção não tratada no Windows, std::terminate ou abort), a pilha de chamadas vai para erro.txt, na pasta
// de dados do programa (%LOCALAPPDATA%\LaudoViewer\LaudoViewer no Windows). Chame logging::install() logo após
// criar o QApplication.
namespace logging {
void install();
QString folder();           // pasta onde ficam log.txt e erro.txt
QString crashFile();
// Marca a etapa da inicialização (aparece no erro.txt se travar)
void step(const char* what);
// Marca de inicialização: true se a abertura anterior não chegou a startupFinished() (travou ao abrir)
bool previousStartFailed();
void startupFinished();
}
