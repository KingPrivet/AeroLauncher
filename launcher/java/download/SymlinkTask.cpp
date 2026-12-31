// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (c) 2023-2024 Trial97 <alexandru.tripon97@gmail.com>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include "java/download/SymlinkTask.h"
#include <QFileInfo>

#include "FileSystem.h"
#include "StringUtils.h"
#include <filesystem>

namespace Java {
SymlinkTask::SymlinkTask(QString final_path) : m_path(final_path) {}

QString findBinPath(QString root, QString pattern)
{
    auto path = FS::PathCombine(root, pattern);
    if (QFileInfo::exists(path)) {
        return path;
    }

    auto entries = QDir(root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (auto& entry : entries) {
        path = FS::PathCombine(entry.absoluteFilePath(), pattern);
        if (QFileInfo::exists(path)) {
            return path;
        }
    }

    return {};
}

void SymlinkTask::executeTask()
{
    setStatus(tr("Checking for Java binary path"));
    const auto binPath = FS::PathCombine("bin", "java");
    const auto wantedPath = FS::PathCombine(m_path, binPath);
    if (QFileInfo::exists(wantedPath)) {
        emitSucceeded();
        return;
    }

    setStatus(tr("Searching for Java binary path"));
    const auto contentsPartialPath = FS::PathCombine("Contents", "Home", binPath);
    const auto relativePathToBin = findBinPath(m_path, contentsPartialPath);
    if (relativePathToBin.isEmpty()) {
        emitFailed(tr("Failed to find Java binary path"));
        return;
    }
    const auto folderToLink = relativePathToBin.chopped(binPath.length());

    setStatus(tr("Collecting folders to symlink"));
    auto entries = QDir(folderToLink).entryInfoList(QDir::NoDotAndDotDot | QDir::AllEntries);
    setProgress(0, entries.length());
    const QDir root(m_path);
    for (auto& entry : entries) {
        const auto relative = StringUtils::toStdString(root.relativeFilePath(entry.absoluteFilePath()));
        const auto destination = StringUtils::toStdString(root.absoluteFilePath(entry.fileName()));
        std::error_code error;
        if (entry.isDir())
            std::filesystem::create_directory_symlink(relative, destination, error);
        else
            std::filesystem::create_symlink(relative, destination, error);
        if (error) {
            emitFailed(QString::fromStdString(error.message()));
            return;
        }
        setProgress(m_progress + 1, m_progressTotal);
    }
    emitSucceeded();
}

}  // namespace Java
