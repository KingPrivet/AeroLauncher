#include <QTest>
#include <QSignalSpy>
#include <QNetworkAccessManager>
#include <QThread>
#include <QTimer>

#include <tasks/ConcurrentTask.h>
#include <tasks/MultipleOptionsTask.h>
#include <tasks/SequentialTask.h>
#include <tasks/Task.h>
#include "net/NetJob.h"
#include "modplatform/EnsureMetadataTask.h"

#include <array>

/* Does nothing. Only used for testing. */
class BasicTask : public Task {
    Q_OBJECT

    friend class TaskTest;

   public:
    BasicTask(bool show_debug_log = true) : Task(show_debug_log) {}

   private:
    void executeTask() override { emitSucceeded(); }
};

/* Does nothing. Only used for testing. */
class BasicTask_MultiStep : public Task {
    Q_OBJECT

    friend class TaskTest;

   private:
    auto isMultiStep() const -> bool override { return true; }

    void executeTask() override {}
};

class DeferredAbortTask : public Task {
    Q_OBJECT
   public:
    bool abort() override
    {
        // Simulates extraction which only stops on a later event-loop cycle.
        QTimer::singleShot(0, this, [this] { emitAborted(); });
        return true;
    }
    bool canAbort() const override { return true; }
   private:
    void executeTask() override {}
};

class LateSuccessTask : public Task {
   public:
    bool canAbort() const override { return true; }
    bool abort() override
    {
        // The child's work completed at about the same time as cancellation.
        QTimer::singleShot(0, this, [this] { emitSucceeded(); });
        return true;
    }
   private:
    void executeTask() override {}
};

class FailingTask : public Task {
   private:
    void executeTask() override { emitFailed("expected failure"); }
};

class LateFailureTask : public Task {
   public:
    bool canAbort() const override { return true; }
    bool abort() override
    {
        QTimer::singleShot(0, this, [this] { emitFailed("late network failure"); });
        return true;
    }
   private:
    void executeTask() override {}
};

class ManuallyCompletedTask : public Task {
   public:
    bool canAbort() const override { return true; }
    bool abort() override { return false; }
    void complete() { emitSucceeded(); }
   private:
    void executeTask() override {}
};

class MetadataResourceFixture : public Resource {
   public:
    MetadataResourceFixture() : Resource(QFileInfo())
    {
        m_type = ResourceType::SINGLEFILE;
        m_status = ResourceStatus::NoMetadata;
        m_name = QStringLiteral("test resource");
        m_internalId = QStringLiteral("test.jar");
    }
};

class MetadataTaskHarness : public EnsureMetadataTask {
   public:
    MetadataTaskHarness(Task::Ptr versions, Task::Ptr projects, QHash<QString, Resource*>& resources,
                        ModPlatform::ResourceProvider provider = ModPlatform::ResourceProvider::MODRINTH)
        : EnsureMetadataTask(resources, QDir(), provider), m_versions(std::move(versions)), m_projects(std::move(projects)) {}
    int versionCreations = 0;
    int projectCreations = 0;
   protected:
    Task::Ptr createVersionsTask() override
    {
        ++versionCreations;
        return m_versions;
    }
    Task::Ptr createProjectsTask() override
    {
        ++projectCreations;
        return m_projects;
    }
   private:
    Task::Ptr m_versions;
    Task::Ptr m_projects;
};

class BigConcurrentTask : public ConcurrentTask {
    Q_OBJECT

    void executeNextSubTask() override
    {
        // This is here only to help fill the stack a bit more quickly (if there's an issue, of course :^))
        // Each tasks thus adds 1024 * 4 bytes to the stack, at the very least.
        [[maybe_unused]] volatile std::array<uint32_t, 1024> some_data_on_the_stack{};

        ConcurrentTask::executeNextSubTask();
    }
};

class BigConcurrentTaskThread : public QThread {
    Q_OBJECT

    QTimer m_deadline;
    void run() override
    {
        BigConcurrentTask big_task;
        m_deadline.setInterval(10000);

        // NOTE: Arbitrary value that manages to trigger a problem when there is one.
        //       Considering each tasks, in a problematic state, adds 1024 * 4 bytes to the stack,
        //       this number is enough to fill up 16 MiB of stack, more than enough to cause a problem.
        static const unsigned s_num_tasks = 1 << 12;
        for (unsigned i = 0; i < s_num_tasks; i++) {
            auto sub_task = makeShared<BasicTask>(false);
            big_task.addTask(sub_task);
        }

        connect(&big_task, &Task::finished, this, &QThread::quit);
        connect(&m_deadline, &QTimer::timeout, this, [this] {
            passed_the_deadline = true;
            quit();
        });

        if (thread() != QThread::currentThread()) {
            QMetaObject::invokeMethod(this, &BigConcurrentTaskThread::start_timer, Qt::QueuedConnection);
        }
        big_task.run();

        exec();
    }
    void start_timer() { m_deadline.start(); }

   public:
    bool passed_the_deadline = false;
};

class TaskTest : public QObject {
    Q_OBJECT

   private slots:
    void test_abort_net_job_before_first_request()
    {
        QNetworkAccessManager network;
        NetJob job("cancel before request", &network, 1);
        QSignalSpy aborted(&job, &Task::aborted);
        QSignalSpy finished(&job, &Task::finished);
        QSignalSpy succeeded(&job, &Task::succeeded);
        job.start();
        QVERIFY(job.abort());
        QCOMPARE(job.getState(), Task::State::AbortedByUser);
        QCoreApplication::processEvents();
        QCOMPARE(aborted.count(), 1);
        QCOMPARE(finished.count(), 1);
        QCOMPARE(succeeded.count(), 0);
    }

    void test_abort_sequence_waits_for_child_stop()
    {
        auto child = makeShared<DeferredAbortTask>();
        SequentialTask sequence("cancel during extraction");
        sequence.addTask(child);
        QSignalSpy aborted(&sequence, &Task::aborted);
        QSignalSpy finished(&sequence, &Task::finished);
        QSignalSpy failed(&sequence, &Task::failed);
        sequence.start();
        QTRY_VERIFY(child->isRunning());
        QVERIFY(sequence.abort());
        QCOMPARE(finished.count(), 0);
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(aborted.count(), 1);
        QCOMPARE(failed.count(), 0);
        QCOMPARE(child->getState(), Task::State::AbortedByUser);
        QCOMPARE(sequence.getState(), Task::State::AbortedByUser);
    }

    void test_abort_options_before_first_attempt_data()
    {
        QTest::addColumn<bool>("withCandidate");
        QTest::newRow("empty") << false;
        QTest::newRow("queued") << true;
    }

    void test_abort_options_before_first_attempt()
    {
        QFETCH(bool, withCandidate);
        MultipleOptionsTask options;
        auto candidate = makeShared<BasicTask>();
        if (withCandidate)
            options.addTask(candidate);
        QSignalSpy aborted(&options, &Task::aborted);
        QSignalSpy finished(&options, &Task::finished);
        QSignalSpy failed(&options, &Task::failed);
        QSignalSpy succeeded(&options, &Task::succeeded);
        options.start();
        QVERIFY(options.abort());
        QCoreApplication::processEvents();
        QCOMPARE(options.getState(), Task::State::AbortedByUser);
        QCOMPARE(candidate->getState(), Task::State::Inactive);
        QCOMPARE(aborted.count(), 1);
        QCOMPARE(finished.count(), 1);
        QCOMPARE(failed.count(), 0);
        QCOMPARE(succeeded.count(), 0);
    }

    void test_abort_options_ignores_late_success()
    {
        MultipleOptionsTask options;
        auto candidate = makeShared<LateSuccessTask>();
        auto fallback = makeShared<BasicTask>();
        options.addTask(candidate);
        options.addTask(fallback);
        QSignalSpy aborted(&options, &Task::aborted);
        QSignalSpy finished(&options, &Task::finished);
        QSignalSpy failed(&options, &Task::failed);
        QSignalSpy succeeded(&options, &Task::succeeded);
        options.start();
        QTRY_VERIFY(candidate->isRunning());
        QVERIFY(options.abort());
        QCOMPARE(finished.count(), 0);
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(candidate->getState(), Task::State::Succeeded);
        QCOMPARE(fallback->getState(), Task::State::Inactive);
        QCOMPARE(options.getState(), Task::State::AbortedByUser);
        QCOMPARE(aborted.count(), 1);
        QCOMPARE(failed.count(), 0);
        QCOMPARE(succeeded.count(), 0);
    }

    void test_abort_options_from_started_signal_and_reuse()
    {
        MultipleOptionsTask options;
        auto candidate = makeShared<BasicTask>();
        options.addTask(candidate);
        QSignalSpy finished(&options, &Task::finished);
        const auto connection = connect(&options, &Task::started, this, [&options] { QVERIFY(options.abort()); });
        options.start();
        QCOMPARE(options.getState(), Task::State::AbortedByUser);
        QCOMPARE(finished.count(), 1);
        disconnect(connection);
        options.clear();
        options.addTask(candidate);
        options.start();
        QTRY_COMPARE(finished.count(), 2);
        QCOMPARE(options.getState(), Task::State::Succeeded);
    }

    void test_options_fallback_succeeds()
    {
        MultipleOptionsTask options;
        auto failed = makeShared<FailingTask>();
        auto successful = makeShared<BasicTask>();
        auto unused = makeShared<BasicTask>();
        options.addTask(failed);
        options.addTask(successful);
        options.addTask(unused);
        QSignalSpy finished(&options, &Task::finished);
        options.start();
        QTRY_COMPARE(finished.count(), 1);
        QVERIFY(options.wasSuccessful());
        QCOMPARE(failed->getState(), Task::State::Failed);
        QVERIFY(successful->wasSuccessful());
        QCOMPARE(unused->getState(), Task::State::Inactive);
    }

    void test_sequence_failure_does_not_start_next_step()
    {
        SequentialTask sequence;
        auto failed = makeShared<FailingTask>();
        auto unused = makeShared<BasicTask>();
        sequence.addTask(failed);
        sequence.addTask(unused);
        QSignalSpy finished(&sequence, &Task::finished);
        sequence.start();
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(sequence.getState(), Task::State::Failed);
        QCOMPARE(unused->getState(), Task::State::Inactive);
    }

    void test_metadata_abort_waits_for_current_stage_data()
    {
        QTest::addColumn<bool>("projectPhase");
        QTest::addColumn<int>("completion");
        QTest::newRow("versions-abort") << false << 0;
        QTest::newRow("versions-late-success") << false << 1;
        QTest::newRow("versions-late-failure") << false << 2;
        QTest::newRow("projects-abort") << true << 0;
        QTest::newRow("projects-late-success") << true << 1;
        QTest::newRow("projects-late-failure") << true << 2;
    }

    void test_metadata_abort_waits_for_current_stage()
    {
        QFETCH(bool, projectPhase);
        QFETCH(int, completion);
        Task::Ptr active;
        if (completion == 1)
            active = makeShared<LateSuccessTask>();
        else if (completion == 2)
            active = makeShared<LateFailureTask>();
        else
            active = makeShared<DeferredAbortTask>();
        Task::Ptr inactive = makeShared<BasicTask>();
        const auto versions = projectPhase ? inactive : active;
        const auto projects = projectPhase ? active : inactive;
        MetadataResourceFixture resource;
        QHash<QString, Resource*> resources{ { "hash", &resource } };
        MetadataTaskHarness task(versions, projects, resources);
        QSignalSpy finished(&task, &Task::finished);
        QSignalSpy aborted(&task, &Task::aborted);
        QSignalSpy failed(&task, &Task::failed);
        QSignalSpy succeeded(&task, &Task::succeeded);
        int unresolvedResources = 0;
        connect(&task, &EnsureMetadataTask::metadataFailed, &task, [&unresolvedResources](Resource*) { ++unresolvedResources; });
        task.start();
        QVERIFY(active->isRunning());
        QVERIFY(task.canAbort());
        QVERIFY(task.abort());
        QVERIFY(task.abort()); // repeated user request is idempotent
        QCOMPARE(finished.count(), 0);
        QVERIFY(task.isRunning());
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(task.getState(), Task::State::AbortedByUser);
        QCOMPARE(aborted.count(), 1);
        QCOMPARE(failed.count(), 0);
        QCOMPARE(succeeded.count(), 0);
        QCOMPARE(unresolvedResources, 0);
        QCOMPARE(task.projectCreations, projectPhase ? 1 : 0);
        if (!projectPhase)
            QCOMPARE(projects->getState(), Task::State::Inactive);
    }

    void test_metadata_project_failure_emits_only_failed()
    {
        Task::Ptr failure = makeShared<FailingTask>();
        Task::Ptr success = makeShared<BasicTask>();
        MetadataResourceFixture resource;
        QHash<QString, Resource*> resources{ { "hash", &resource } };
        MetadataTaskHarness task(success, failure, resources);
        QSignalSpy finished(&task, &Task::finished);
        QSignalSpy aborted(&task, &Task::aborted);
        QSignalSpy failed(&task, &Task::failed);
        QSignalSpy succeeded(&task, &Task::succeeded);
        task.start();
        QCOMPARE(task.getState(), Task::State::Failed);
        QCOMPARE(finished.count(), 1);
        QCOMPARE(aborted.count(), 0);
        QCOMPARE(failed.count(), 1);
        QCOMPARE(succeeded.count(), 0);
        QCOMPARE(task.projectCreations, 1);
    }

    void test_metadata_empty_does_not_contact_provider_data()
    {
        QTest::addColumn<bool>("alreadyCovered");
        QTest::newRow("no resources") << false;
        QTest::newRow("all resources already have metadata") << true;
    }

    void test_metadata_empty_does_not_contact_provider()
    {
        QFETCH(bool, alreadyCovered);
        Task::Ptr versions = makeShared<BasicTask>();
        Task::Ptr projects = makeShared<BasicTask>();
        QHash<QString, Resource*> empty;
        MetadataResourceFixture resource;
        if (alreadyCovered) {
            Metadata::ModStruct metadata{};
            metadata.slug = "sample";
            metadata.name = "sample";
            metadata.projectId = "sample-id";
            metadata.provider = ModPlatform::ResourceProvider::MODRINTH;
            resource.setMetadata(metadata);
            empty.insert("hash", &resource);
        }
        MetadataTaskHarness task(versions, projects, empty);
        QSignalSpy finished(&task, &Task::finished);
        int ready = 0;
        connect(&task, &EnsureMetadataTask::metadataReady, &task, [&ready](Resource*) { ++ready; });
        task.start();
        QVERIFY(task.wasSuccessful());
        QCOMPARE(finished.count(), 1);
        QCOMPARE(task.versionCreations, 0);
        QCOMPARE(task.projectCreations, 0);
        QCOMPARE(ready, alreadyCovered ? 1 : 0);
        QCOMPARE(versions->getState(), Task::State::Inactive);
        QCOMPARE(projects->getState(), Task::State::Inactive);
    }

    void test_metadata_version_failure_continues_to_fallback_provider()
    {
        MetadataResourceFixture resource;
        QHash<QString, Resource*> resources{ { "hash", &resource } };
        auto versions = makeShared<FailingTask>();
        auto unusedProjects = makeShared<BasicTask>();
        auto first = makeShared<MetadataTaskHarness>(versions, unusedProjects, resources, ModPlatform::ResourceProvider::MODRINTH);
        auto secondTry = makeShared<SequentialTask>();
        auto installation = makeShared<BasicTask>();
        shared_qobject_ptr<MetadataTaskHarness> second;
        auto alternativeVersions = makeShared<BasicTask>();
        auto alternativeProjects = makeShared<BasicTask>();
        SequentialTask sequence;
        int unresolvedResources = 0;
        // ResourceUpdateDialog adds the other provider to its fallback
        // sequence when the first reports an unresolved resource.
        connect(first.get(), &EnsureMetadataTask::metadataFailed, &sequence, [&](Resource* unresolved) {
            QCOMPARE(unresolved, static_cast<Resource*>(&resource));
            ++unresolvedResources;
            QHash<QString, Resource*> retry{ { "alternateHash", unresolved } };
            second = makeShared<MetadataTaskHarness>(alternativeVersions, alternativeProjects, retry, ModPlatform::ResourceProvider::FLAME);
            secondTry->addTask(second);
        });
        QSignalSpy firstWarnings(first.get(), &Task::warningLogged);
        QSignalSpy firstFailed(first.get(), &Task::failed);
        QSignalSpy firstSucceeded(first.get(), &Task::succeeded);
        QSignalSpy firstFinished(first.get(), &Task::finished);
        sequence.addTask(first);
        sequence.addTask(secondTry);
        sequence.addTask(installation);
        sequence.start();
        QTRY_VERIFY(sequence.wasSuccessful());
        QCOMPARE(firstWarnings.count(), 1);
        QCOMPARE(firstFailed.count(), 0);
        QCOMPARE(firstSucceeded.count(), 1);
        QCOMPARE(firstFinished.count(), 1);
        QCOMPARE(unresolvedResources, 1);
        QCOMPARE(first->projectCreations, 0);
        QCOMPARE(unusedProjects->getState(), Task::State::Inactive);
        QVERIFY(second);
        QCOMPARE(second->versionCreations, 1);
        QCOMPARE(second->projectCreations, 1);
        QVERIFY(alternativeVersions->wasSuccessful());
        QVERIFY(alternativeProjects->wasSuccessful());
        QVERIFY(installation->wasSuccessful());
    }

    void test_metadata_cancel_from_versions_success_signal()
    {
        auto versions = makeShared<ManuallyCompletedTask>();
        auto projects = makeShared<BasicTask>();
        MetadataResourceFixture resource;
        QHash<QString, Resource*> resources{ { "hash", &resource } };
        MetadataTaskHarness task(versions, projects, resources);
        QSignalSpy finished(&task, &Task::finished);
        QSignalSpy aborted(&task, &Task::aborted);
        connect(versions.get(), &Task::succeeded, &task, [&task, &finished] {
            QVERIFY(task.abort());
            // A cancellation from inside parsing must wait for the child's
            // finished signal before releasing instance staging.
            QCOMPARE(finished.count(), 0);
        });
        task.start();
        versions->complete();
        QCOMPARE(aborted.count(), 1);
        QCOMPARE(finished.count(), 1);
        QCOMPARE(task.projectCreations, 0);
        QCOMPARE(projects->getState(), Task::State::Inactive);
    }

    void test_metadata_refused_abort_does_not_cancel_success()
    {
        auto versions = makeShared<ManuallyCompletedTask>();
        auto projects = makeShared<BasicTask>();
        MetadataResourceFixture resource;
        QHash<QString, Resource*> resources{ { "hash", &resource } };
        MetadataTaskHarness task(versions, projects, resources);
        QSignalSpy finished(&task, &Task::finished);
        QSignalSpy aborted(&task, &Task::aborted);
        QSignalSpy succeeded(&task, &Task::succeeded);
        task.start();
        QVERIFY(!task.abort());
        QCOMPARE(finished.count(), 0);
        versions->complete();
        QCOMPARE(task.projectCreations, 1);
        QVERIFY(projects->wasSuccessful());
        QCOMPARE(succeeded.count(), 1);
        QCOMPARE(aborted.count(), 0);
        QCOMPARE(finished.count(), 1);
    }

    void test_SetStatus_NoMultiStep()
    {
        BasicTask t;
        QString status{ "test status" };

        t.setStatus(status);

        QCOMPARE(t.getStatus(), status);
        QCOMPARE(t.getStepProgress().isEmpty(), TaskStepProgressList{}.isEmpty());
    }

    void test_SetStatus_MultiStep()
    {
        BasicTask_MultiStep t;
        QString status{ "test status" };

        t.setStatus(status);

        QCOMPARE(t.getStatus(), status);
        // Even though it is multi step, it does not override the getStepStatus method,
        // so it should remain the same.
        QCOMPARE(t.getStepProgress().isEmpty(), TaskStepProgressList{}.isEmpty());
    }

    void test_SetProgress()
    {
        BasicTask t;
        int current = 42;
        int total = 207;

        t.setProgress(current, total);

        QCOMPARE(t.getProgress(), current);
        QCOMPARE(t.getTotalProgress(), total);
    }

    void test_basicRun()
    {
        BasicTask t;
        connect(&t, &Task::finished, &t,
                [&t] { QVERIFY2(t.wasSuccessful(), "Task finished but was not successful when it should have been."); });
        t.start();

        QVERIFY2(QTest::qWaitFor([&t]() { return t.isFinished(); }, 1000), "Task didn't finish as it should.");
    }

    void test_basicConcurrentRun()
    {
        auto t1 = makeShared<BasicTask>();
        auto t2 = makeShared<BasicTask>();
        auto t3 = makeShared<BasicTask>();

        ConcurrentTask t;

        t.addTask(t1);
        t.addTask(t2);
        t.addTask(t3);

        connect(&t, &Task::finished, &t, [&t, &t1, &t2, &t3] {
            QVERIFY2(t.wasSuccessful(), "Task finished but was not successful when it should have been.");
            QVERIFY(t1->wasSuccessful());
            QVERIFY(t2->wasSuccessful());
            QVERIFY(t3->wasSuccessful());
        });

        t.start();
        QVERIFY2(QTest::qWaitFor([&t]() { return t.isFinished(); }, 1000), "Task didn't finish as it should.");
    }

    // Tests if starting new tasks after the 6 initial ones is working
    void test_moreConcurrentRun()
    {
        auto t1 = makeShared<BasicTask>();
        auto t2 = makeShared<BasicTask>();
        auto t3 = makeShared<BasicTask>();
        auto t4 = makeShared<BasicTask>();
        auto t5 = makeShared<BasicTask>();
        auto t6 = makeShared<BasicTask>();
        auto t7 = makeShared<BasicTask>();
        auto t8 = makeShared<BasicTask>();
        auto t9 = makeShared<BasicTask>();

        ConcurrentTask t;

        t.addTask(t1);
        t.addTask(t2);
        t.addTask(t3);
        t.addTask(t4);
        t.addTask(t5);
        t.addTask(t6);
        t.addTask(t7);
        t.addTask(t8);
        t.addTask(t9);

        connect(&t, &Task::finished, &t, [&t, &t1, &t2, &t3, &t4, &t5, &t6, &t7, &t8, &t9] {
            QVERIFY2(t.wasSuccessful(), "Task finished but was not successful when it should have been.");
            QVERIFY(t1->wasSuccessful());
            QVERIFY(t2->wasSuccessful());
            QVERIFY(t3->wasSuccessful());
            QVERIFY(t4->wasSuccessful());
            QVERIFY(t5->wasSuccessful());
            QVERIFY(t6->wasSuccessful());
            QVERIFY(t7->wasSuccessful());
            QVERIFY(t8->wasSuccessful());
            QVERIFY(t9->wasSuccessful());
        });

        t.start();
        QVERIFY2(QTest::qWaitFor([&t]() { return t.isFinished(); }, 1000), "Task didn't finish as it should.");
    }

    void test_basicSequentialRun()
    {
        auto t1 = makeShared<BasicTask>();
        auto t2 = makeShared<BasicTask>();
        auto t3 = makeShared<BasicTask>();

        SequentialTask t;

        t.addTask(t1);
        t.addTask(t2);
        t.addTask(t3);

        connect(&t, &Task::finished, &t, [&t, &t1, &t2, &t3] {
            QVERIFY2(t.wasSuccessful(), "Task finished but was not successful when it should have been.");
            QVERIFY(t1->wasSuccessful());
            QVERIFY(t2->wasSuccessful());
            QVERIFY(t3->wasSuccessful());
        });

        t.start();
        QVERIFY2(QTest::qWaitFor([&t]() { return t.isFinished(); }, 1000), "Task didn't finish as it should.");
    }

    void test_basicMultipleOptionsRun()
    {
        auto t1 = makeShared<BasicTask>();
        auto t2 = makeShared<BasicTask>();
        auto t3 = makeShared<BasicTask>();

        MultipleOptionsTask t;

        t.addTask(t1);
        t.addTask(t2);
        t.addTask(t3);

        connect(&t, &Task::finished, &t, [&t, &t1, &t2, &t3] {
            QVERIFY2(t.wasSuccessful(), "Task finished but was not successful when it should have been.");
            QVERIFY(t1->wasSuccessful());
            QVERIFY(!t2->wasSuccessful());
            QVERIFY(!t3->wasSuccessful());
        });

        t.start();
        QVERIFY2(QTest::qWaitFor([&t]() { return t.isFinished(); }, 1000), "Task didn't finish as it should.");
    }

    void test_stackOverflowInConcurrentTask()
    {
        BigConcurrentTaskThread thread;

        thread.start();

        QVERIFY2(QTest::qWaitFor([&thread] { return thread.isFinished(); }, 15000), "Thread didn't finish as it should.");

        QVERIFY(!thread.passed_the_deadline);
    }
};

QTEST_GUILESS_MAIN(TaskTest)

#include "Task_test.moc"
