#include <QStandardPaths>
#include <QtTest>

#include "core/Recist.h"

using namespace recist;

// Acompanhamento RECIST 1.1 / mRECIST: soma, nadir e resposta
class RecistTest : public QObject {
    Q_OBJECT

    // Duas lesões-alvo (fígado 30 mm e linfonodo 20 mm no eixo curto) no basal
    static Tracking base()
    {
        Tracking t;
        t.patientKey = QStringLiteral("P1");
        const int a = t.addLesion(QStringLiteral("fígado, segmento VII"), false);
        const int b = t.addLesion(QStringLiteral("linfonodo retroperitoneal"), true);
        Exam& e = t.examFor(QStringLiteral("1.1"), QStringLiteral("20260101"));
        e.diameters[a] = 30;
        e.diameters[b] = 20;
        return t;
    }
    static void add(Tracking& t, const QString& uid, const QString& date, double a, double b)
    {
        Exam& e = t.examFor(uid, date);
        e.diameters[1] = a;
        e.diameters[2] = b;
    }

private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }

    void baseline()
    {
        const Tracking t = base();
        const Evaluation ev = evaluate(t, 0);
        QCOMPARE(ev.overall, Response::Baseline);
        QCOMPARE(ev.sum, 50.0);
        QVERIFY(reportText(t, 0).contains(QStringLiteral("50,0 mm (basal)")));
        QVERIFY(warnings(t).isEmpty());
    }

    void partialAndStable()
    {
        Tracking t = base();
        add(t, QStringLiteral("1.2"), QStringLiteral("20260401"), 20, 15);   // 35 mm: -30% → RP
        Evaluation ev = evaluate(t, 1);
        QCOMPARE(ev.target, Response::PR);
        QCOMPARE(ev.overall, Response::PR);
        QCOMPARE(ev.changeFromBaseline, -30.0);
        add(t, QStringLiteral("1.3"), QStringLiteral("20260201"), 26, 18);   // data no meio: reordena (44 mm: -12% → DE)
        QCOMPARE(t.examIndex(QStringLiteral("1.3")), 1);
        ev = evaluate(t, 1);
        QCOMPARE(ev.overall, Response::SD);
    }

    void progressionFromNadir()
    {
        Tracking t = base();
        add(t, QStringLiteral("1.2"), QStringLiteral("20260401"), 15, 10);   // 25 (nadir)
        add(t, QStringLiteral("1.3"), QStringLiteral("20260701"), 19, 11);   // 30: +20% do nadir e +5 mm → DP
        Evaluation ev = evaluate(t, 2);
        QCOMPARE(ev.nadir, 25.0);
        QCOMPARE(ev.target, Response::PD);
        QCOMPARE(ev.overall, Response::PD);
        // +20% mas só 4 mm absolutos: não é progressão
        Tracking s = base();
        add(s, QStringLiteral("1.2"), QStringLiteral("20260401"), 10, 10);   // 20 (nadir)
        add(s, QStringLiteral("1.3"), QStringLiteral("20260701"), 13, 11);   // 24: +20%, +4 mm
        QCOMPARE(evaluate(s, 2).target, Response::PR);   // ainda -52% do basal
    }

    void completeResponse()
    {
        Tracking t = base();
        add(t, QStringLiteral("1.2"), QStringLiteral("20260401"), 0, 8);   // fígado sumiu, linfonodo < 10 mm
        Evaluation ev = evaluate(t, 1);
        QCOMPARE(ev.target, Response::CR);
        QCOMPARE(ev.overall, Response::CR);
        t.exams[1].nonTarget = NonTarget::Present;   // não-alvo ainda presente: RP
        QCOMPARE(evaluate(t, 1).overall, Response::PR);
        t.exams[1].nonTarget = NonTarget::Absent;
        t.exams[1].newLesion = true;                 // lesão nova: DP
        QCOMPARE(evaluate(t, 1).overall, Response::PD);
    }

    void nonTargetAndMissing()
    {
        Tracking t = base();
        add(t, QStringLiteral("1.2"), QStringLiteral("20260401"), 29, 19);
        t.exams[1].nonTarget = NonTarget::Progression;
        QCOMPARE(evaluate(t, 1).overall, Response::PD);
        Exam& e = t.examFor(QStringLiteral("1.3"), QStringLiteral("20260701"));
        e.diameters[1] = 28;   // linfonodo não medido
        QCOMPARE(evaluate(t, 2).target, Response::NE);
        QCOMPARE(evaluate(t, 2).overall, Response::NE);
    }

    void warningsAndReport()
    {
        Tracking t = base();
        t.exams[0].diameters[2] = 12;   // linfonodo-alvo < 15 mm
        for (int i = 0; i < 4; ++i)
            t.addLesion(QStringLiteral("pulmão, lobo superior"), false);
        const QString w = warnings(t);
        QVERIFY(w.contains(QStringLiteral("Mais de 5")));
        QVERIFY(w.contains(QStringLiteral("pulmão")));
        QVERIFY(w.contains(QStringLiteral("15 mm")));
        Tracking r = base();
        r.criteria = Criteria::mRecist;
        add(r, QStringLiteral("1.2"), QStringLiteral("20260401"), 20, 15);
        const QString text = reportText(r, 1);
        QVERIFY(text.startsWith(QStringLiteral("AVALIAÇÃO DE RESPOSTA (mRECIST):")));
        QVERIFY(text.contains(QStringLiteral("01/01/2026")));
        QVERIFY(text.contains(QStringLiteral("30,0 mm → 20,0 mm")));
        QVERIFY(text.contains(QStringLiteral("-30,0%")));
        QVERIFY(text.contains(QStringLiteral("resposta parcial (rp)")));
    }

    void persistence()
    {
        remove(QStringLiteral("P1"));
        QVERIFY(load(QStringLiteral("P1")).lesions.empty());
        Tracking t = base();
        t.patientName = QStringLiteral("TESTE");
        t.criteria = Criteria::mRecist;
        add(t, QStringLiteral("1.2"), QStringLiteral("20260401"), 20, 15);
        t.exams[1].nonTarget = NonTarget::Present;
        t.exams[1].newLesion = true;
        save(t);
        const Tracking l = load(QStringLiteral("P1"));
        QCOMPARE(l.criteria, Criteria::mRecist);
        QCOMPARE(int(l.lesions.size()), 2);
        QVERIFY(l.lesions[1].lymphNode);
        QCOMPARE(int(l.exams.size()), 2);
        QCOMPARE(l.exams[1].diameters.at(1), 20.0);
        QCOMPARE(l.exams[1].nonTarget, NonTarget::Present);
        QVERIFY(l.exams[1].newLesion);
        Tracking m = l;
        m.removeLesion(1);
        QCOMPARE(int(m.lesions.size()), 1);
        QVERIFY(m.exams[1].diameters.count(1) == 0);
        remove(QStringLiteral("P1"));
    }
};

QTEST_GUILESS_MAIN(RecistTest)
#include "recist_test.moc"
