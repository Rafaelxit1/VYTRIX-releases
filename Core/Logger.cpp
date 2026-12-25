#include "Logger.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QMutex>
#include <QMutexLocker>
#include <QStandardPaths>
#include <QTextStream>

#include <cstdio>

namespace {

QFile g_file;
QMutex g_mutex;
QString g_path;

void handler(QtMsgType type, const QMessageLogContext &, const QString &msg)
{
    const char *level = "INFO";
    switch (type) {
    case QtDebugMsg:    level = "DEBUG"; break;
    case QtInfoMsg:     level = "INFO"; break;
    case QtWarningMsg:  level = "WARN"; break;
    case QtCriticalMsg: level = "ERROR"; break;
    case QtFatalMsg:    level = "FATAL"; break;
    }

    const QString line = QStringLiteral("%1 [%2] %3\n")
                             .arg(QDateTime::currentDateTime().toString(Qt::ISODateWithMs),
                                  QLatin1String(level), msg);

    QMutexLocker lock(&g_mutex);
    if (g_file.isOpen()) {
        g_file.write(line.toUtf8());
        g_file.flush();
    }
    std::fputs(line.toLocal8Bit().constData(), stderr);
}

} // namespace

namespace Logger {

void init()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
                        + QStringLiteral("/logs");
    QDir().mkpath(dir);
    g_path = dir + QStringLiteral("/vytrix.log");
    g_file.setFileName(g_path);
    g_file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text);
    qInstallMessageHandler(handler);
    qInfo() << "VYTRIX iniciado";
}

QString logFilePath() { return g_path; }

} // namespace Logger
