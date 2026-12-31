#include "InstanceCopyTask.h"
#include <QDebug>
#include <QDirListing>
#include <QtConcurrentRun>
#include <memory>
#include "FileSystem.h"
#include "Filter.h"
#include "NullInstance.h"
#include "settings/INISettingsObject.h"
#include "tasks/Task.h"

InstanceCopyTask::InstanceCopyTask(BaseInstance* origInstance, const InstanceCopyPrefs& prefs)
    : m_origInstance(origInstance)
    , m_keepPlaytime(prefs.keepPlaytime)
    , m_useLinks(prefs.useSymLinks)
    , m_useHardLinks(prefs.linkRecursively && prefs.useHardLinks)
    , m_copySaves(prefs.dontLinkSaves && prefs.copySaves)
    , m_linkRecursively(prefs.linkRecursively || prefs.dontLinkSaves || !prefs.getSelectedFiltersAsRegex().isEmpty())
    , m_useClone(prefs.useClone)
{
    QString filters = prefs.getSelectedFiltersAsRegex();
    if (m_useLinks || m_useHardLinks) {
        const auto appendFilter = [&filters](const QString& filter) {
            if (!filters.isEmpty())
                filters += "|";
            filters += filter;
        };
        appendFilter(QStringLiteral(R"(^instance\.cfg$)"));
        if (m_copySaves)
            appendFilter(QStringLiteral(R"(^[.]?minecraft/saves(?:/|$))"));
    }

    qDebug() << "CopyFilters:" << filters;

    if (!filters.isEmpty()) {
        // Set regex filter:
        // FIXME: get this from the original instance type...
        QRegularExpression regexp(filters, QRegularExpression::CaseInsensitiveOption);
        m_matcher = Filters::regexp(regexp);
    }
}

InstanceCopyTask::~InstanceCopyTask()
{
    m_copyFuture.waitForFinished();
}

void InstanceCopyTask::executeTask()
{
    setStatus(tr("Copying instance %1").arg(m_origInstance->name()));
    setAbortable(true);
    m_cancelRequested = false;
    const auto source = m_origInstance->instanceRoot();
    const auto gameRoot = m_origInstance->gameRoot();
    const auto progressTotal = [this](qint64 total) {
        QMetaObject::invokeMethod(this, [this, total] { setProgress(0, total); }, Qt::QueuedConnection);
    };
    const auto incrementProgress = [this] { setProgress(m_progress + 1, m_progressTotal); };
    m_copyFuture = QtConcurrent::run(QThreadPool::globalInstance(), [this, source, gameRoot, progressTotal, incrementProgress] {
        if (m_useClone) {
            FS::clone folderClone(source, m_stagingPath);
            folderClone.matcher(m_matcher);

            folderClone(true);
            progressTotal(folderClone.totalCloned());
            connect(&folderClone, &FS::clone::fileCloned, this, incrementProgress, Qt::QueuedConnection);
            return folderClone();
        }
        if (m_useLinks || m_useHardLinks) {
            std::unique_ptr<FS::copy> savesCopy;
            qint64 savesCount = 0;
            if (m_copySaves) {
                const auto savesPath = FS::PathCombine(gameRoot, "saves");
                const QFileInfo savesInfo(savesPath);
                if (savesInfo.isSymLink())
                    return false;
                if (savesInfo.exists()) {
                    if (!savesInfo.isDir())
                        return false;
                    for (const auto& entry : QDirListing(savesPath, QDirListing::IteratorFlag::Recursive |
                                                                      QDirListing::IteratorFlag::IncludeHidden)) {
                        if (entry.fileInfo().isSymLink())
                            return false;
                    }
                    const auto relativeSaves = QDir(source).relativeFilePath(savesPath);
                    const auto destination = FS::PathCombine(m_stagingPath, relativeSaves);
                    if (!FS::ensureFolderPathExists(destination))
                        return false;
                    savesCopy = std::make_unique<FS::copy>(savesPath, destination);
                    savesCopy->copyDirectories(true);
                    (*savesCopy)(true);
                    savesCount = savesCopy->totalCopied();
                    connect(savesCopy.get(), &FS::copy::fileCopied, this, incrementProgress, Qt::QueuedConnection);
                }
            }
            FS::create_link folderLink(source, m_stagingPath);
            int depth = m_linkRecursively ? -1 : 0;  // we need to at least link the top level instead of the instance folder
            folderLink.linkRecursively(true).setMaxDepth(depth).useHardLinks(m_useHardLinks).matcher(m_matcher);

            folderLink(true);
            const auto total = savesCount + folderLink.totalToLink();
            progressTotal(total);
            connect(&folderLink, &FS::create_link::fileLinked, this, incrementProgress, Qt::QueuedConnection);
            bool there_were_errors = false;

            if (!folderLink()) {
#if defined Q_OS_WIN32
                if (!m_useHardLinks) {
                    progressTotal(total);
                    qDebug() << "EXPECTED: Link failure, Windows requires permissions for symlinks";

                    qDebug() << "attempting to run with privelage";

                    bool linked = folderLink.runPrivilegedAndWait();

                    return linked && (!savesCopy || (*savesCopy)());
                }
#else
                qDebug() << "Link Failed!" << folderLink.getOSError().value() << folderLink.getOSError().message().c_str();
#endif
                return false;
            }

            if (savesCopy) {
                there_were_errors |= !(*savesCopy)();
            }

            return !there_were_errors;
        }
        FS::copy folderCopy(source, m_stagingPath);
        folderCopy.matcher(m_matcher);

        folderCopy(true);
        progressTotal(folderCopy.totalCopied());
        connect(&folderCopy, &FS::copy::fileCopied, this, incrementProgress, Qt::QueuedConnection);
        return folderCopy();
    });
    connect(&m_copyFutureWatcher, &QFutureWatcher<bool>::finished, this, &InstanceCopyTask::copyFinished);
    m_copyFutureWatcher.setFuture(m_copyFuture);
}

void InstanceCopyTask::copyFinished()
{
    if (m_cancelRequested) {
        emitAborted();
        return;
    }
    auto successful = m_copyFuture.result();
    if (!successful) {
        emitFailed(tr("Instance folder copy failed."));
        return;
    }

    // FIXME: shouldn't this be able to report errors?
    auto instanceSettings = std::make_unique<INISettingsObject>(FS::PathCombine(m_stagingPath, "instance.cfg"));

    auto inst = std::make_unique<NullInstance>(m_globalSettings, std::move(instanceSettings), m_stagingPath);
    inst->setName(name());
    inst->setIconKey(m_instIcon);
    inst->regenerateUuid();
    if (!m_keepPlaytime) {
        inst->resetTimePlayed();
    }
    if (m_useLinks) {
        inst->addLinkedInstanceId(m_origInstance->id());
        auto allowedSymlinksFile = QFileInfo(FS::PathCombine(inst->gameRoot(), "allowed_symlinks.txt"));

        QByteArray allowedSymlinks;
        if (allowedSymlinksFile.exists()) {
            auto res = FS::read(allowedSymlinksFile.filePath());
            if (!res) {
                qCritical() << "Failed to read symlink" << res.error();
            } else {
                allowedSymlinks.append(res.value());
                if (allowedSymlinks.right(1) != "\n") {
                    allowedSymlinks.append("\n");  // we want to be on a new line
                }
            }
        }
        allowedSymlinks.append(m_origInstance->gameRoot().toUtf8());
        allowedSymlinks.append("\n");
        if (allowedSymlinksFile.isSymLink()) {
            FS::deletePath(
                allowedSymlinksFile
                    .filePath());  // we dont want to modify the original. also make sure the resulting file is not itself a link.
        }

        auto res = FS::write(allowedSymlinksFile.filePath(), allowedSymlinks);
        if (!res) {
            qCritical() << "Failed to write symlink :" << res.error();
        }
    }

    emitSucceeded();
}

bool InstanceCopyTask::abort()
{
    if (m_copyFutureWatcher.isRunning()) {
        m_cancelRequested = true;
        setAbortable(false);
        setStatus(tr("Finishing current file operations before discarding the copy..."));
        return true;
    }
    return false;
}
