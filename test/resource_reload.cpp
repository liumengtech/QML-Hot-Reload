#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include "ResourceReloadManager.h"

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
        qCritical() << "FAIL:" << description;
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

    qInfo() << "resource reload regression passed";
    return 0;
}
