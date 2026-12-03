#include "MediaExporter.h"
#include "DicomUtils.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QSet>
#include <QTextStream>

#include "dcmtk/dcmdata/dcddirif.h"

using namespace dicomutil;

qint64 media::totalSize(const QStringList& files)
{
    qint64 n = 0;
    for (const QString& f : files)
        n += QFileInfo(f).size();
    return n;
}

static bool copyTree(const QString& from, const QString& to, QStringList* errors)
{
    QDir src(from);
    QDirIterator it(from, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    bool ok = true;
    while (it.hasNext()) {
        const QString f = it.next();
        const QString rel = src.relativeFilePath(f);
        // Não leva a biblioteca de exames, configurações locais nem arquivos de depuração
        if (rel.endsWith(QLatin1String(".pdb")) || rel.endsWith(QLatin1String(".ilk")) || rel.endsWith(QLatin1String(".db")))
            continue;
        const QString dst = QDir(to).filePath(rel);
        QDir().mkpath(QFileInfo(dst).absolutePath());
        if (!QFile::exists(dst) && !QFile::copy(f, dst)) {
            ok = false;
            if (errors)
                *errors << QStringLiteral("Falha ao copiar %1").arg(rel);
        }
    }
    return ok;
}

static void writeText(const QString& path, const QString& text)
{
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QByteArray data = text.toUtf8();
        data.replace("\n", "\r\n"); // Windows
        f.write(data);
    }
}

media::Result media::exportFiles(const QStringList& files, const QString& outDir, const Options& opt,
                                 std::atomic<int>* progress)
{
    Result r;
    QDir out(outDir);
    if (!out.mkpath(QStringLiteral("."))) {
        r.errors << QStringLiteral("Não foi possível criar %1").arg(outDir);
        return r;
    }
    if (out.exists(QStringLiteral("DICOMDIR")) || out.exists(QStringLiteral("DICOM"))) {
        r.errors << QStringLiteral("A pasta de destino já tem um DICOMDIR ou uma pasta DICOM. Escolha uma pasta vazia.");
        return r;
    }

    // DICOM/Pnnnnnnn/Snnnnnnn/SEnnnnnn/IMnnnnnn (PS3.10: maiúsculas, até 8 caracteres, sem extensão)
    QHash<QString, QString> patientDir, studyDir, seriesDir;
    QHash<QString, int> studiesPerPatient, seriesPerStudy, imagesPerSeries;
    QSet<QString> seen;
    QStringList relPaths;
    for (const QString& path : files) {
        if (progress)
            ++(*progress);
        DcmFileFormat ff;
        if (ff.loadFile(toOFFilename(path), EXS_Unknown, EGL_noChange, 4096).bad()) {
            ++r.failed;
            r.errors << QStringLiteral("Não foi possível ler %1").arg(path);
            continue;
        }
        DcmDataset* ds = ff.getDataset();
        const QString sop = getString(ds, DCM_SOPInstanceUID);
        if (sop.isEmpty() || seen.contains(sop))
            continue;
        seen.insert(sop);
        const QString pat = getString(ds, DCM_PatientID) + QLatin1Char('|') + getString(ds, DCM_PatientName);
        const QString study = getString(ds, DCM_StudyInstanceUID);
        const QString series = getString(ds, DCM_SeriesInstanceUID);
        if (!patientDir.contains(pat))
            patientDir.insert(pat, QStringLiteral("P%1").arg(patientDir.size() + 1, 7, 10, QLatin1Char('0')));
        if (!studyDir.contains(study))
            studyDir.insert(study, patientDir[pat] + QStringLiteral("/S%1").arg(++studiesPerPatient[pat], 7, 10, QLatin1Char('0')));
        if (!seriesDir.contains(series))
            seriesDir.insert(series, studyDir[study] + QStringLiteral("/SE%1").arg(++seriesPerStudy[study], 6, 10, QLatin1Char('0')));
        const QString rel = QStringLiteral("DICOM/%1/IM%2").arg(seriesDir[series]).arg(++imagesPerSeries[series], 6, 10, QLatin1Char('0'));
        const QString dst = out.filePath(rel);
        out.mkpath(QFileInfo(dst).absolutePath());
        if (!QFile::copy(path, dst)) {
            ++r.failed;
            r.errors << QStringLiteral("Falha ao copiar %1").arg(path);
            continue;
        }
        r.bytes += QFileInfo(dst).size();
        relPaths << rel;
        ++r.files;
    }
    if (relPaths.isEmpty()) {
        r.errors << QStringLiteral("Nenhum arquivo DICOM exportado");
        return r;
    }

    // DICOMDIR. Algumas versões do DCMTK leem os arquivos relativos à pasta atual (como o dcmmkdir), então
    // entramos na pasta de destino enquanto o DICOMDIR é montado.
    static QMutex cwdMutex;
    QMutexLocker cwdLock(&cwdMutex);
    const QString previousCwd = QDir::currentPath();
    QDir::setCurrent(out.absolutePath());
    DicomDirInterface ddir;
    ddir.disableTransferSyntaxCheck(OFTrue); // mantém a compressão original (JPEG, JPEG-LS, RLE)
    ddir.enableInventMode(OFTrue);           // completa atributos obrigatórios ausentes
    const QString dicomDirPath = out.filePath(QStringLiteral("DICOMDIR"));
    OFCondition c = ddir.createNewDicomDir(DicomDirInterface::AP_GeneralPurpose, OFFilename("DICOMDIR"),
                                           OFString(opt.fileSetId.left(16).toLatin1().constData()));
    for (const QString& rel : relPaths) {
        if (c.bad())
            break;
        const OFCondition a = ddir.addDicomFile(OFFilename(rel.toLatin1().constData()));
        if (a.bad())
            r.errors << QStringLiteral("DICOMDIR: %1 (%2)").arg(rel, QString::fromLatin1(a.text()));
    }
    if (c.good())
        c = ddir.writeDicomDir();
    QDir::setCurrent(previousCwd);
    if (c.good())
        r.dicomDir = dicomDirPath;
    else
        r.errors << QStringLiteral("Falha ao gravar o DICOMDIR: %1").arg(QString::fromLatin1(c.text()));

    // Visualizador
    if (!opt.viewerDir.isEmpty() && QFileInfo::exists(opt.viewerDir)) {
        copyTree(opt.viewerDir, out.filePath(QStringLiteral("LaudoViewer")), &r.errors);
        writeText(out.filePath(QStringLiteral("ABRIR EXAMES.bat")),
                  QStringLiteral("@echo off\n"
                                 "start \"\" \"%~dp0LaudoViewer\\LaudoViewer.exe\" --sem-banco \"%~dp0DICOM\"\n"));
    }
    writeText(out.filePath(QStringLiteral("LEIA-ME.txt")),
              QStringLiteral("Exames de imagem em formato DICOM.\n\n"
                             "- Para abrir no Windows: clique duas vezes em \"ABRIR EXAMES.bat\" (se houver).\n"
                             "- Em qualquer visualizador DICOM: abra o arquivo DICOMDIR ou a pasta DICOM.\n\n"
                             "Este disco contém dados de saúde. Guarde em local seguro.\n"));
    return r;
}
