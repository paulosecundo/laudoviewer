#include "Session.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

namespace session {

QString storagePath()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("sessao.json"));
}

void write(const QJsonObject& state)
{
    QDir().mkpath(QFileInfo(storagePath()).absolutePath());
    QSaveFile f(storagePath());   // grava inteiro ou nada (um travamento no meio não corrompe a anterior)
    if (!f.open(QIODevice::WriteOnly))
        return;
    f.write(QJsonDocument(state).toJson(QJsonDocument::Compact));
    f.commit();
}

QJsonObject read()
{
    QFile f(storagePath());
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

void clear()
{
    QFile::remove(storagePath());
}

void markRunning(bool running)
{
    QSettings s;
    s.setValue(QStringLiteral("sessao/emUso"), running);
    s.sync();
}

bool wasRunning()
{
    return QSettings().value(QStringLiteral("sessao/emUso"), false).toBool();
}

} // namespace session
