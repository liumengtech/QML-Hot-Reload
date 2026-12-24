#pragma once

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QStringList>
#include <QXmlStreamReader>

// QRC aliases name resources in Qt's virtual filesystem, not on disk.
// Track the actual <file> paths relative to their own .qrc, including
// absent files so an incomplete save can recover when a dependency returns.
class QrcDependencyIndex
{
public:
    static QString absolutePath(const QString& path)
    {
        return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    }

    QStringList sources() const { return bySource_.keys(); }
    QStringList files() const { return byFile_.keys(); }

    QStringList sourcesForFile(const QString& path) const
    {
        return byFile_.value(absolutePath(path)).values();
    }

    bool updateSource(const QString& source)
    {
        const auto key = absolutePath(source);
        if (!QFileInfo::exists(key)) {
            replaceSource(key, {});
            bySource_.remove(key);
            return true;
        }

        QFile f(key);
        if (!f.open(QIODevice::ReadOnly)) {
            return false;
        }

        QXmlStreamReader xml(&f);
        QSet<QString> dependencies;
        const QDir directory(QFileInfo(key).absolutePath());
        if (!xml.readNextStartElement() || xml.name() != QLatin1String("RCC")) {
            return false;
        }
        while (xml.readNextStartElement()) {
            if (xml.name() != QLatin1String("qresource")) {
                xml.skipCurrentElement();
                continue;
            }
            while (xml.readNextStartElement()) {
                if (xml.name() != QLatin1String("file")) {
                    xml.skipCurrentElement();
                    continue;
                }
                const auto filename = xml.readElementText().trimmed();
                if (!filename.isEmpty()) {
                    dependencies.insert(absolutePath(directory.absoluteFilePath(filename)));
                }
            }
        }
        // Consume the document suffix, detecting trailing malformed XML too.
        while (!xml.atEnd()) {
            xml.readNext();
        }
        if (xml.hasError()) {
            // Keep the last known dependencies for a partially written QRC.
            return false;
        }

        replaceSource(key, dependencies);
        return true;
    }

    // Directory notifications are needed for deleted/recreated files. File
    // notifications handle ordinary edits (even if size/mtime don't change).
    QStringList changedSources()
    {
        QSet<QString> dirty;
        for (auto it = stamps_.begin(); it != stamps_.end(); ++it) {
            const auto now = stamp(it.key());
            if (!(it.value() == now)) {
                it.value() = now;
                dirty.unite(byFile_.value(it.key()));
            }
        }
        return dirty.values();
    }

private:
    struct Stamp {
        bool exists;
        qint64 size;
        QDateTime modified;

        bool operator==(const Stamp& other) const
        {
            return exists == other.exists && size == other.size
                && modified == other.modified;
        }
    };

    static Stamp stamp(const QString& path)
    {
        const QFileInfo info(path);
        return {info.isFile(), info.size(), info.lastModified()};
    }

    void replaceSource(const QString& source, const QSet<QString>& dependencies)
    {
        const auto previous = bySource_.value(source);
        for (const auto& path : previous - dependencies) {
            auto owners = byFile_.find(path);
            if (owners == byFile_.end()) {
                continue;
            }
            owners.value().remove(source);
            if (owners.value().isEmpty()) {
                byFile_.erase(owners);
                stamps_.remove(path);
            }
        }
        for (const auto& path : dependencies - previous) {
            byFile_[path].insert(source);
            if (!stamps_.contains(path)) {
                stamps_.insert(path, stamp(path));
            }
        }
        bySource_.insert(source, dependencies);
    }

    QHash<QString, QSet<QString>> bySource_;
    QHash<QString, QSet<QString>> byFile_;
    QHash<QString, Stamp> stamps_;
};
