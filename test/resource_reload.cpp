#include <cstdio>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include "ResourceReloadManager.h"
#include "QrcDependencyIndex.h"
#include "WatchDirectoryPolicy.h"

static bool writeFile(const QString& path, const QByteArray& data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate)
        && file.write(data) == data.size();
}

static QByteArray readFile(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

static bool check(bool condition, const char* description)
{
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", description);
    }
    return condition;
}

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!check(tmp.isValid(), "create temporary project")) return 1;
    QDir dir(tmp.path());
    if (!check(dir.mkpath("first folder") && dir.mkpath("second folder"),
               "create source paths containing spaces")) return 1;
    const auto first = dir.filePath("first folder/resources.qrc");
    const auto second = dir.filePath("second folder/resources.qrc");
    const auto firstFile = dir.filePath("first folder/data.txt");
    const auto secondFile = dir.filePath("second folder/data.txt");
    const QByteArray firstQrc =
        "<RCC><qresource prefix=\"/first\"><file>data.txt</file></qresource></RCC>";
    const QByteArray secondQrc =
        "<RCC><qresource prefix=\"/second\"><file>data.txt</file></qresource></RCC>";
    if (!check(writeFile(first, firstQrc) && writeFile(second, secondQrc)
                   && writeFile(firstFile, "original") && writeFile(secondFile, "other"),
               "write same-basename QRCs")) return 1;

    ResourceReloadManager resources;
    if (!check(resources.reload(first) && resources.reload(second), "register both QRCs")) return 1;
    if (!check(readFile(":/first/data.txt") == "original" &&
                   readFile(":/second/data.txt") == "other",
               "both equal-basename resources remain available")) return 1;

    if (!check(writeFile(first, "<RCC>"), "write invalid QRC")) return 1;
    if (!check(!resources.reload(first), "invalid QRC must fail")) return 1;
    if (!check(readFile(":/first/data.txt") == "original", "failed compile preserves old resource"))
        return 1;

    QFile previousReader(":/first/data.txt");
    if (!check(previousReader.open(QIODevice::ReadOnly), "keep prior resource mapped"))
        return 1;
    if (!check(writeFile(first, firstQrc) && writeFile(firstFile, "updated"),
               "repair QRC and update content")) return 1;
    if (!check(resources.reload(first), "replace resource")) return 1;
    if (!check(readFile(":/first/data.txt") == "updated" &&
                   readFile(":/second/data.txt") == "other",
               "new content visible without altering sibling resource")) return 1;

    if (!check(previousReader.readAll() == "original", "existing reader sees immutable old resource"))
        return 1;
    previousReader.close();

    if (!check(QFile::remove(first) && resources.reload(first), "delete and unregister resource"))
        return 1;
    if (!check(!QFile::exists(":/first/data.txt") && readFile(":/second/data.txt") == "other",
               "deletion does not affect another QRC")) return 1;

    // Parse XML text, not resource aliases, including a missing referenced
    // file and an escaped path. A partial QRC save preserves the last map.
    const auto indexFirst = dir.filePath("first folder/index.qrc");
    const auto indexSecond = dir.filePath("second folder/index.qrc");
    const auto missing = dir.filePath("missing & file.txt");
    const auto ne = dir.filePath("second folder/new.txt");
    QrcDependencyIndex index;
    const auto relative = QByteArray(
        "<RCC><qresource prefix=\"/a\"><file alias=\"alias.txt\">../missing &amp; file.txt</file></qresource></RCC>");
    const auto absolute = QByteArray(
        "<RCC><qresource><file alias=\"different\">")
        + missing.toHtmlEscaped().toUtf8() + "</file></qresource></RCC>";
    if (!check(writeFile(indexFirst, relative) && writeFile(indexSecond, absolute)
                   && index.updateSource(indexFirst) && index.updateSource(indexSecond),
               "parse QRC aliases and absent path")) return 1;
    if (!check(index.sourcesForFile(missing).size() == 2
                   && !index.files().contains(dir.filePath("alias.txt")),
               "relative and absolute aliases track actual file")) return 1;
    if (!check(writeFile(missing, "now exists"), "create previously missing dependency")) return 1;
    if (!check(index.changedSources().size() == 2 && index.changedSources().isEmpty(),
               "restore marks both owners exactly once")) return 1;
    if (!check(writeFile(indexFirst, "<RCC>") && !index.updateSource(indexFirst)
                   && index.sourcesForFile(missing).size() == 2,
               "malformed QRC preserves previously parsed dependencies")) return 1;
    if (!check(writeFile(indexSecond, "<RCC><qresource><file>new.txt</file></qresource></RCC>")
                   && index.updateSource(indexSecond)
                   && index.sourcesForFile(missing).size() == 1
                   && index.sourcesForFile(ne).contains(indexSecond),
               "successful QRC edit replaces stale dependency links")) return 1;
    if (!check(QFile::remove(indexFirst) && index.updateSource(indexFirst)
                   && index.sourcesForFile(missing).isEmpty(),
               "deleted QRC removes its dependency map")) return 1;

    // Default policy, explicit-entry exception and documented override.
    qunsetenv("QHOTRELOAD_IGNORE_DIRS");
    const WatchDirectoryPolicy defaults(dir.absolutePath(), dir.filePath("main.qml"));
    if (!check(defaults.ignored(dir.filePath(".git/index"), false)
                   && defaults.ignored(dir.filePath("build"), true)
                   && defaults.ignored(dir.filePath("src/cmake-build-release/output"), false)
                   && !defaults.ignored(dir.filePath("src/components/Label.qml"), false),
               "exclude generated directories but not ordinary sources")) return 1;
    const WatchDirectoryPolicy explicitEntry(dir.absolutePath(), dir.filePath("build/main.qml"));
    if (!check(!explicitEntry.ignored(dir.filePath("build/main.qml"), false)
                   && !explicitEntry.ignored(dir.filePath("build/other.qml"), false),
               "explicit entry subtree stays watchable")) return 1;
    qputenv("QHOTRELOAD_IGNORE_DIRS", "generated; output-* ");
    const WatchDirectoryPolicy custom(dir.absolutePath(), dir.filePath("main.qml"));
    if (!check(custom.ignored(dir.filePath("generated/data"), false)
                   && custom.ignored(dir.filePath("src/output-debug"), true)
                   && !custom.ignored(dir.filePath("build"), true),
               "custom patterns replace defaults")) return 1;
    // MSVC removes environment variables assigned an empty string.
    // A separator-only value expresses an empty pattern list portably.
    qputenv("QHOTRELOAD_IGNORE_DIRS", QByteArray(";"));
    const WatchDirectoryPolicy disabled(dir.absolutePath(), dir.filePath("main.qml"));
    if (!check(!disabled.ignored(dir.filePath("build"), true), "empty list disables patterns"))
        return 1;
#ifndef Q_OS_WIN
    qputenv("QHOTRELOAD_IGNORE_DIRS", QByteArray(""));
    const WatchDirectoryPolicy empty(dir.absolutePath(), dir.filePath("main.qml"));
    if (!check(!empty.ignored(dir.filePath("build"), true), "empty Unix variable disables patterns"))
        return 1;
#endif
    qunsetenv("QHOTRELOAD_IGNORE_DIRS");

    qInfo() << "resource reload regression passed";
    return 0;
}
