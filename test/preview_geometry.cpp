#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QProcess>
#include <QTemporaryDir>
#include <QDebug>

static bool writeFile(const QString& path, const QString& contents)
{
    QFile f(path);
    const auto bytes = contents.toUtf8();
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(bytes) == bytes.size();
}

// The production executable loads and renders these QML files, not a fake
// controller. A QML Timer inspects the real native host window dimensions;
// grabToImage renders the attached Item and tests its actual pixels.
static QString fixture(const QString& marker, const QString& geometry,
                       const QString& color, const QString& screenshot,
                       const QString& resize = {}, bool standaloneWindow = false)
{
    const auto body = QStringLiteral(R"QML(
        Rectangle {
            id: canvas
            %1
            color: "%2"
            property bool captured: false
            property bool resizedHost: false
            Timer {
                interval: 300; running: true; repeat: true
                onTriggered: {
                    var host = canvas.Window.window
                    if (!host || !canvas.visible || !host.visible) return
                    %3
                    console.log("%4 root=" + canvas.width + "x" + canvas.height
                                + " host=" + host.width + "x" + host.height)
                    if (!canvas.captured) {
                        canvas.captured = true
                        canvas.grabToImage(function(result) {
                            console.log("%4 capture=" + result.saveToFile("%5"))
                        }, Qt.size(canvas.width, canvas.height))
                    }
                }
            }
        }
    )QML").arg(geometry, color, resize, marker, screenshot);
    const QString imports = QStringLiteral("import QtQuick 2.5\nimport QtQuick.Window 2.2\n");
    if (standaloneWindow)
        return imports + QStringLiteral("Window { width: 350; height: 190; visible: true; ") + body + " }";
    return imports + body;
}

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    if (app.arguments().size() != 2) return 1;
    QTemporaryDir tmp;
    if (!tmp.isValid()) return 1;
    QDir dir(tmp.path());
    if (!dir.mkdir("qml")) return 1;
    const auto mainFile = dir.filePath("qml/main.qml");

    QProcess preview;
    preview.setProcessChannelMode(QProcess::MergedChannels);
    auto env = QProcessEnvironment::systemEnvironment();
    env.insert("QT_QPA_PLATFORM", "offscreen");
    env.insert("QT_QUICK_BACKEND", "software");
    env.insert("QT_FORCE_STDERR_LOGGING", "1");
    preview.setProcessEnvironment(env);

    QByteArray log;
    auto waitFor = [&](const QByteArray& marker, int from = 0) {
        QElapsedTimer time;
        time.start();
        while (time.elapsed() < 12000) {
            log += preview.readAll();
            if (log.indexOf(marker, from) >= 0) return true;
            if (preview.state() != QProcess::Running) break;
            preview.waitForReadyRead(100);
        }
        qCritical().noquote() << "Missing marker:" << marker << "\n" << log;
        return false;
    };
    auto pixel = [&](const QString& path, int w, int h, const QColor& color) {
        const QImage image(path);
        if (image.size() != QSize(w, h)
            || image.pixelColor(w / 2, h / 2) != color
            || image.pixelColor(5, 5) != color) {
            qCritical() << "Wrong rendered pixels or image size:" << path << image.size() << color;
            return false;
        }
        return true;
    };
    auto checkFrame = [&](const QString& marker, int w, int h, const QColor& color,
                          const QString& path) {
        const auto size = QByteArray::number(w) + "x" + QByteArray::number(h);
        const bool ok = waitFor(marker.toUtf8() + " root=" + size + " host=" + size)
            && waitFor(marker.toUtf8() + " capture=true") && pixel(path, w, h, color);
        if (ok) qInfo().noquote() << marker << size << color.name() << "rendered pixels verified";
        return ok;
    };

    const auto initial = dir.filePath("initial.png");
    const auto autoResized = dir.filePath("resized.png");
    const auto manual = dir.filePath("manual.png");
    const auto anchored = dir.filePath("anchored.png");
    const auto standalone = dir.filePath("standalone.png");
    const auto fallback = dir.filePath("fallback.png");

    if (!writeFile(mainFile, fixture("first", "width: 420; height: 240", "#cc2200", initial)))
        return 1;
    preview.start(app.arguments().at(1), {mainFile});
    if (!preview.waitForStarted(10000)) return 1;

    const bool ok = [&]() {
        if (!checkFrame("first", 420, 240, QColor("#cc2200"), initial)) return false;

        if (!writeFile(mainFile, fixture("resized", "implicitWidth: 300; implicitHeight: 180",
                                        "#2244cc", autoResized))
            || !checkFrame("resized", 300, 180, QColor("#2244cc"), autoResized)) return false;

        // A failed save keeps the real visible host and its last valid size.
        int offset = log.size();
        if (!writeFile(mainFile, "import QtQuick 2.5\nItem { width:")
            || !waitFor("(previous preview retained)", offset)
            || !waitFor("resized root=300x180 host=300x180", offset)) return false;

        // This changes the native host (the same resize operation as the
        // window manager), rather than updating the Item's source dimensions.
        if (!writeFile(mainFile, fixture("manual", "width: 320; height: 190",
                                        "#8822aa", manual,
                                        "if (!canvas.resizedHost) { canvas.resizedHost = true; host.width = 500; host.height = 320; return }")))
            return false;
        // Render and verify the new native dimensions before reloading an
        // anchored root into the manually sized host.
        if (!checkFrame("manual", 500, 320, QColor("#8822aa"), manual)) return false;
        if (!writeFile(mainFile, fixture("anchored", "anchors.fill: parent",
                                        "#229944", anchored))
            || !checkFrame("anchored", 500, 320, QColor("#229944"), anchored)) return false;

        if (!writeFile(mainFile, fixture("window", "anchors.fill: parent",
                                        "#1177aa", standalone, {}, true))
            || !checkFrame("window", 350, 190, QColor("#1177aa"), standalone)) return false;

        // Switching back to an anchored Item starts a fresh host at fallback
        // dimensions, rather than inheriting the standalone Window geometry.
        if (!writeFile(mainFile, fixture("fallback", "anchors.fill: parent",
                                        "#aa7711", fallback))
            || !checkFrame("fallback", 640, 480, QColor("#aa7711"), fallback)) return false;
        return true;
    }();

    preview.kill();
    preview.waitForFinished(5000);
    if (!ok) qCritical().noquote() << log;
    return ok ? 0 : 1;
}
