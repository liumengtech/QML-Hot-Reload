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
#include <qdiriterator.h>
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
#include "SimpleFileWatcher/FileWatcher.h"
#include "QHotReload/config/config.h"
#include "QHotReload/config/version.h"

class FileWatchListenerImpl final : public QObject, public FW::FileWatchListener
{
    Q_OBJECT
public:
    explicit FileWatchListenerImpl(const QString& qmlRootPath, const QString& qmlMainFile,
                                   QObject* parent = nullptr)
        : QObject(parent)
        , FileWatchListener()
        , qmlMainFile_(qmlMainFile)
    {
        tmr_.setInterval(500);
        tmr_.setSingleShot(true);
        QObject::connect(
            &tmr_, &QTimer::timeout, this, &FileWatchListenerImpl::onNotifyFileChanged);

        QDirIterator it(
            qmlRootPath, QStringList() << "*.qrc", QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            qrcFiles_.append(it.next());
        }
#ifdef Q_OS_LINUX
        // Qt delivers inotify events on the GUI thread, including atomic saves.
        connect(&watcher_, &QFileSystemWatcher::fileChanged, this, [this](const QString& path) {
            queueChangedPath(path);
        });
        connect(&watcher_, &QFileSystemWatcher::directoryChanged, this, [this]() {
            refreshWatches_ = true;
            tmr_.start();
        });
        refreshWatches();
#endif
    }

signals:
    void fileChanged(const QString& filename);

public slots:
    void onNotifyFileChanged()
    {
#ifdef Q_OS_LINUX
        if (refreshWatches_) {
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
        emit fileChanged(qmlMainFile_);
    }

private slots:
    void queueChangedPath(const QString& changedPath)
    {
        const auto path = QrcDependencyIndex::absolutePath(changedPath);
        if (path.endsWith(".qrc", Qt::CaseInsensitive)) {
            qrcFiles_.append(path);
        }
        qrcFiles_.append(dependencies_.sourcesForFile(path));
        tmr_.start();
    }

private:
#ifdef Q_OS_LINUX
    QFileSystemWatcher watcher_;
    bool refreshWatches_ = false;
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

    void refreshWatches()
    {
        refreshWatches_ = false;
        QSet<QString> watched;
        for (const auto& path : watcher_.files() + watcher_.directories()) {
            watched.insert(path);
        }
        // Qt removes its file watch when an editor replaces the inode. If
        // the replacement preserves timestamp/size, the lost watch itself
        // still tells us which QRCs must be rebuilt.
        for (const auto& path : dependencies_.files()) {
            if (QFileInfo(path).isFile() && !watched.contains(path)) {
                qrcFiles_.append(dependencies_.sourcesForFile(path));
            }
        }

        QStringList missing;
        const auto root = QDir::currentPath();
        if (!watched.contains(root)) {
            missing.append(root);
        }
        QDirIterator it(root, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const auto path = it.next();
            if (!watched.contains(path)) {
                missing.append(path);
                if (path.endsWith(".qrc", Qt::CaseInsensitive)) {
                    qrcFiles_.append(path);
                }
            }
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

    QTimer        tmr_;
    QStringList   qrcFiles_;
    const QString qmlMainFile_;
};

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
            if (leQmlMainFile->text().isEmpty()) {
                QMessageBox::information(this, "配置", "请至少配置QML主文件");
                return;
            }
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
public:
    explicit Config() {}

    QString qmlMainFile;
    QString qmlRootPath;

    bool isValid() const
    {
        if (qmlMainFile.isEmpty() || qmlRootPath.isEmpty()) {
            return false;
        }
        if (!qmlMainFile.startsWith(qmlRootPath)) {
            return false;
        }
        return true;
    }

    void print() const
    {
        qDebug() << "[Config]";
        qDebug() << "\tqmlMainFile:" << qmlMainFile;
        qDebug() << "\tqmlRootPath:" << qmlRootPath;
        qDebug() << "";
    }

public:
    static Config Parse(int argc, char* argv[])
    {
        Config conf;
        if (argc == 1) {
            ConfigDialog dlg;
            if (dlg.exec() == QDialog::Accepted) {
                conf.qmlMainFile = dlg.qmlMainFile();
                conf.qmlRootPath = dlg.qmlRootPath();
            }
        }
        else {
            switch (argc) {
            case 3: conf.qmlRootPath = argv[2]; [[fallthrough]];
            case 2: conf.qmlMainFile = argv[1];
            }
        }
        if (conf.qmlRootPath.isEmpty()) {
            if (QFileInfo fi(conf.qmlMainFile); fi.exists()) {
                conf.qmlRootPath = fi.absoluteDir().absolutePath();
            }
        }
        conf.qmlMainFile.replace("\\", "/");
        conf.qmlRootPath.replace("\\", "/");
        return conf;
    }
};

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
    app.setApplicationVersion(TOP_VERSION);
    app.setWindowIcon(QIcon("qrc:/QHotReload/res/Top.png"));

    const auto conf = Config::Parse(argc, argv);
    if (!conf.isValid()) {
        qDebug() << "usage:"
                 << TOP_NAME
#ifdef _WIN32
            ".exe"
#endif
                 << "QmlMainFile"
                 << "QmlRootPath";
        return 1;
    }
    conf.print();

    if (!QDir::setCurrent(conf.qmlRootPath)) {
        qDebug() << "WorkingDirectory";
        return 2;
    }

    qDebug() << "[Version]";
    qDebug() << QString("\t%1: %2")
                    .arg(app.applicationName())
                    .arg(app.applicationVersion())
                    .toStdString()
                    .c_str();
    qDebug() << "\tQt:" << QT_VERSION_STR;
    qDebug() << "";

    QQmlApplicationEngine engine;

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
