#pragma once

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLibraryInfo>
#include <QProcess>
#include <QResource>
#include <QStringList>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTemporaryFile>

// Each RCC generation has its own immutable file. A resource can remain mapped
// by Qt even after unregisterResource(), so never overwrite an active file.
class ResourceReloadManager
{
public:
    explicit ResourceReloadManager(const QString& rccProgram = rccExecutable())
        : rccProgram_(rccProgram)
        , directory_(QDir::tempPath() + QStringLiteral("/QHotReload-XXXXXX"))
    {
    }

    ~ResourceReloadManager()
    {
        for (const auto& path : resources_) {
            QResource::unregisterResource(path);
        }
    }

    QStringList sources() const { return resources_.keys(); }

    bool reload(const QString& source)
    {
        const auto key = QDir::cleanPath(QFileInfo(source).absoluteFilePath());
        const auto previous = resources_.value(key);
        if (!QFileInfo::exists(key)) {
            if (!previous.isEmpty()) {
                retire(previous);
                resources_.remove(key);
            }
            return true;
        }

        if (!directory_.isValid()) {
            qWarning() << "Unable to create RCC working directory" << directory_.errorString();
            return false;
        }

        QTemporaryFile next(QDir(directory_.path()).filePath(QStringLiteral("resource-XXXXXX.rcc")));
        if (!next.open()) {
            qWarning() << "Unable to create RCC candidate" << next.errorString();
            return false;
        }
        const QString candidate = next.fileName();
        next.close();

        const auto code = QProcess::execute(rccProgram_, {"-binary", key, "-o", candidate});
        if (code != 0 || !QResource::registerResource(candidate)) {
            qWarning() << "Resource compilation/registration failed; keeping previous RCC:" << key;
            return false;
        }

        // Only commit the swap once the replacement has compiled and loaded.
        // Registration order may make the old version take precedence until it
        // is removed from Qt's lookup table; do not unregister it beforehand.
        next.setAutoRemove(false);
        resources_.insert(key, candidate);
        if (!previous.isEmpty()) {
            retire(previous);
        }
        qDebug() << "[QHotReload] RCC updated:" << key;
        return true;
    }

private:
    static QString rccExecutable()
    {
        // Packaged releases contain rcc next to the executable. In a developer
        // SDK, prefer the rcc from the running Qt (Qt 6 uses libexec on Linux).
        QStringList directories;
        directories << QCoreApplication::applicationDirPath();
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        directories << QLibraryInfo::path(QLibraryInfo::LibraryExecutablesPath);
        directories << QLibraryInfo::path(QLibraryInfo::BinariesPath);
#else
        directories << QLibraryInfo::location(QLibraryInfo::BinariesPath);
#endif
        const auto sdkRcc = QStandardPaths::findExecutable(QStringLiteral("rcc"), directories);
        return sdkRcc.isEmpty() ? QStringLiteral("rcc") : sdkRcc;
    }

    static void retire(const QString& path)
    {
        // If a QResource still references this generation, Qt reports false;
        // retain the file in our temporary directory for the process lifetime.
        if (QResource::unregisterResource(path)) {
            QFile::remove(path);
        }
    }

    const QString rccProgram_;
    QTemporaryDir directory_;
    QHash<QString, QString> resources_;
};
