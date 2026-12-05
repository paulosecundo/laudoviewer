#pragma once
#include <QString>
#include <map>
#include <vector>

// Acompanhamento de lesões por RECIST 1.1 (Eisenhauer EA et al., Eur J Cancer 2009;45:228-247) ou mRECIST para
// carcinoma hepatocelular (Lencioni R, Llovet JM, Semin Liver Dis 2010;30:52-60). Lesões-alvo medidas em cada exame
// (maior diâmetro; linfonodos pelo eixo curto; no mRECIST, maior diâmetro do tumor viável com realce arterial),
// soma, variação em relação ao basal e ao nadir, e resposta. Gravado por paciente.
namespace recist {

enum class Criteria { Recist11, mRecist };
enum class NonTarget { None, Present, Absent, Progression, NotEvaluated };   // None = não há lesões não-alvo
enum class Response { Baseline, CR, PR, SD, PD, NE };

struct Lesion {
    int id = 0;
    QString name;        // "Lesão 1"
    QString location;    // "fígado, segmento VII"
    bool lymphNode = false;
};

struct Exam {
    QString studyUid;
    QString date;                       // AAAAMMDD
    std::map<int, double> diameters;    // id da lesão → mm (0 = desapareceu); ausente = não medida
    NonTarget nonTarget = NonTarget::None;
    bool newLesion = false;
};

struct Tracking {
    QString patientKey;                 // ID do paciente (ou nome, sem ID)
    QString patientName;
    Criteria criteria = Criteria::Recist11;
    std::vector<Lesion> lesions;
    std::vector<Exam> exams;            // em ordem de data; o primeiro é o basal
    int addLesion(const QString& location, bool lymphNode);
    void removeLesion(int id);
    Exam& examFor(const QString& studyUid, const QString& date);   // cria se não existir (mantém a ordem por data)
    int examIndex(const QString& studyUid) const;
    void sortExams();
};

struct Evaluation {
    bool complete = false;      // todas as lesões-alvo medidas
    double sum = 0;             // mm
    double baselineSum = 0, nadir = 0;
    double changeFromBaseline = 0, changeFromNadir = 0;   // %
    Response target = Response::NE, overall = Response::NE;
    QString explanation;
};

Evaluation evaluate(const Tracking& t, int examIndex);
QString responseName(Response r);       // "Resposta completa (RC)"...
QString responseShort(Response r);      // "RC", "RP", "DE", "DP", "NA", "Basal"
QString criteriaName(Criteria c);
QString nonTargetName(NonTarget n);
QString reportText(const Tracking& t, int examIndex);   // resumo para o laudo
QString warnings(const Tracking& t);    // mais de 5 alvos, mais de 2 por órgão, linfonodo < 15 mm no basal...

// Gravação (AppDataLocation/recist.json)
QString storagePath();
Tracking load(const QString& patientKey);   // vazio se não houver
void save(const Tracking& t);
void remove(const QString& patientKey);

} // namespace recist
