#pragma once
#include <QJsonObject>
#include <QString>

// Recuperação após travamento: enquanto o programa está aberto fica gravado o que está na tela (pastas dos exames,
// exame ativo, medidas). Uma marca "em uso" é posta ao abrir e tirada na saída normal; se na próxima abertura ela
// ainda estiver lá, o programa fechou de forma inesperada e oferece reabrir tudo.
namespace session {

QString storagePath();                 // AppDataLocation/sessao.json
void write(const QJsonObject& state);
QJsonObject read();
void clear();

void markRunning(bool running);
bool wasRunning();                     // a última execução não terminou normalmente

} // namespace session
