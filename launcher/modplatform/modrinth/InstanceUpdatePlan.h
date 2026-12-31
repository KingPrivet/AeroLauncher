#pragma once
#include "FileSystem.h"
#include "StringUtils.h"
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QQueue>
#include <QSet>
#include <QUrl>
#include <algorithm>
#include <filesystem>
#include <utility>
#include <vector>

namespace Modrinth {
struct PackFile {
    QString path;
    QCryptographicHash::Algorithm hashAlgorithm;
    QByteArray hash;
    QQueue<QUrl> downloads;
    bool required = true;
};

inline const QString disabledSuffix = QStringLiteral(".disabled");
inline QString enabledPath(QString path)
{
    if (path.endsWith(disabledSuffix))
        path.chop(disabledSuffix.size());
    return path;
}
inline QString disabledPath(const QString& path)
{
    return enabledPath(path) + disabledSuffix;
}
inline QString packPathKey(const QString& path)
{
    auto key = QDir::cleanPath(QDir::fromNativeSeparators(path));
#ifdef Q_OS_WIN
    key = key.toCaseFolded();
#endif
    return key;
}
struct PackUpdatePlan {
    std::vector<PackFile> downloads;
    QStringList removals;
};

// Preserve choices based on actual local files, not the manifest defaults.
inline PackUpdatePlan planUpdate(const QDir& gameDir, const std::vector<PackFile>& oldFiles, std::vector<PackFile> newFiles)
{
    PackUpdatePlan plan;
    QSet<QString> newPaths;
    QSet<QString> retained;
    QHash<QString, QStringList> retainedAliases;
    for (const auto& file : newFiles)
        newPaths.insert(packPathKey(enabledPath(file.path)));
    const auto exists = [&gameDir](const QString& name) {
        const auto path = FS::getSafePathInRoot(gameDir.absolutePath(), name);
        return path && QFileInfo(*path).isFile();
    };
    const auto samePath = [&gameDir](const QString& a, const QString& b) {
        const auto keyA = packPathKey(a);
        const auto keyB = packPathKey(b);
        if (keyA == keyB)
            return true;
        if (keyA.toCaseFolded() != keyB.toCaseFolded())
            return false;
        // Case-insensitive volumes are also possible on Unix. Check the
        // actual files for aliases rather than folding unrelated paths.
        const auto pathA = FS::getSafePathInRoot(gameDir.absolutePath(), a);
        const auto pathB = FS::getSafePathInRoot(gameDir.absolutePath(), b);
        if (!pathA || !pathB)
            return false;
        std::error_code ec;
        return std::filesystem::equivalent(StringUtils::toStdString(*pathA), StringUtils::toStdString(*pathB), ec) && !ec;
    };
    const auto matches = [&gameDir](const PackFile& file, const QString& name) {
        const auto path = FS::getSafePathInRoot(gameDir.absolutePath(), name);
        if (!path || !QFileInfo(*path).isFile())
            return false;
        QFile local(*path);
        if (!local.open(QIODevice::ReadOnly))
            return false;
        QCryptographicHash hash(file.hashAlgorithm);
        return hash.addData(&local) && hash.result() == file.hash;
    };
    for (auto& file : newFiles) {
        const auto path = enabledPath(file.path);
        const auto disabledName = disabledPath(path);
        const auto key = packPathKey(path);
        const bool presentEnabled = exists(path);
        const bool presentDisabled = exists(disabledName);
        bool disabled = !file.required || file.path.endsWith(disabledSuffix);
        if (presentEnabled || presentDisabled) {
            // If both variants exist, identify the managed one by its former
            // hash rather than accidentally replacing a user's other file.
            bool managedEnabled = false;
            bool managedDisabled = false;
            for (const auto& old : oldFiles) {
                if (packPathKey(enabledPath(old.path)) != key && !samePath(path, enabledPath(old.path)) &&
                    !samePath(disabledName, disabledPath(old.path)))
                    continue;
                managedEnabled |= presentEnabled && matches(old, path);
                managedDisabled |= presentDisabled && matches(old, disabledName);
            }
            if (managedEnabled || managedDisabled) {
                disabled = !managedEnabled && managedDisabled;
            } else {
                const bool newEnabled = presentEnabled && matches(file, path);
                const bool newDisabled = presentDisabled && matches(file, disabledName);
                if (newEnabled || newDisabled)
                    disabled = !newEnabled && newDisabled;
                else if (presentEnabled != presentDisabled)
                    disabled = presentDisabled;
            }
        } else {
            const PackFile* renamed = nullptr;
            bool ambiguous = false;
            for (const auto& old : oldFiles) {
                if (old.hashAlgorithm != file.hashAlgorithm || old.hash != file.hash || newPaths.contains(packPathKey(enabledPath(old.path))))
                    continue;
                if (renamed) {
                    ambiguous = true;
                    break;
                }
                renamed = &old;
            }
            if (renamed && !ambiguous) {
                const bool oldEnabled = matches(*renamed, enabledPath(renamed->path));
                const bool oldDisabled = matches(*renamed, disabledPath(renamed->path));
                if (oldEnabled || oldDisabled)
                    disabled = !oldEnabled && oldDisabled;
            }
        }
        file.path = disabled ? disabledName : path;
        if (matches(file, file.path)) {
            const auto retainedKey = packPathKey(file.path);
            retained.insert(retainedKey);
            retainedAliases[retainedKey.toCaseFolded()].append(file.path);
        } else {
            plan.downloads.push_back(std::move(file));
        }
    }
    QSet<QString> scheduled;
    for (const auto& old : oldFiles) {
        for (const auto& path : { enabledPath(old.path), disabledPath(old.path) }) {
            const auto key = packPathKey(path);
            // Only confirmed old pack files may be removed; a second local
            // variant with different contents may belong to the user.
            const auto aliases = retainedAliases.value(key.toCaseFolded());
            const bool retainedOnDisk = retained.contains(key) || std::ranges::any_of(aliases, [&](const auto& alias) { return samePath(path, alias); });
            if (!retainedOnDisk && !scheduled.contains(key) && matches(old, path)) {
                plan.removals.append(path);
                scheduled.insert(key);
            }
        }
    }
    return plan;
}
}  // namespace Modrinth
