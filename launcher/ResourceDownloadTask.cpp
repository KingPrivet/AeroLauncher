// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (c) 2022-2023 flowln <flowlnlnln@gmail.com>
 *  Copyright (C) 2022 Sefa Eyeoglu <contact@scrumplex.net>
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

#include "ResourceDownloadTask.h"

#include <QFile>
#include <QFileInfo>
#include <utility>

#include "Application.h"

#include "FileSystem.h"
#include "minecraft/mod/MetadataHandler.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "minecraft/mod/ResourceFolderModel.h"

#include "minecraft/mod/ShaderPackFolderModel.h"
#include "modplatform/ModIndex.h"
#include "modplatform/helpers/HashUtils.h"
#include "net/ApiRequest.h"
#include "net/ChecksumValidator.h"

namespace {
Net::ModrinthDownloadMeta createModrinthMeta(MinecraftInstance* instance, QString reason, QString dependentOn)
{
    auto* profile = instance->getPackProfile();
    if (!profile) {
        return {};
    }

    auto loaders = profile->getModLoaders();

    return { .reason = std::move(reason),
             .gameVersion = profile->getComponentVersion("net.minecraft"),
             .loader = !loaders.isEmpty() ? std::ranges::min_element(loaders)->toString() : "",
             .dependentOn = std::move(dependentOn) };
}
}  // namespace

ResourceDownloadTask::ResourceDownloadTask(ModPlatform::IndexedPack::Ptr pack,
                                           ModPlatform::IndexedVersion version,
                                           ResourceFolderModel* packs,
                                           bool isIndexed,
                                           QString downloadReason,
                                           QString dependentOn)
    : m_pack(std::move(pack)), m_pack_version(std::move(version)), m_pack_model(packs)
{
    const auto directory = m_pack_model->dir();
    if (getFilename().isEmpty() || getFilename() == "." || getFilename() == ".." ||
        QFileInfo(getFilename()).fileName() != getFilename()) {
        m_prepareError = tr("Invalid resource file name.");
        return;
    }
    auto outputPath = directory.absoluteFilePath(getFilename());
    if (isIndexed) {
        if (!FS::ensureFolderPathExists(directory.absolutePath())) {
            m_prepareError = tr("Cannot create the resource directory.");
            return;
        }
        const auto sibling = QFileInfo(directory.absolutePath()).absolutePath();
        m_staging = std::make_unique<QTemporaryDir>(FS::PathCombine(sibling, QStringLiteral(".aero-resource-XXXXXX")));
        if (!m_staging->isValid()) {
            m_prepareError = m_staging->errorString();
            return;
        }
        outputPath = FS::PathCombine(m_staging->path(), getFilename());
    }

    m_filesNetJob.reset(new NetJob(tr("Resource download"), APPLICATION->network()));
    m_filesNetJob->setStatus(tr("Downloading resource:\n%1").arg(m_pack_version.downloadUrl));

    auto action = Net::ApiRequest::makeFile(
        m_pack_version.downloadUrl, outputPath, Net::Request::Option::NoOptions,
        createModrinthMeta(m_pack_model->instance(), std::move(downloadReason), std::move(dependentOn)));
    if (!m_pack_version.hashType.isEmpty() && !m_pack_version.hash.isEmpty()) {
        switch (Hashing::algorithmFromString(m_pack_version.hashType)) {
            case Hashing::Algorithm::Md4:
                action->addValidator(new Net::ChecksumValidator(QCryptographicHash::Algorithm::Md4, m_pack_version.hash));
                break;
            case Hashing::Algorithm::Md5:
                action->addValidator(new Net::ChecksumValidator(QCryptographicHash::Algorithm::Md5, m_pack_version.hash));
                break;
            case Hashing::Algorithm::Sha1:
                action->addValidator(new Net::ChecksumValidator(QCryptographicHash::Algorithm::Sha1, m_pack_version.hash));
                break;
            case Hashing::Algorithm::Sha256:
                action->addValidator(new Net::ChecksumValidator(QCryptographicHash::Algorithm::Sha256, m_pack_version.hash));
                break;
            case Hashing::Algorithm::Sha512:
                action->addValidator(new Net::ChecksumValidator(QCryptographicHash::Algorithm::Sha512, m_pack_version.hash));
                break;
            default:
                break;
        }
    }
    m_filesNetJob->addNetAction(action);
    connect(m_filesNetJob.get(), &NetJob::succeeded, this, &ResourceDownloadTask::downloadSucceeded);
    connect(m_filesNetJob.get(), &NetJob::progress, this, &ResourceDownloadTask::downloadProgressChanged);
    connect(m_filesNetJob.get(), &NetJob::stepProgress, this, &ResourceDownloadTask::propagateStepProgress);
    connect(m_filesNetJob.get(), &NetJob::failed, this, &ResourceDownloadTask::downloadFailed);

    addTask(m_filesNetJob);
}

void ResourceDownloadTask::executeTask()
{
    if (!isRunning())
        return;
    if (!m_prepareError.isEmpty()) {
        emitFailed(m_prepareError);
        return;
    }
    SequentialTask::executeTask();
}

void ResourceDownloadTask::downloadSucceeded()
{
    m_filesNetJob.reset();
    if (!isRunning() || m_abortRequested || !m_staging)
        return;

    const auto installed = m_pack_model->dir();
    const auto installedIndex = m_pack_model->indexDir();
    const QDir prepared(m_staging->path());
    const auto relativeIndex = installed.relativeFilePath(installedIndex.absolutePath());
    const QDir preparedIndex(prepared.absoluteFilePath(relativeIndex));
    auto project = *m_pack;
    const auto old = Metadata::get(installedIndex, project.addonId);
    if (old.isValid())
        project.slug = old.slug;
    auto replacement = Metadata::create(preparedIndex, project, m_pack_version);
    replacement.lockUpdate = old.isValid() && old.lockUpdate;
    if (auto result = Metadata::update(preparedIndex, replacement); !result) {
        emitFailed(result.error());
        return;
    }

    QStringList removals;
    const auto oldFilename = old.filename;
    if (old.isValid() && !oldFilename.isEmpty() && QFileInfo(oldFilename).fileName() == oldFilename) {
        const auto oldPath = installed.absoluteFilePath(oldFilename);
        const auto oldDisabledPath = oldPath + QStringLiteral(".disabled");
        const bool disabled = !QFileInfo::exists(oldPath) && QFileInfo::exists(oldDisabledPath);
        if (disabled) {
            const auto stageFile = prepared.absoluteFilePath(getFilename());
            if (!QFile::rename(stageFile, stageFile + QStringLiteral(".disabled"))) {
                emitFailed(tr("Could not preserve the disabled state of the resource."));
                return;
            }
        }
        removals.append(disabled ? oldDisabledPath : oldPath);
        const auto oldIndex = Packwiz::V1::modIndexFileName(installedIndex, old.slug);
        const auto newIndex = Packwiz::V1::modIndexFileName(preparedIndex, replacement.slug);
        if (oldIndex != newIndex)
            removals.append(installedIndex.absoluteFilePath(oldIndex));
        if (oldFilename != getFilename() && dynamic_cast<ShaderPackFolderModel*>(m_pack_model) != nullptr) {
            const auto oldConfig = installed.absoluteFilePath(oldFilename + QStringLiteral(".txt"));
            const auto configName = getFilename() + QStringLiteral(".txt");
            if (QFileInfo::exists(oldConfig) && !QFileInfo::exists(installed.absoluteFilePath(configName))) {
                if (!QFile::copy(oldConfig, prepared.absoluteFilePath(configName))) {
                    emitFailed(tr("Could not preserve the shader settings."));
                    return;
                }
                removals.append(oldConfig);
            }
        }
    }

    if (auto result = FS::applyStagedUpdate(prepared.absolutePath(), installed.absolutePath(), removals, false); !result) {
        emitFailed(result.error());
        return;
    }
    m_staging.reset();
    m_pack_model->update();
}

void ResourceDownloadTask::downloadFailed(QString reason)
{
    m_filesNetJob.reset();
    if (isRunning() && !m_abortRequested)
        emitFailed(std::move(reason));
}

void ResourceDownloadTask::downloadProgressChanged(qint64 current, qint64 total)
{
    emit progress(current, total);
}
