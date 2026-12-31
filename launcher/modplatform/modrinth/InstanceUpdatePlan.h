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
    return QDir::cleanPath(QDir::fromNativeSeparators(path));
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
    QHash<QString, QStringList> newAliases;
    QSet<QString> retained;
    QHash<QString, QStringList> retainedAliases;
    for (const auto& file : newFiles) {
        const auto key = packPathKey(enabledPath(file.path));
        newPaths.insert(key);
        newAliases[key.toCaseFolded()].append(key);
    }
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
        // Case-sensitive directories are possible even on Windows, and
        // case-insensitive volumes also exist on Unix. Check actual files.
        const auto pathA = FS::getSafePathInRoot(gameDir.absolutePath(), a);
        const auto pathB = FS::getSafePathInRoot(gameDir.absolutePath(), b);
        if (!pathA || !pathB)
            return false;
        std::error_code ec;
        if (!std::filesystem::equivalent(StringUtils::toStdString(*pathA), StringUtils::toStdString(*pathB), ec) || ec)
            return false;

        // A case-sensitive directory may contain two differently named
        // hardlinks to the same inode. They are distinct managed *paths*.
        // Check the actual names of each differing directory entry rather
        // than conflating them solely because equivalent() returned true.
        const auto componentsA = keyA.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        const auto componentsB = keyB.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        if (componentsA.size() != componentsB.size())
            return false;
        QDir parent(gameDir);
        for (qsizetype i = 0; i < componentsA.size(); ++i) {
            const auto& componentA = componentsA.at(i);
            const auto& componentB = componentsB.at(i);
            if (componentA != componentB) {
                const auto entries = parent.entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDir::NoSort);
                if (entries.contains(componentA, Qt::CaseSensitive) && entries.contains(componentB, Qt::CaseSensitive))
                    return false;
            }
            if (i + 1 < componentsA.size() && !parent.cd(componentA))
                return false;
        }
        return true;
    };
    const auto stillInNewManifest = [&](const QString& name) {
        const auto key = packPathKey(enabledPath(name));
        if (newPaths.contains(key))
            return true;
        const auto aliases = newAliases.value(key.toCaseFolded());
        return std::ranges::any_of(aliases, [&](const auto& other) {
            return samePath(key, other) || samePath(disabledPath(key), disabledPath(other));
        });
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
                if (old.hashAlgorithm != file.hashAlgorithm || old.hash != file.hash || stillInNewManifest(old.path))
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
    QHash<QString, QStringList> scheduledAliases;
    for (const auto& old : oldFiles) {
        for (const auto& path : { enabledPath(old.path), disabledPath(old.path) }) {
            const auto key = packPathKey(path);
            // Only confirmed old pack files may be removed; a second local
            // variant with different contents may belong to the user.
            const auto aliases = retainedAliases.value(key.toCaseFolded());
            const bool retainedOnDisk = retained.contains(key) || std::ranges::any_of(aliases, [&](const auto& alias) { return samePath(path, alias); });
            const auto removalsWithSameCase = scheduledAliases.value(key.toCaseFolded());
            const bool alreadyScheduled = scheduled.contains(key) ||
                std::ranges::any_of(removalsWithSameCase, [&](const auto& alias) { return samePath(path, alias); });
            if (!retainedOnDisk && !alreadyScheduled && matches(old, path)) {
                plan.removals.append(path);
                scheduled.insert(key);
                scheduledAliases[key.toCaseFolded()].append(path);
            }
        }
    }
    return plan;
}
}  // namespace Modrinth
