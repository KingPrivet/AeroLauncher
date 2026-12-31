// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (c) 2022 flowln <flowlnlnln@gmail.com>
 *  Copyright (c) 2023 Rachel Powers <508861+Ryex@users.noreply.github.com>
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
 *
 * This file incorporates work covered by the following copyright and
 * permission notice:
 *
 *      Copyright 2013-2021 MultiMC Contributors
 *
 *      Licensed under the Apache License, Version 2.0 (the "License");
 *      you may not use this file except in compliance with the License.
 *      You may obtain a copy of the License at
 *
 *          http://www.apache.org/licenses/LICENSE-2.0
 *
 *      Unless required by applicable law or agreed to in writing, software
 *      distributed under the License is distributed on an "AS IS" BASIS,
 *      WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *      See the License for the specific language governing permissions and
 *      limitations under the License.
 */
#include "ConcurrentTask.h"

#include <QDebug>
#include "tasks/Task.h"

ConcurrentTask::ConcurrentTask(QString task_name, int max_concurrent) : Task(), m_total_max_size(max_concurrent)
{
    setObjectName(task_name);
}

ConcurrentTask::~ConcurrentTask()
{
    for (auto task : m_doing) {
        if (task)
            task->disconnect(this);
    }
}

auto ConcurrentTask::getStepProgress() const -> TaskStepProgressList
{
    return m_task_progress.values();
}

void ConcurrentTask::addTask(Task::Ptr task)
{
    if (!isRunning() || !m_abortRequested)
        m_queue.append(task);
}

void ConcurrentTask::start()
{
    if (!isRunning()) {
        ++m_runGeneration;
        m_abortRequested = false;
        m_abortFailed = false;
    }
    Task::start();
}

void ConcurrentTask::queueNextSubTask()
{
    const auto generation = m_runGeneration;
    QMetaObject::invokeMethod(this, [this, generation] {
        if (isRunning() && generation == m_runGeneration)
            executeNextSubTask();
    }, Qt::QueuedConnection);
}

void ConcurrentTask::executeTask()
{
    if (!isRunning())
        return;
    for (auto i = 0; i < m_total_max_size; i++)
        queueNextSubTask();
}

bool ConcurrentTask::abort()
{
    if (!isRunning() || m_abortRequested)
        return true;
    const auto active = m_doing.values();
    for (const auto& task : active) {
        if (task->isRunning() && !task->canAbort())
            return false;
    }

    m_abortRequested = true;
    m_queue.clear();
    for (const auto& task : active) {
        if (!m_doing.contains(task.get()))
            continue;
        if (!task->isRunning())
            subTaskFinished(task, TaskStepState::Failed);
        else if (!task->abort())
            m_abortFailed = true;
    }

    // Wait until asynchronous subtasks finish writing before publishing cancellation.
    if (m_doing.isEmpty())
        executeNextSubTask();
    return true;
}

void ConcurrentTask::clear()
{
    Q_ASSERT(!isRunning());

    m_done.clear();
    m_failed.clear();
    m_succeeded.clear();
    m_queue.clear();
    m_task_progress.clear();

    m_progress = 0;
}

void ConcurrentTask::executeNextSubTask()
{
    if (!isRunning()) {
        return;
    }
    if (m_abortRequested) {
        if (m_doing.isEmpty()) {
            if (m_abortFailed)
                Task::emitFailed(tr("Failed to abort all running tasks."));
            else
                emitAborted();
        }
        return;
    }
    if (m_doing.count() >= m_total_max_size) {
        return;
    }
    if (m_queue.isEmpty()) {
        if (m_doing.isEmpty()) {
            if (m_failed.isEmpty()) {
                emitSucceeded();
            } else if (m_failed.count() == 1) {
                auto task = m_failed.keys().first();
                auto reason = task->failReason();
                if (reason.isEmpty()) {  // clearly a bug somewhere
                    reason = tr("Task failed");
                }
                emitFailed(reason);
            } else {
                QStringList failReason;
                for (auto t : m_failed) {
                    auto reason = t->failReason();
                    if (!reason.isEmpty()) {
                        failReason << reason;
                    }
                }
                if (failReason.isEmpty()) {
                    emitFailed(tr("Multiple subtasks failed"));
                } else {
                    emitFailed(tr("Multiple subtasks failed\n%1").arg(failReason.join("\n")));
                }
            }
        }
        return;
    }

    startSubTask(m_queue.dequeue());
}

void ConcurrentTask::startSubTask(Task::Ptr next)
{
    m_doing.insert(next.get(), next);

    const auto task_progress = std::make_shared<TaskStepProgress>(next->getUid());
    m_task_progress.insert(next->getUid(), task_progress);
    const auto generation = m_runGeneration;
    const auto isCurrentAttempt = [this, next, generation, task_progress] {
        return generation == m_runGeneration && m_task_progress.value(next->getUid()) == task_progress;
    };

    // Queued deliveries from an old attempt can outlive disconnect(). Ignore
    // them even when the same Task object is subsequently reused for a retry.
    connect(next.get(), &Task::succeeded, this, [this, next, isCurrentAttempt] {
        if (isCurrentAttempt())
            subTaskSucceeded(next);
    });
    connect(next.get(), &Task::failed, this, [this, next, isCurrentAttempt](QString msg) {
        if (isCurrentAttempt())
            subTaskFailed(next, msg);
    });
    connect(next.get(), &Task::aborted, this, [this, next, isCurrentAttempt] {
        if (isCurrentAttempt())
            subTaskFailed(next, "Aborted");
    });
    connect(next.get(), &Task::status, this, [this, next, isCurrentAttempt](QString msg) {
        if (isCurrentAttempt())
            subTaskStatus(next, msg);
    });
    connect(next.get(), &Task::details, this, [this, next, isCurrentAttempt](QString msg) {
        if (isCurrentAttempt())
            subTaskDetails(next, msg);
    });
    connect(next.get(), &Task::stepProgress, this, [this, isCurrentAttempt](const TaskStepProgress& progress) {
        if (isCurrentAttempt())
            emit stepProgress(progress);
    });
    connect(next.get(), &Task::progress, this, [this, next, isCurrentAttempt](qint64 current, qint64 total) {
        if (isCurrentAttempt())
            subTaskProgress(next, current, total);
    });

    updateState();

    QMetaObject::invokeMethod(this, [this, next, isCurrentAttempt] {
        if (isRunning() && !m_abortRequested && isCurrentAttempt())
            next->start();
    }, Qt::QueuedConnection);
}

void ConcurrentTask::subTaskFinished(Task::Ptr task, TaskStepState state)
{
    if (!m_doing.contains(task.get()))
        return;
    if (m_abortRequested)
        state = TaskStepState::Failed;
    m_done.insert(task.get(), task);
    (state == TaskStepState::Succeeded ? m_succeeded : m_failed).insert(task.get(), task);

    m_doing.remove(task.get());

    auto task_progress = *m_task_progress.value(task->getUid());
    task_progress.state = state;
    m_task_progress.remove(task->getUid());

    disconnect(task.get(), 0, this, 0);

    if (!isRunning())
        return;
    emit stepProgress(task_progress);
    updateState();
    queueNextSubTask();
}

void ConcurrentTask::subTaskSucceeded(Task::Ptr task)
{
    subTaskFinished(task, TaskStepState::Succeeded);
}

void ConcurrentTask::subTaskFailed(Task::Ptr task, [[maybe_unused]] const QString& msg)
{
    subTaskFinished(task, TaskStepState::Failed);
}

void ConcurrentTask::subTaskStatus(Task::Ptr task, const QString& msg)
{
    auto task_progress = m_task_progress.value(task->getUid());
    if (!isRunning() || !task_progress)
        return;
    task_progress->status = msg;
    task_progress->state = TaskStepState::Running;

    emit stepProgress(*task_progress);

    if (totalSize() == 1) {
        setStatus(msg);
    }
}

void ConcurrentTask::subTaskDetails(Task::Ptr task, const QString& msg)
{
    auto task_progress = m_task_progress.value(task->getUid());
    if (!isRunning() || !task_progress)
        return;
    task_progress->details = msg;
    task_progress->state = TaskStepState::Running;

    emit stepProgress(*task_progress);

    if (totalSize() == 1) {
        setDetails(msg);
    }
}

void ConcurrentTask::subTaskProgress(Task::Ptr task, qint64 current, qint64 total)
{
    auto task_progress = m_task_progress.value(task->getUid());
    if (!isRunning() || !task_progress)
        return;

    task_progress->update(current, total);

    emit stepProgress(*task_progress);
    updateState();

    if (totalSize() == 1) {
        setProgress(task_progress->current, task_progress->total);
    }
}

void ConcurrentTask::updateState()
{
    if (totalSize() > 1) {
        setProgress(m_done.count(), totalSize());
        setStatus(tr("Executing %1 task(s) (%2 out of %3 are done)")
                      .arg(QString::number(m_doing.count()), QString::number(m_done.count()), QString::number(totalSize())));
    } else {
        QString status = tr("Please wait...");
        if (m_queue.size() > 0) {
            status = tr("Waiting for a task to start...");
        } else if (m_doing.size() > 0) {
            status = tr("Executing 1 task:");
        } else if (m_done.size() > 0) {
            status = tr("Task finished.");
        }
        setStatus(status);
    }
}
