#include <cstdio>
#include <cstring>
#include <qapplication.h>
#include <qdialog.h>
#include <qevent.h>
#include <qmimedata.h>
#include <qlabel.h>
#include <qlineedit.h>
#include <qpushbutton.h>
#include <qlayout.h>
#include <qmessagebox.h>
#include <qqmlapplicationengine.h>
#include <qqmlcontext.h>
#include <qdir.h>
#include <QUrl>
#include <QFileInfo>
#include <QQuickItem>
#ifdef Q_OS_LINUX
#    include <QFileSystemWatcher>
#    include <QSet>
#endif
#if (QT_VERSION_MAJOR == 5)
#    include <qtextcodec.h>
#endif
#include <qresource.h>
#include <qicon.h>
#include <qtimer.h>
#include <qprocess.h>
#include <qdebug.h>
#include "QrcDependencyIndex.h"
#include "ResourceReloadManager.h"
#include "WatchDirectoryPolicy.h"
#include "SimpleFileWatcher/FileWatcher.h"
#include "QHotReload/config/config.h"
#include "QHotReload/config/version.h"
#include "QHotReload/config/build_info.h"

class FileWatchListenerImpl final : public QObject, public FW::FileWatchListener
{
    Q_OBJECT
public:
    explicit FileWatchListenerImpl(const QString& qmlRootPath, const QString& qmlMainFile,
                                   QObject* parent = nullptr)
        : QObject(parent)
        , FileWatchListener()
        , policy_(qmlRootPath, qmlMainFile)
        , qmlMainFile_(qmlMainFile)
    {
        tmr_.setInterval(500);
        tmr_.setSingleShot(true);
        QObject::connect(
            &tmr_, &QTimer::timeout, this, &FileWatchListenerImpl::onNotifyFileChanged);

#ifdef Q_OS_LINUX
        // Qt delivers inotify events on the GUI thread, including atomic saves.
        connect(&watcher_, &QFileSystemWatcher::fileChanged, this, [this](const QString& path) {
            queueChangedPath(path);
        });
        connect(&watcher_, &QFileSystemWatcher::directoryChanged, this, [this](const QString& path) {
            dirtyDirectories_.insert(path);
            tmr_.start();
        });
        dirtyDirectories_.insert(policy_.root());
        refreshWatches();
#else
        discoverQrcs(policy_.root());
#endif
    }

    // The QML controller must distinguish visual Items from standalone Windows
    // without relying on newer QML JavaScript type operators (Qt 5.6 support).
    Q_INVOKABLE bool isPreviewItem(QObject* object) const
    {
        return qobject_cast<QQuickItem*>(object) != nullptr;
    }

signals:
    void fileChanged(const QString& filename);

public slots:
    void onNotifyFileChanged()
    {
#ifdef Q_OS_LINUX
        if (!dirtyDirectories_.isEmpty()) {
            refreshWatches();
        }
#endif
        // Detect missing/recreated dependencies, even if Qt dropped the
        // corresponding file watch before a notification was delivered.
        qrcFiles_.append(dependencies_.changedSources());

        // A directory deletion can remove watched files before a file event is
        // delivered. Retire existing registrations and cached dependency maps.
        for (const auto& source : resources_.sources() + dependencies_.sources()) {
            if (!QFileInfo::exists(source)) {
                qrcFiles_.append(source);
            }
        }
        qrcFiles_.removeDuplicates();
        if (!qrcFiles_.isEmpty()) {
            previewDirty_ = true;
        }
        for (const auto& qrc : qrcFiles_) {
            // Parse before trying rcc, so missing assets are watched even
            // when this generation cannot yet be compiled.
            dependencies_.updateSource(qrc);
            resources_.reload(qrc);
        }
        qrcFiles_.clear();
#ifdef Q_OS_LINUX
        syncDependencyWatches();
#endif
        if (previewDirty_) {
            previewDirty_ = false;
            emit fileChanged(QString::fromLatin1(QUrl::fromLocalFile(qmlMainFile_).toEncoded()));
        }
    }

private slots:
    void queueChangedPath(const QString& changedPath)
    {
        const auto path = QrcDependencyIndex::absolutePath(changedPath);
        const auto owners = dependencies_.sourcesForFile(path);
        const bool ordinaryPath = policy_.contains(path)
            && !policy_.ignored(path, !QFileInfo(path).isFile());
        if (!ordinaryPath && owners.isEmpty()) {
            return; // ignored subtree or unrelated external file
        }
        if (ordinaryPath && path.endsWith(".qrc", Qt::CaseInsensitive)) {
            qrcFiles_.append(path);
        }
        qrcFiles_.append(owners);
        previewDirty_ = true;
        tmr_.start();
    }

private:
    QFileInfoList children(const QString& directory) const
    {
        QFileInfoList result;
        const auto entries = QDir(directory).entryInfoList(
            QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
        for (const auto& info : entries) {
            if (!policy_.ignored(info.absoluteFilePath(), info.isDir())) {
                result.append(info);
            }
        }
        return result;
    }

#ifndef Q_OS_LINUX
    void discoverQrcs(const QString& directory)
    {
        for (const auto& info : children(directory)) {
            if (info.isDir()) {
                discoverQrcs(info.absoluteFilePath());
            } else if (info.suffix().compare("qrc", Qt::CaseInsensitive) == 0) {
                qrcFiles_.append(info.absoluteFilePath());
            }
        }
    }
#else
    QFileSystemWatcher watcher_;
    QSet<QString> dirtyDirectories_;
    QHash<QString, QSet<QString>> knownChildren_;
    QSet<QString> explicitDependencyWatches_;

    // The regular recursive watcher covers the project. Add only explicitly
    // referenced files (which can be absolute or outside the project), plus
    // their nearest existing parent directories for deletion/atomic restores.
    void syncDependencyWatches()
    {
        QSet<QString> desired;
        for (const auto& file : dependencies_.files()) {
            if (QFileInfo(file).isFile()) {
                desired.insert(file);
            }
            QDir parent(QFileInfo(file).absolutePath());
            while (!parent.exists()) {
                const auto before = parent.absolutePath();
                parent.setPath(QDir::cleanPath(before + "/.."));
                if (parent.absolutePath() == before) {
                    break;
                }
            }
            if (parent.exists()) {
                desired.insert(parent.absolutePath());
            }
        }

        QSet<QString> watched;
        for (const auto& path : watcher_.files() + watcher_.directories()) {
            watched.insert(path);
        }
        const auto stale = explicitDependencyWatches_ - desired;
        const auto stillWatched = stale & watched;
        if (!stillWatched.isEmpty()) {
            watcher_.removePaths(stillWatched.values());
            watched.subtract(stillWatched);
        }
        explicitDependencyWatches_.subtract(stale);

        const auto missing = desired - watched;
        if (!missing.isEmpty()) {
            const auto failed = watcher_.addPaths(missing.values());
            for (const auto& path : missing) {
                if (!failed.contains(path)) {
                    explicitDependencyWatches_.insert(path);
                }
            }
            if (!failed.isEmpty()) {
                qWarning() << "Unable to watch QRC dependencies:" << failed;
            }
        }
    }

    // Never traverse the whole tree again to handle an ordinary save.
    // Only scan the changed directory, walking newly discovered subtrees.
    void scanDirectory(const QString& directory, QSet<QString>& watched, QStringList& missing)
    {
        if (!policy_.contains(directory) || policy_.ignored(directory, true)) {
            return; // an explicit QRC dependency parent may be outside/ignored
        }
        if (!QFileInfo(directory).isDir()) {
            if (knownChildren_.contains(directory)) {
                previewDirty_ = true;
                forgetDirectory(directory);
            }
            return;
        }

        if (!watched.contains(directory)) {
            watched.insert(directory);
            missing.append(directory);
        }
        QSet<QString> current;
        const auto previous = knownChildren_.value(directory);
        const auto entries = children(directory);
        for (const auto& info : entries) {
            const auto path = info.absoluteFilePath();
            current.insert(path);
            const bool notWatched = !watched.contains(path);
            if (info.isDir()) {
                if (notWatched || !knownChildren_.contains(path)) {
                    scanDirectory(path, watched, missing);
                }
            } else if (notWatched) {
                watched.insert(path);
                missing.append(path);
                // Atomic replacement can keep the same name and metadata;
                // a missing file watch is enough to recognise the change.
                previewDirty_ = true;
                if (info.suffix().compare("qrc", Qt::CaseInsensitive) == 0) {
                    qrcFiles_.append(path);
                }
                qrcFiles_.append(dependencies_.sourcesForFile(path));
            }
        }
        if (knownChildren_.contains(directory) && previous != current) {
            previewDirty_ = true;
        }
        for (const auto& removed : previous - current) {
            if (knownChildren_.contains(removed)) {
                forgetDirectory(removed);
            }
        }
        knownChildren_.insert(directory, current);
    }

    void forgetDirectory(const QString& directory)
    {
        const auto oldChildren = knownChildren_.take(directory);
        for (const auto& child : oldChildren) {
            if (knownChildren_.contains(child)) {
                forgetDirectory(child);
            }
        }
    }

    void refreshWatches()
    {
        QSet<QString> watched;
        for (const auto& path : watcher_.files() + watcher_.directories()) {
            watched.insert(path);
        }
        // Explicit dependency watchers are independent of project exclusions.
        for (const auto& path : dependencies_.files()) {
            if (QFileInfo(path).isFile() && !watched.contains(path)) {
                qrcFiles_.append(dependencies_.sourcesForFile(path));
            }
        }

        QStringList missing;
        const auto changed = dirtyDirectories_;
        dirtyDirectories_.clear();
        for (const auto& directory : changed) {
            scanDirectory(directory, watched, missing);
        }
        if (!missing.isEmpty()) {
            const auto failed = watcher_.addPaths(missing);
            if (!failed.isEmpty()) {
                qWarning() << "Unable to watch paths:" << failed;
            }
        }
    }
#endif

    virtual void handleFileAction(FW::WatchID watchid, const FW::String& dir,
                                  const FW::String& filename, FW::Action action) override
    {
        Q_UNUSED(watchid);
        Q_UNUSED(action);

        // Some native watcher backends deliver events on a worker thread.
        // Keep dependency indexing and the debounce timer on the GUI thread.
        const auto path = QString("%1/%2").arg(dir.c_str()).arg(filename.c_str());
        QMetaObject::invokeMethod(this, "queueChangedPath", Qt::QueuedConnection,
                                  Q_ARG(QString, path));
    }

    ResourceReloadManager resources_;
    QrcDependencyIndex dependencies_;
    WatchDirectoryPolicy policy_;
    bool previewDirty_ = true;

    QTimer        tmr_;
    QStringList   qrcFiles_;
    const QString qmlMainFile_;
};

// Resolve relative paths before changing the working directory. Canonical
// paths also prevent accepting a sibling directory with a matching prefix.
static QString validatePaths(QString& mainFile, QString& rootPath)
{
    if (mainFile.isEmpty())
        return QStringLiteral("Missing QML entry file");
    const QFileInfo entry(mainFile);
    if (!entry.isFile() || !entry.isReadable())
        return QStringLiteral("QML entry is not a readable file: %1").arg(entry.absoluteFilePath());
    mainFile = entry.canonicalFilePath();
    if (rootPath.isEmpty())
        rootPath = QFileInfo(mainFile).absolutePath();
    const QFileInfo root(rootPath);
    if (!root.isDir() || !root.isReadable())
        return QStringLiteral("Project root is not a readable directory: %1").arg(root.absoluteFilePath());
    rootPath = root.canonicalFilePath();
    const auto relative = QDir(rootPath).relativeFilePath(mainFile);
    if (mainFile.isEmpty() || rootPath.isEmpty() || QDir::isAbsolutePath(relative)
            || relative == QLatin1String("..") || relative.startsWith(QStringLiteral("../")))
        return QStringLiteral("QML entry is outside project root: %1 (root: %2)").arg(mainFile, rootPath);
    return {};
}

class ConfigDialog final : public QDialog
{
public:
    explicit ConfigDialog(QWidget* parent = nullptr)
        : QDialog(parent)
    {
        setAcceptDrops(true);

        leQmlMainFile = new QLineEdit(this);
        leQmlRootPath = new QLineEdit(this);
        auto lab      = new QLabel("可拖拽至此窗口完成配置项", this);
        auto btn      = new QPushButton("确定", this);

        leQmlMainFile->setPlaceholderText("请配置QML主文件");
        leQmlRootPath->setPlaceholderText("请配置QML顶层目录");
        QObject::connect(btn, &QPushButton::clicked, this, [this]() {
            auto mainFile = leQmlMainFile->text();
            auto rootPath = leQmlRootPath->text();
            const auto error = validatePaths(mainFile, rootPath);
            if (!error.isEmpty()) {
                QMessageBox::information(this, "配置", error);
                return;
            }
            leQmlMainFile->setText(mainFile);
            leQmlRootPath->setText(rootPath);
            QDialog::accept();
        });

        auto layout = new QVBoxLayout(this);
        layout->addWidget(leQmlMainFile);
        layout->addWidget(leQmlRootPath);
        layout->addWidget(lab);
        layout->addWidget(btn);
        setLayout(layout);

        resize(500, 300);
        setWindowTitle(qApp->applicationName() + ' ' + qApp->applicationVersion());
    }

    auto qmlMainFile() const { return leQmlMainFile->text(); }
    auto qmlRootPath() const { return leQmlRootPath->text(); }

protected:
    virtual void dragEnterEvent(QDragEnterEvent* event) override
    {
        if (!event->mimeData()->hasUrls()) {
            event->ignore();
            return;
        }
        if (event->mimeData()->urls().size() != 1) {
            event->ignore();
            return;
        }
        event->accept();
    }
    virtual void dropEvent(QDropEvent* event) override
    {
        for (const auto& url : event->mimeData()->urls()) {
            const auto localFile = url.toLocalFile();
            const auto fileinfo  = QFileInfo(localFile);
            if (fileinfo.isFile()) {
                if (fileinfo.suffix().compare("qml", Qt::CaseInsensitive) == 0) {
                    leQmlMainFile->setText(localFile);
                    event->accept();
                    return;
                }
            }
            else if (fileinfo.isDir()) {
                leQmlRootPath->setText(localFile);
                event->accept();
                return;
            }
        }
        event->ignore();
    }

private:
    QLineEdit* leQmlMainFile;
    QLineEdit* leQmlRootPath;
};
#include "main.moc"

struct Config
{
    QString qmlMainFile;
    QString qmlRootPath;
    QString error;
    bool cancelled = false;

    void print() const
    {
        qDebug() << "[Config]";
        qDebug() << "\tqmlMainFile:" << qmlMainFile;
        qDebug() << "\tqmlRootPath:" << qmlRootPath;
        qDebug() << "";
    }

    static Config Parse(const QStringList& arguments)
    {
        Config conf;
        if (arguments.size() == 1) {
            ConfigDialog dlg;
            if (dlg.exec() != QDialog::Accepted) {
                conf.cancelled = true;
                return conf;
            }
            conf.qmlMainFile = dlg.qmlMainFile();
            conf.qmlRootPath = dlg.qmlRootPath();
        } else if (arguments.size() == 2 || arguments.size() == 3) {
            conf.qmlMainFile = arguments.at(1);
            conf.qmlRootPath = arguments.value(2);
        } else {
            conf.error = QStringLiteral("Expected one QML entry and optional project root");
            return conf;
        }
        conf.error = validatePaths(conf.qmlMainFile, conf.qmlRootPath);
        return conf;
    }
};

static void printUsage(FILE* output)
{
    std::fputs("Usage: QHotReload [QML_ENTRY [PROJECT_ROOT]]\n"
               "       QHotReload --help | --version\n"
               "Without paths, open the configuration dialog.\n"
               "Paths may be relative to the current directory or absolute.\n"
               "PROJECT_ROOT defaults to the entry file's directory.\n", output);
}



/*
 *                        _oo0oo_
 *                       o8888888o
 *                       88" . "88
 *                       (| -_- |)
 *                       0\  =  /0
 *                     ___/`---'\___
 *                   .' \\|     |// '.
 *                  / \\|||  :  |||// \
 *                 / _||||| -:- |||||- \
 *                |   | \\\  - /// |   |
 *                | \_|  ''\---/''  |_/ |
 *                \  .-\__  '-'  ___/-. /
 *              ___'. .'  /--.--\  `. .'___
 *           ."" '<  `.___\_<|>_/___.' >' "".
 *          | | :  `- \`.;`\ _ /`;.`/ - ` : | |
 *          \  \ `_.   \_ __\ /__ _/   .-` /  /
 *      =====`-.____`.___ \_____/___.-`___.-'=====
 *                        `=---='
 *
 *
 *      ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
 *
 *            佛祖保佑       永不宕机     永无BUG
 */
int main(int argc, char* argv[])
{
    // Query provenance without requiring a display or creating a window.
    if (argc == 2 && std::strcmp(argv[1], "--version") == 0) {
        std::fputs(QHR_BUILD_INFO, stdout);
        return 0;
    }
    if (argc == 2 && (std::strcmp(argv[1], "--help") == 0
                     || std::strcmp(argv[1], "-h") == 0)) {
        printUsage(stdout);
        return 0;
    }
    qputenv("QT_OPENGL", "angle");

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
#endif

    QApplication app(argc, argv);

#if (QT_VERSION_MAJOR == 5)
    QTextCodec::setCodecForLocale(QTextCodec::codecForName("UTF-8"));
#endif

    app.setOrganizationName("白日做Meng技术无限公司");
    app.setApplicationName(TOP_NAME);
    app.setApplicationVersion(QHR_BUILD_VERSION);
    app.setWindowIcon(QIcon("qrc:/QHotReload/res/Top.png"));

    // Qt supplies Unicode command-line arguments on Windows as well.
    const auto conf = Config::Parse(app.arguments());
    if (conf.cancelled)
        return 0;
    if (!conf.error.isEmpty()) {
        std::fprintf(stderr, "Error: %s\n", conf.error.toUtf8().constData());
        printUsage(stderr);
        return 1;
    }
    conf.print();

    if (!QDir::setCurrent(conf.qmlRootPath)) {
        std::fprintf(stderr, "Error: cannot enter project root: %s\n", conf.qmlRootPath.toUtf8().constData());
        return 2;
    }

    qDebug() << "[Version]";
    qDebug() << QString("\t%1: %2")
                    .arg(app.applicationName())
                    .arg(app.applicationVersion())
                    .toStdString()
                    .c_str();
    qDebug() << "\tQt:" << QT_VERSION_STR;
    qDebug() << "Build provenance:\n" << QHR_BUILD_INFO;
    qDebug() << "";

    QQmlApplicationEngine engine;
    // A project may use URI-based pure QML modules with qmldir files
    // outside the entry file's own directory. The selected project root
    // is also an import root, while Qt's normal import paths remain intact.
    engine.addImportPath(conf.qmlRootPath);

    FileWatchListenerImpl fileWatchListener(conf.qmlRootPath, conf.qmlMainFile);
#ifndef Q_OS_LINUX
    FW::FileWatcher fileWatcher;
    fileWatcher.addWatch(conf.qmlRootPath.toStdString(), &fileWatchListener, true);
#endif
    engine.rootContext()->setContextProperty("fileWatchListener", &fileWatchListener);

    QObject::connect(&fileWatchListener, &FileWatchListenerImpl::fileChanged, [&engine]() {
        engine.clearComponentCache();
    });

    const auto kAppFile = QUrl(
#if (QT_VERSION_MAJOR == 5)
#    if (QT_VERSION_MINOR == 6)
        "qrc:/QHotReload/qml/App-5.6.qml"
#    elif (QT_VERSION_MINOR == 12)
        "qrc:/QHotReload/qml/App-5.12.qml"
#    elif (QT_VERSION_MINOR == 15)
        "qrc:/QHotReload/qml/App-5.15.qml"
#    endif
#elif (QT_VERSION_MAJOR == 6)
        "qrc:/QHotReload/qml/App-6.qml"
#endif
    );
    engine.load(kAppFile);
    if (engine.rootObjects().isEmpty()) {
        qDebug() << "QQmlApplicationEngine rootObjects isEmpty";
        return -1;
    }
    fileWatchListener.onNotifyFileChanged();

    return app.exec();
}
