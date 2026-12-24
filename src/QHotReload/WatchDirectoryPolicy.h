#pragma once

#include <QDir>
#include <QFileInfo>
#include <QStringList>

// Directory patterns apply within the selected project root only. An
// explicitly selected entry file can never be excluded by the defaults.
class WatchDirectoryPolicy
{
public:
    WatchDirectoryPolicy(const QString& root, const QString& entry)
        : root_(QDir::cleanPath(QFileInfo(root).absoluteFilePath()))
        , entry_(QDir::cleanPath(QFileInfo(entry).absoluteFilePath()))
    {
        if (!qEnvironmentVariableIsSet("QHOTRELOAD_IGNORE_DIRS")) {
            patterns_ << ".git" << "build" << "cmake-build-*";
        } else {
            const auto configured = QString::fromLocal8Bit(qgetenv("QHOTRELOAD_IGNORE_DIRS"));
            for (const auto& pattern : configured.split(';')) {
                if (!pattern.trimmed().isEmpty()) {
                    patterns_.append(pattern.trimmed());
                }
            }
        }
    }

    QString root() const { return root_; }

    bool contains(const QString& path) const
    {
        return isWithin(root_, path);
    }

    bool ignored(const QString& path, bool directory) const
    {
        if (!contains(path)) {
            return false;
        }
        const auto relative = QDir(root_).relativeFilePath(path);
        auto parts = relative.split('/');
        if (!directory && !parts.isEmpty()) {
            parts.removeLast();
        }
        QString current = root_;
        for (const auto& part : parts) {
            if (part == "." || part.isEmpty()) {
                continue;
            }
            current = QDir(current).filePath(part);
            if (!patterns_.isEmpty() && QDir::match(patterns_, part) && !isWithin(current, entry_)) {
                return true;
            }
        }
        return false;
    }

private:
    static bool isWithin(const QString& parent, const QString& path)
    {
        const auto relative = QDir(parent).relativeFilePath(path);
        return !QDir::isAbsolutePath(relative) && relative != ".."
            && !relative.startsWith("../");
    }

    const QString root_;
    const QString entry_;
    QStringList patterns_;
};
