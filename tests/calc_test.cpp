// Calculadoras: cada caso confere a categoria nos limites das tabelas publicadas.
#include <QtTest>

#include "core/Calculators.h"

using namespace calc;

class CalcTest : public QObject {
    Q_OBJECT
private slots:
    void washout()
    {
        using namespace calc;
        QCOMPARE(absoluteWashout(20, 100, 50), 62.5);
        QCOMPARE(relativeWashout(100, 50), 50.0);
        WashoutInput in;
        in.unenhancedHu = 8;   // ≤ 10 UH: adenoma rico em lipídio, sem precisar das outras fases
        QCOMPARE(calc::adrenalWashout(in).category, QStringLiteral("Adenoma rico em lipídio"));
        in.unenhancedHu = 30;
        in.portalHu = 100;
        in.delayedHu = 75;   // absoluto 35,7%, relativo 25%
        QCOMPARE(calc::adrenalWashout(in).category, QStringLiteral("Indeterminado"));
        in.delayedHu = 55;   // absoluto 64%
        QCOMPARE(calc::adrenalWashout(in).category, QStringLiteral("Compatível com adenoma"));
        QVERIFY(calc::adrenalWashout(in).reportText.contains(QStringLiteral("64%")));
        in.hasUnenhanced = false;
        in.delayedHu = 58;   // só relativo: 42%
        QCOMPARE(calc::adrenalWashout(in).category, QStringLiteral("Compatível com adenoma"));
        in.delayedHu = 120;  // tardia > portal
        QVERIFY(!calc::adrenalWashout(in).valid);
    }

    void fleischnerSolid()
    {
        FleischnerInput in;
        in.sizeMm = 5.4;   // arredonda para 5
        QVERIFY(fleischner(in).recommendation.contains(QStringLiteral("Sem necessidade")));
        in.highRisk = true;
        QVERIFY(fleischner(in).recommendation.contains(QStringLiteral("opcional em 12 meses")));
        in.sizeMm = 5.6;   // arredonda para 6
        in.highRisk = false;
        QVERIFY(fleischner(in).recommendation.startsWith(QStringLiteral("TC em 6 a 12 meses")));
        in.sizeMm = 8.4;   // 8: ainda 6 a 8
        QVERIFY(fleischner(in).category.contains(QStringLiteral("6 a 8 mm")));
        in.multiple = true;
        QVERIFY(fleischner(in).recommendation.startsWith(QStringLiteral("TC em 3 a 6 meses")));
        in.multiple = false;
        in.sizeMm = 9;
        QVERIFY(fleischner(in).recommendation.contains(QStringLiteral("PET-TC")));
        QVERIFY(fleischner(in).reportText.contains(QStringLiteral("9,0 mm")));
        in.sizeMm = 0;
        QVERIFY(!fleischner(in).valid);
    }

    void fleischnerSubsolid()
    {
        FleischnerInput in;
        in.type = NoduleType::GroundGlass;
        in.sizeMm = 5;
        QVERIFY(fleischner(in).recommendation.contains(QStringLiteral("Sem necessidade")));
        in.sizeMm = 7;
        QVERIFY(fleischner(in).recommendation.contains(QStringLiteral("a cada 2 anos até completar 5 anos")));
        in.type = NoduleType::PartSolid;
        in.solidMm = 4;
        QVERIFY(fleischner(in).recommendation.contains(QStringLiteral("TC anual por 5 anos")));
        in.solidMm = 6;
        QVERIFY(fleischner(in).recommendation.contains(QStringLiteral("altamente suspeito")));
        in.multiple = true;
        in.sizeMm = 4;
        QVERIFY(fleischner(in).recommendation.contains(QStringLiteral("2 e 4 anos")));
    }

    void lungRadsSolid()
    {
        LungRadsInput in;
        auto cat = [&](double s, ScreenStatus st) {
            in.sizeMm = s;
            in.status = st;
            return lungRads(in).category;
        };
        QCOMPARE(cat(5.9, ScreenStatus::Baseline), QStringLiteral("Lung-RADS 2"));
        QCOMPARE(cat(6.0, ScreenStatus::Baseline), QStringLiteral("Lung-RADS 3"));
        QCOMPARE(cat(8.0, ScreenStatus::Baseline), QStringLiteral("Lung-RADS 4A"));
        QCOMPARE(cat(15.0, ScreenStatus::Baseline), QStringLiteral("Lung-RADS 4B"));
        QCOMPARE(cat(3.9, ScreenStatus::New), QStringLiteral("Lung-RADS 2"));
        QCOMPARE(cat(4.0, ScreenStatus::New), QStringLiteral("Lung-RADS 3"));
        QCOMPARE(cat(6.0, ScreenStatus::New), QStringLiteral("Lung-RADS 4A"));
        QCOMPARE(cat(8.0, ScreenStatus::New), QStringLiteral("Lung-RADS 4B"));
        QCOMPARE(cat(7.0, ScreenStatus::Growing), QStringLiteral("Lung-RADS 4A"));
        QCOMPARE(cat(9.0, ScreenStatus::Growing), QStringLiteral("Lung-RADS 4B"));
        QCOMPARE(cat(7.0, ScreenStatus::Stable), QStringLiteral("Lung-RADS 2"));
        QCOMPARE(cat(10.0, ScreenStatus::Stable), QStringLiteral("Lung-RADS 3"));
        in.juxtapleural = true;
        QCOMPARE(cat(9.0, ScreenStatus::Baseline), QStringLiteral("Lung-RADS 2"));
        in.juxtapleural = false;
        in.suspiciousFeatures = true;
        QCOMPARE(cat(7.0, ScreenStatus::Baseline), QStringLiteral("Lung-RADS 4X"));
        in.suspiciousFeatures = false;
        in.significantOther = true;
        QCOMPARE(cat(5.0, ScreenStatus::Baseline), QStringLiteral("Lung-RADS 2S"));
        in.significantOther = false;
        in.sizeMm = 7;
        QVERIFY(lungRads(in).recommendation.contains(QStringLiteral("6 meses")));
        QVERIFY(lungRads(in).reportText.contains(QStringLiteral("Conduta sugerida: TC de baixa dose")));
    }

    void lungRadsSubsolid()
    {
        LungRadsInput in;
        in.type = NoduleType::PartSolid;
        in.sizeMm = 5;
        QCOMPARE(lungRads(in).category, QStringLiteral("Lung-RADS 2"));
        in.sizeMm = 10; in.solidMm = 5;
        QCOMPARE(lungRads(in).category, QStringLiteral("Lung-RADS 3"));
        in.solidMm = 7;
        QCOMPARE(lungRads(in).category, QStringLiteral("Lung-RADS 4A"));
        in.solidMm = 8;
        QCOMPARE(lungRads(in).category, QStringLiteral("Lung-RADS 4B"));
        in.status = ScreenStatus::New; in.sizeMm = 5; in.solidMm = 2;
        QCOMPARE(lungRads(in).category, QStringLiteral("Lung-RADS 3"));
        in.sizeMm = 12; in.solidMm = 3;
        QCOMPARE(lungRads(in).category, QStringLiteral("Lung-RADS 4A"));
        in.solidMm = 4;
        QCOMPARE(lungRads(in).category, QStringLiteral("Lung-RADS 4B"));
        in = LungRadsInput();
        in.type = NoduleType::GroundGlass;
        in.sizeMm = 29;
        QCOMPARE(lungRads(in).category, QStringLiteral("Lung-RADS 2"));
        in.sizeMm = 30;
        QCOMPARE(lungRads(in).category, QStringLiteral("Lung-RADS 3"));
        in.status = ScreenStatus::Stable;
        QCOMPARE(lungRads(in).category, QStringLiteral("Lung-RADS 2"));
        in = LungRadsInput();
        in.noNodules = true;
        QCOMPARE(lungRads(in).category, QStringLiteral("Lung-RADS 1"));
        in.incomplete = true;
        QCOMPARE(lungRads(in).category, QStringLiteral("Lung-RADS 0"));
    }

    void tiradsLevels()
    {
        TiradsInput in;   // sólido (2) hipoecoico (2) = 4: TR4
        QCOMPARE(tiradsPoints(in), 4);
        in.sizeMm = 15;
        Result r = tirads(in);
        QVERIFY(r.category.startsWith(QStringLiteral("ACR TI-RADS TR4")));
        QVERIFY(r.recommendation.startsWith(QStringLiteral("PAAF")));
        in.sizeMm = 12;
        QVERIFY(tirads(in).recommendation.startsWith(QStringLiteral("Seguimento")));
        in.sizeMm = 8;
        QVERIFY(tirads(in).recommendation.startsWith(QStringLiteral("Sem indicação")));
        in.tallerThanWide = true; in.punctate = true;   // 4 + 3 + 3 = 10: TR5
        QCOMPARE(tiradsPoints(in), 10);
        in.sizeMm = 10;
        QVERIFY(tirads(in).category.startsWith(QStringLiteral("ACR TI-RADS TR5")));
        QVERIFY(tirads(in).recommendation.startsWith(QStringLiteral("PAAF")));
        in = TiradsInput();
        in.composition = TrComposition::Spongiform; in.punctate = true;   // espongiforme: 0
        QCOMPARE(tiradsPoints(in), 0);
        QVERIFY(tirads(in).category.contains(QStringLiteral("TR1")));
        in = TiradsInput();
        in.composition = TrComposition::Mixed; in.echo = TrEcho::HyperIso;   // 2: TR2
        QVERIFY(tirads(in).category.contains(QStringLiteral("TR2")));
        in.composition = TrComposition::Solid;   // 3: TR3
        in.sizeMm = 25;
        QVERIFY(tirads(in).category.contains(QStringLiteral("TR3")));
        QVERIFY(tirads(in).recommendation.startsWith(QStringLiteral("PAAF")));
        QVERIFY(tirads(in).reportText.contains(QStringLiteral("2,5 cm")));
    }

    void bosniakClasses()
    {
        BosniakInput in;
        QCOMPARE(bosniak(in).category, QStringLiteral("Bosniak I"));
        in.septa = 2;
        QCOMPARE(bosniak(in).category, QStringLiteral("Bosniak II"));
        in.septa = 4;
        QCOMPARE(bosniak(in).category, QStringLiteral("Bosniak IIF"));
        in.septa = 1; in.septaMm = 3;
        QCOMPARE(bosniak(in).category, QStringLiteral("Bosniak IIF"));
        in.septaMm = 4;
        QCOMPARE(bosniak(in).category, QStringLiteral("Bosniak III"));
        in.septaMm = 2; in.irregular = true;
        QCOMPARE(bosniak(in).category, QStringLiteral("Bosniak III"));
        in.nodule = true;
        QCOMPARE(bosniak(in).category, QStringLiteral("Bosniak IV"));
        in = BosniakInput();
        in.wallMm = 3;
        QCOMPARE(bosniak(in).category, QStringLiteral("Bosniak IIF"));
        in.kind = BosniakKind::Hyperattenuating;
        QCOMPARE(bosniak(in).category, QStringLiteral("Bosniak II"));
        QVERIFY(bosniak(in).recommendation.contains(QStringLiteral("Sem necessidade")));
    }

    void biradsText()
    {
        BiradsInput in;
        in.category = QStringLiteral("4b");
        in.density = QLatin1Char('c');
        const Result r = birads(in);
        QCOMPARE(r.category, QStringLiteral("BI-RADS 4B"));
        QVERIFY(r.risk.contains(QStringLiteral("50%")));
        QVERIFY(r.reportText.startsWith(QStringLiteral("Mamas heterogeneamente densas")));
        in.modality = QStringLiteral("US");
        QVERIFY(birads(in).reportText.startsWith(QStringLiteral("Categoria BI-RADS 4B (ultrassonografia)")));
        in.category = QStringLiteral("7");
        QVERIFY(!birads(in).valid);
    }

    void liradsTable()
    {
        LiradsInput in;
        auto cat = [&](double s, bool aphe, bool wo, bool cap, bool gr) {
            in.sizeMm = s; in.aphe = aphe; in.washout = wo; in.capsule = cap; in.growth = gr;
            return lirads(in).category;
        };
        QCOMPARE(cat(15, false, false, false, false), QStringLiteral("LR-3"));
        QCOMPARE(cat(25, false, true, true, false), QStringLiteral("LR-4"));
        QCOMPARE(cat(8, true, false, false, false), QStringLiteral("LR-3"));
        QCOMPARE(cat(8, true, true, true, false), QStringLiteral("LR-4"));
        QCOMPARE(cat(15, true, false, false, false), QStringLiteral("LR-3"));
        QCOMPARE(cat(15, true, false, true, false), QStringLiteral("LR-4"));
        QCOMPARE(cat(15, true, true, false, false), QStringLiteral("LR-5"));
        QCOMPARE(cat(15, true, false, false, true), QStringLiteral("LR-5"));
        QCOMPARE(cat(15, true, false, true, true), QStringLiteral("LR-5"));
        QCOMPARE(cat(20, true, false, false, false), QStringLiteral("LR-4"));
        QCOMPARE(cat(20, true, false, true, false), QStringLiteral("LR-5"));
        // auxiliares: não sobem para LR-5; descem uma categoria
        in.ancillaryMalignancy = true;
        QCOMPARE(cat(15, true, false, true, false), QStringLiteral("LR-4"));
        QCOMPARE(cat(15, false, false, false, false), QStringLiteral("LR-4"));
        in.ancillaryMalignancy = false; in.ancillaryBenign = true;
        QCOMPARE(cat(15, true, true, false, false), QStringLiteral("LR-4"));
        in.ancillaryMalignancy = true;   // os dois: sem ajuste
        QCOMPARE(cat(15, true, true, false, false), QStringLiteral("LR-5"));
        in = LiradsInput();
        in.lrM = true;
        QCOMPARE(lirads(in).category, QStringLiteral("LR-M"));
        in.tumorInVein = true;
        QCOMPARE(lirads(in).category, QStringLiteral("LR-TIV"));
    }

    void piradsRules()
    {
        PiradsInput in;
        in.dwi = 3;
        QCOMPARE(pirads(in).category, QStringLiteral("PI-RADS 3"));
        in.dcePositive = true;
        QCOMPARE(pirads(in).category, QStringLiteral("PI-RADS 4"));
        in.dwi = 2;
        QCOMPARE(pirads(in).category, QStringLiteral("PI-RADS 2"));   // DCE só modifica DWI 3
        in = PiradsInput();
        in.zone = ProstateZone::Transition;
        in.t2 = 2; in.dwi = 3;
        QCOMPARE(pirads(in).category, QStringLiteral("PI-RADS 2"));
        in.dwi = 4;
        QCOMPARE(pirads(in).category, QStringLiteral("PI-RADS 3"));
        in.t2 = 3; in.dwi = 4;
        QCOMPARE(pirads(in).category, QStringLiteral("PI-RADS 3"));
        in.dwi = 5;
        QCOMPARE(pirads(in).category, QStringLiteral("PI-RADS 4"));
        in.t2 = 5; in.dwi = 1;
        QCOMPARE(pirads(in).category, QStringLiteral("PI-RADS 5"));
        in.t2 = 0;
        QVERIFY(!pirads(in).valid);
    }

    void oradsRules()
    {
        OradsInput in;
        in.sizeCm = 2.5;
        QCOMPARE(orads(in).category, QStringLiteral("O-RADS US 1"));
        in.postmenopausal = true;
        QCOMPARE(orads(in).category, QStringLiteral("O-RADS US 2"));
        in.sizeCm = 7;
        QVERIFY(orads(in).recommendation.contains(QStringLiteral("12 meses")));
        in.sizeCm = 10;
        QCOMPARE(orads(in).category, QStringLiteral("O-RADS US 3"));
        in = OradsInput();
        in.lesion = OradsLesion::MultiSmooth; in.sizeCm = 6; in.colorScore = 2;
        QCOMPARE(orads(in).category, QStringLiteral("O-RADS US 3"));
        in.colorScore = 4;
        QCOMPARE(orads(in).category, QStringLiteral("O-RADS US 4"));
        in.lesion = OradsLesion::UniSolid; in.papillary = 3;
        QCOMPARE(orads(in).category, QStringLiteral("O-RADS US 4"));
        in.papillary = 4;
        QCOMPARE(orads(in).category, QStringLiteral("O-RADS US 5"));
        in.lesion = OradsLesion::BiMultiSolid; in.colorScore = 2;
        QCOMPARE(orads(in).category, QStringLiteral("O-RADS US 4"));
        in.colorScore = 3;
        QCOMPARE(orads(in).category, QStringLiteral("O-RADS US 5"));
        in.lesion = OradsLesion::SolidSmooth; in.colorScore = 1;
        QCOMPARE(orads(in).category, QStringLiteral("O-RADS US 3"));
        in.colorScore = 4;
        QCOMPARE(orads(in).category, QStringLiteral("O-RADS US 5"));
        in.lesion = OradsLesion::SolidIrregular; in.colorScore = 1;
        QCOMPARE(orads(in).category, QStringLiteral("O-RADS US 5"));
        in = OradsInput();
        in.sizeCm = 2; in.ascitesOrNodules = true;
        QCOMPARE(orads(in).category, QStringLiteral("O-RADS US 5"));
    }
};

QTEST_GUILESS_MAIN(CalcTest)
#include "calc_test.moc"
