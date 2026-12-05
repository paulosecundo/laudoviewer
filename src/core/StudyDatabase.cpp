#include "StudyDatabase.h"
#include "DicomUtils.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QMutex>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

using namespace dicomutil;

static QMutex s_writeMutex; // SQLite: uma escrita por vez

namespace {
// Cada thread recebe um número único (o endereço da QThread pode ser reaproveitado por outra thread).
std::atomic<int> s_threadCounter{0};
thread_local const int t_threadId = ++s_threadCounter;
} // namespace

StudyDatabase::StudyDatabase(const QString& libraryDir)
    : m_libraryDir(QDir(libraryDir).absolutePath()),
      m_connPrefix(QStringLiteral("laudo_db_") + QUuid::createUuid().toString(QUuid::Id128) + QLatin1Char('_'))
{
}

StudyDatabase::~StudyDatabase()
{
    const QStringList names = QSqlDatabase::connectionNames();
    for (const QString& n : names)
        if (n.startsWith(m_connPrefix)) {
            {
                QSqlDatabase d = QSqlDatabase::database(n, false);
                if (d.isOpen())
                    d.close();
            }
            QSqlDatabase::removeDatabase(n);
        }
}

QString StudyDatabase::databasePath() const
{
    return QDir(m_libraryDir).filePath(QStringLiteral("laudoviewer.db"));
}

void StudyDatabase::releaseThreadConnection()
{
    const QString name = m_connPrefix + QString::number(t_threadId);
    if (!QSqlDatabase::contains(name))
        return;
    {
        QSqlDatabase d = QSqlDatabase::database(name, false);
        d.close();
    }
    QSqlDatabase::removeDatabase(name);
}

QSqlDatabase StudyDatabase::db() const
{
    const QString name = m_connPrefix + QString::number(t_threadId);
    if (QSqlDatabase::contains(name))
        return QSqlDatabase::database(name);
    QSqlDatabase d = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
    d.setDatabaseName(databasePath());
    d.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=10000"));
    d.open();
    QSqlQuery(d).exec(QStringLiteral("PRAGMA foreign_keys=ON"));
    return d;
}

bool StudyDatabase::open(QString* error)
{
    if (!QDir().mkpath(m_libraryDir)) {
        if (error)
            *error = QStringLiteral("Não foi possível criar a pasta %1").arg(m_libraryDir);
        return false;
    }
    QSqlDatabase d = db();
    if (!d.isOpen()) {
        if (error)
            *error = d.lastError().text();
        return false;
    }
    QSqlQuery q(d);
    const char* schema[] = {
        "PRAGMA journal_mode=WAL",
        "CREATE TABLE IF NOT EXISTS studies (study_uid TEXT PRIMARY KEY, patient_name TEXT, patient_id TEXT,"
        " patient_name_norm TEXT, birth_date TEXT, sex TEXT, study_date TEXT, study_time TEXT, description TEXT, accession TEXT,"
        " institution TEXT, modalities TEXT, num_series INTEGER DEFAULT 0, num_images INTEGER DEFAULT 0,"
        " source TEXT, added_at TEXT)",
        "CREATE TABLE IF NOT EXISTS series (series_uid TEXT PRIMARY KEY, study_uid TEXT REFERENCES studies"
        " ON DELETE CASCADE, modality TEXT, description TEXT, series_number INTEGER)",
        "CREATE TABLE IF NOT EXISTS instances (sop_uid TEXT PRIMARY KEY, series_uid TEXT REFERENCES series"
        " ON DELETE CASCADE, study_uid TEXT, path TEXT, instance_number INTEGER)",
        "CREATE INDEX IF NOT EXISTS idx_inst_study ON instances(study_uid)",
        "CREATE INDEX IF NOT EXISTS idx_study_patient ON studies(patient_id)",
        "CREATE INDEX IF NOT EXISTS idx_study_date ON studies(study_date)",
    };
    for (const char* sql : schema)
        if (!q.exec(QString::fromLatin1(sql))) {
            if (error)
                *error = q.lastError().text();
            return false;
        }
    return true;
}

QString StudyDatabase::normalizeText(const QString& s)
{
    QString out;
    for (QChar c : s.normalized(QString::NormalizationForm_D))
        if (c.category() != QChar::Mark_NonSpacing)
            out += c.toUpper();
    return out.simplified();
}

static QString sanitize(const QString& s, int maxLen = 40)
{
    QString out;
    for (QChar c : s) {
        if (c.isLetterOrNumber() && c.unicode() < 128)
            out += c;
        else if (!out.endsWith(QLatin1Char('_')))
            out += QLatin1Char('_');
    }
    out = out.left(maxLen);
    while (out.endsWith(QLatin1Char('_')))
        out.chop(1);
    return out.isEmpty() ? QStringLiteral("SEM_ID") : out;
}

QString StudyDatabase::relativeStoragePath(DcmDataset* ds)
{
    const QString pid = sanitize(getString(ds, DCM_PatientID));
    const QString date = sanitize(getString(ds, DCM_StudyDate), 8);
    const QString studyUid = getString(ds, DCM_StudyInstanceUID);
    const QString hash = QString::fromLatin1(
        QCryptographicHash::hash(studyUid.toLatin1(), QCryptographicHash::Sha1).toHex().left(8));
    const int seriesNo = getInt(ds, DCM_SeriesNumber);
    QString sop = sanitize(getString(ds, DCM_SOPInstanceUID), 64);
    if (sop == QLatin1String("SEM_ID"))
        sop = QUuid::createUuid().toString(QUuid::Id128);
    return QStringLiteral("%1/%2_%3/S%4/%5.dcm").arg(pid, date, hash).arg(seriesNo, 4, 10, QLatin1Char('0')).arg(sop);
}

QString StudyDatabase::toStored(const QString& absPath) const
{
    const QString rel = QDir(m_libraryDir).relativeFilePath(absPath);
    return rel.startsWith(QLatin1String("..")) || QFileInfo(rel).isAbsolute() ? QDir::cleanPath(absPath) : rel;
}

QString StudyDatabase::toAbsolute(const QString& stored) const
{
    return QFileInfo(stored).isAbsolute() ? stored : QDir(m_libraryDir).filePath(stored);
}

bool StudyDatabase::registerInstance(DcmDataset* ds, const QString& storedPath, const QString& source, QString* error)
{
    const QString cs = getString(ds, DCM_SpecificCharacterSet);
    const QString studyUid = getString(ds, DCM_StudyInstanceUID);
    const QString seriesUid = getString(ds, DCM_SeriesInstanceUID);
    const QString sopUid = getString(ds, DCM_SOPInstanceUID);
    if (studyUid.isEmpty() || seriesUid.isEmpty() || sopUid.isEmpty()) {
        if (error)
            *error = QStringLiteral("Arquivo sem UIDs obrigatórios");
        return false;
    }
    QMutexLocker lock(&s_writeMutex);
    QSqlDatabase d = db();
    d.transaction();
    QSqlQuery q(d);
    q.prepare(QStringLiteral(
        "INSERT INTO studies (study_uid, patient_name, patient_name_norm, patient_id, birth_date, sex, study_date,"
        " study_time, description, accession, institution, source, added_at) VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?)"
        " ON CONFLICT(study_uid) DO NOTHING"));
    q.addBindValue(studyUid);
    const QString patientName = formatPersonName(getString(ds, DCM_PatientName, cs));
    q.addBindValue(patientName);
    q.addBindValue(normalizeText(patientName));
    q.addBindValue(getString(ds, DCM_PatientID, cs));
    q.addBindValue(getString(ds, DCM_PatientBirthDate));
    q.addBindValue(getString(ds, DCM_PatientSex));
    q.addBindValue(getString(ds, DCM_StudyDate));
    q.addBindValue(getString(ds, DCM_StudyTime));
    q.addBindValue(getString(ds, DCM_StudyDescription, cs));
    q.addBindValue(getString(ds, DCM_AccessionNumber, cs));
    q.addBindValue(getString(ds, DCM_InstitutionName, cs));
    q.addBindValue(source);
    q.addBindValue(QDateTime::currentDateTime().toString(Qt::ISODate));
    bool ok = q.exec();
    if (ok) {
        q.prepare(QStringLiteral("INSERT INTO series (series_uid, study_uid, modality, description, series_number)"
                                 " VALUES (?,?,?,?,?) ON CONFLICT(series_uid) DO NOTHING"));
        q.addBindValue(seriesUid);
        q.addBindValue(studyUid);
        q.addBindValue(getString(ds, DCM_Modality));
        q.addBindValue(getString(ds, DCM_SeriesDescription, cs));
        q.addBindValue(getInt(ds, DCM_SeriesNumber));
        ok = q.exec();
    }
    if (ok) {
        q.prepare(QStringLiteral("INSERT INTO instances (sop_uid, series_uid, study_uid, path, instance_number)"
                                 " VALUES (?,?,?,?,?) ON CONFLICT(sop_uid) DO UPDATE SET path=excluded.path"));
        q.addBindValue(sopUid);
        q.addBindValue(seriesUid);
        q.addBindValue(studyUid);
        q.addBindValue(storedPath);
        q.addBindValue(getInt(ds, DCM_InstanceNumber));
        ok = q.exec();
    }
    if (!ok) {
        if (error)
            *error = q.lastError().text();
        d.rollback();
        return false;
    }
    d.commit();
    return true;
}

void StudyDatabase::updateCounts(const QString& studyUid)
{
    QMutexLocker lock(&s_writeMutex);
    QSqlQuery q(db());
    q.prepare(QStringLiteral(
        "UPDATE studies SET"
        " num_images=(SELECT COUNT(*) FROM instances WHERE study_uid=:u),"
        " num_series=(SELECT COUNT(*) FROM series WHERE study_uid=:u),"
        " modalities=(SELECT GROUP_CONCAT(m, '/') FROM (SELECT DISTINCT modality AS m FROM series"
        "             WHERE study_uid=:u AND modality<>'' ORDER BY modality))"
        " WHERE study_uid=:u"));
    q.bindValue(QStringLiteral(":u"), studyUid);
    q.exec();
}

bool StudyDatabase::hasInstance(const QString& sopUid) const
{
    QSqlQuery q(db());
    q.prepare(QStringLiteral("SELECT 1 FROM instances WHERE sop_uid=?"));
    q.addBindValue(sopUid);
    return q.exec() && q.next();
}

ImportResult StudyDatabase::importFiles(const QStringList& files, bool copy, std::atomic<int>* progress,
                                        std::atomic<bool>* cancel, const QString& source)
{
    ImportResult r;
    QSet<QString> touched;
    for (const QString& path : files) {
        if (cancel && cancel->load())
            break;
        if (progress)
            ++(*progress);
        if (QFileInfo(path).size() < 64)
            continue;
        DcmFileFormat ff;
        if (ff.loadFile(toOFFilename(path), EXS_Unknown, EGL_noChange, 4096).bad())
            continue; // não é DICOM
        OFString mediaSop;
        ff.getMetaInfo()->findAndGetOFString(DCM_MediaStorageSOPClassUID, mediaSop);
        if (mediaSop == UID_MediaStorageDirectoryStorage)
            continue;
        DcmDataset* ds = ff.getDataset();
        const QString sop = getString(ds, DCM_SOPInstanceUID);
        if (sop.isEmpty() || hasInstance(sop)) {
            ++r.skipped;
            continue;
        }
        QString stored = toStored(QFileInfo(path).absoluteFilePath());
        if (copy) {
            const QString rel = relativeStoragePath(ds);
            const QString dst = QDir(m_libraryDir).filePath(rel);
            QDir().mkpath(QFileInfo(dst).absolutePath());
            if (!QFile::exists(dst) && !QFile::copy(path, dst)) {
                ++r.failed;
                r.errors << QStringLiteral("Falha ao copiar %1").arg(path);
                continue;
            }
            stored = rel;
        }
        QString err;
        if (registerInstance(ds, stored, source, &err)) {
            ++r.imported;
            touched.insert(getString(ds, DCM_StudyInstanceUID));
        } else {
            ++r.failed;
            r.errors << err;
        }
    }
    for (const QString& uid : touched)
        updateCounts(uid);
    r.studyUids = QStringList(touched.begin(), touched.end());
    return r;
}

QString StudyDatabase::storeDataset(DcmDataset* ds, const QString& source, QString* error)
{
    const QString rel = relativeStoragePath(ds);
    const QString dst = QDir(m_libraryDir).filePath(rel);
    QDir().mkpath(QFileInfo(dst).absolutePath());
    DcmFileFormat ff(ds);
    const OFCondition c = ff.saveFile(toOFFilename(dst), EXS_Unknown);
    if (c.bad()) {
        if (error)
            *error = QString::fromLatin1(c.text());
        return {};
    }
    if (!registerInstance(ds, rel, source, error))
        return {};
    updateCounts(getString(ds, DCM_StudyInstanceUID));
    return dst;
}

static StudyRow rowFrom(const QSqlQuery& q)
{
    StudyRow r;
    r.studyUid = q.value(0).toString();
    r.patientName = q.value(1).toString();
    r.patientId = q.value(2).toString();
    r.birthDate = q.value(3).toString();
    r.sex = q.value(4).toString();
    r.studyDate = q.value(5).toString();
    r.studyTime = q.value(6).toString();
    r.description = q.value(7).toString();
    r.accession = q.value(8).toString();
    r.institution = q.value(9).toString();
    r.modalities = q.value(10).toString();
    r.numSeries = q.value(11).toInt();
    r.numImages = q.value(12).toInt();
    r.source = q.value(13).toString();
    return r;
}

static const char* kStudyColumns =
    "SELECT study_uid, patient_name, patient_id, birth_date, sex, study_date, study_time, description,"
    " accession, institution, modalities, num_series, num_images, source FROM studies";

std::vector<StudyRow> StudyDatabase::search(const StudyQuery& qy) const
{
    QStringList where;
    QVariantList binds;
    if (!qy.patientName.trimmed().isEmpty()) {
        where << QStringLiteral("patient_name_norm LIKE ?");
        binds << QStringLiteral("%") + normalizeText(qy.patientName).replace(QLatin1Char(' '), QLatin1Char('%'))
                     + QStringLiteral("%");
    }
    if (!qy.patientId.trimmed().isEmpty()) {
        where << QStringLiteral("patient_id LIKE ?");
        binds << QStringLiteral("%") + qy.patientId.trimmed() + QStringLiteral("%");
    }
    if (qy.from.isValid()) {
        where << QStringLiteral("study_date >= ?");
        binds << qy.from.toString(QStringLiteral("yyyyMMdd"));
    }
    if (qy.to.isValid()) {
        where << QStringLiteral("study_date <= ?");
        binds << qy.to.toString(QStringLiteral("yyyyMMdd"));
    }
    if (!qy.modality.isEmpty()) {
        where << QStringLiteral("('/' || modalities || '/') LIKE ?");
        binds << QStringLiteral("%/") + qy.modality + QStringLiteral("/%");
    }
    if (!qy.text.trimmed().isEmpty()) {
        where << QStringLiteral("(description LIKE ? OR accession LIKE ?)");
        binds << QStringLiteral("%") + qy.text.trimmed() + QStringLiteral("%");
        binds << QStringLiteral("%") + qy.text.trimmed() + QStringLiteral("%");
    }
    QString sql = QString::fromLatin1(kStudyColumns);
    if (!where.isEmpty())
        sql += QStringLiteral(" WHERE ") + where.join(QStringLiteral(" AND "));
    sql += QStringLiteral(" ORDER BY study_date DESC, study_time DESC LIMIT %1").arg(qy.limit);
    QSqlQuery q(db());
    q.prepare(sql);
    for (const QVariant& b : binds)
        q.addBindValue(b);
    std::vector<StudyRow> out;
    if (q.exec())
        while (q.next())
            out.push_back(rowFrom(q));
    return out;
}

StudyRow StudyDatabase::study(const QString& studyUid) const
{
    QSqlQuery q(db());
    q.prepare(QString::fromLatin1(kStudyColumns) + QStringLiteral(" WHERE study_uid=?"));
    q.addBindValue(studyUid);
    if (q.exec() && q.next())
        return rowFrom(q);
    return {};
}

QStringList StudyDatabase::studyFiles(const QString& studyUid) const
{
    QSqlQuery q(db());
    q.prepare(QStringLiteral("SELECT path FROM instances WHERE study_uid=? ORDER BY series_uid, instance_number"));
    q.addBindValue(studyUid);
    QStringList out;
    if (q.exec())
        while (q.next())
            out << toAbsolute(q.value(0).toString());
    return out;
}

int StudyDatabase::instanceCount(const QString& studyUid) const
{
    QSqlQuery q(db());
    q.prepare(QStringLiteral("SELECT COUNT(*) FROM instances WHERE study_uid=?"));
    q.addBindValue(studyUid);
    return q.exec() && q.next() ? q.value(0).toInt() : 0;
}

bool StudyDatabase::deleteStudy(const QString& studyUid, bool deleteFiles, QString* error)
{
    if (deleteFiles) {
        QSqlQuery q(db());
        q.prepare(QStringLiteral("SELECT path FROM instances WHERE study_uid=?"));
        q.addBindValue(studyUid);
        QSet<QString> dirs;
        if (q.exec())
            while (q.next()) {
                const QString stored = q.value(0).toString();
                if (QFileInfo(stored).isAbsolute())
                    continue; // só apaga arquivos que estão dentro da biblioteca
                const QString abs = toAbsolute(stored);
                QFile::remove(abs);
                dirs.insert(QFileInfo(abs).absolutePath());
            }
        // Remove pastas que ficaram vazias (série → estudo → paciente)
        for (QString dir : dirs)
            for (int up = 0; up < 3 && dir.startsWith(m_libraryDir) && dir != m_libraryDir; ++up) {
                if (!QDir().rmdir(dir))
                    break;
                dir = QFileInfo(dir).absolutePath();
            }
    }
    QMutexLocker lock(&s_writeMutex);
    QSqlQuery q(db());
    q.prepare(QStringLiteral("DELETE FROM studies WHERE study_uid=?"));
    q.addBindValue(studyUid);
    if (!q.exec()) {
        if (error)
            *error = q.lastError().text();
        return false;
    }
    QSqlQuery q2(db());
    q2.prepare(QStringLiteral("DELETE FROM instances WHERE study_uid=?"));
    q2.addBindValue(studyUid);
    q2.exec();
    return true;
}

QStringList StudyDatabase::studiesAddedBefore(const QDateTime& limit) const
{
    QStringList out;
    QSqlQuery q(db());
    q.prepare(QStringLiteral("SELECT study_uid FROM studies WHERE added_at IS NOT NULL AND added_at <> '' AND added_at < ?"
                             " ORDER BY added_at"));
    q.addBindValue(limit.toString(Qt::ISODate));
    if (q.exec())
        while (q.next())
            out << q.value(0).toString();
    return out;
}

int StudyDatabase::deleteOlderThan(int days, const QSet<QString>& keep, std::atomic<bool>* cancel)
{
    if (days <= 0)
        return 0;
    int n = 0;
    for (const QString& uid : studiesAddedBefore(QDateTime::currentDateTime().addDays(-days))) {
        if (cancel && cancel->load())
            break;
        if (!keep.contains(uid) && deleteStudy(uid, true))
            ++n;
    }
    return n;
}
