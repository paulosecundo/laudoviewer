#pragma once
#include <QString>
#include <QVector>

class QTextDocument;

// Laudo: modelos por tipo de exame, campos preenchidos automaticamente ({paciente}, {idade}, {medidas}...), macros
// de texto (digitar "@chave" e espaço expande a frase) e gravação em PDF e Word (.docx).
namespace report {

struct Template {
    QString name;        // "TC de crânio"
    QString modality;    // "CT", "MR", "US", "MG", "CR/DX"... vazio = qualquer
    QString body;        // texto simples; linhas em MAIÚSCULAS terminadas em ":" viram títulos em negrito
};

struct Macro {
    QString key;         // sem o "@"
    QString text;
};

// Dados do exame para os campos {…}
struct Context {
    QString patientName, patientId, age, sex, birthDate, studyDate, studyDescription, modality, institution;
    QString measurements;   // uma medida por linha
    QString physician;      // nome de quem assina (Configurações)
};

QVector<Template> defaultTemplates();
QVector<Template> loadTemplates();          // os do usuário, ou os padrão na primeira vez
void saveTemplates(const QVector<Template>& list);
QVector<Macro> defaultMacros();
QVector<Macro> loadMacros();
void saveMacros(const QVector<Macro>& list);

// Melhor modelo para a modalidade e a descrição do exame (-1 se a lista estiver vazia)
int suggestTemplate(const QVector<Template>& list, const QString& modality, const QString& description);

// Lista dos campos aceitos, para a ajuda: {paciente}, {id}, {idade}...
QStringList fieldNames();
// Troca os campos {…} pelos dados do exame (campos desconhecidos ficam como estão)
QString fill(const QString& body, const Context& ctx);
// Texto do modelo (já preenchido) em HTML: títulos em negrito, parágrafos, quebras de linha
QString toHtml(const QString& plain);
// Expansão de "@chave" (ou "chave"); vazio se não houver
QString expandMacro(const QVector<Macro>& macros, const QString& word);

// Gravação. header: linhas do cabeçalho (instituição, paciente, exame); footer: rodapé de cada página.
bool writePdf(const QTextDocument& doc, const QString& path, const QStringList& header, const QString& footer,
              QString* error = nullptr);
bool writeDocx(const QTextDocument& doc, const QString& path, const QStringList& header, const QString& footer,
               QString* error = nullptr);

} // namespace report
