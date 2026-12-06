#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "agents.h"
#include "backend.h"
#include "projects.h"
#include "store.h"
#include "theme.h"
#include "translator.h"

class MakaseTests : public QObject {
    Q_OBJECT

private slots:
    void aMissingFileIsAnEmptyList()
    {
        QTemporaryDir dir;
        Store store(dir.filePath("tasks.json"));
        Store::Data data;
        QString error;
        QVERIFY(store.read(&data, &error));
        QVERIFY(data.tasks.isEmpty());
        QVERIFY(!QFile::exists(store.path()));
    }

    void addWritesTheTask()
    {
        QTemporaryDir dir;
        Store store(dir.filePath("list/tasks.json"));
        QString id, error;
        QVERIFY2(store.add("  Pay\nthe rent ", QDate(2026, 12, 5), "monthly", &id, &error), qPrintable(error));
        QCOMPARE(id.size(), 8);

        Store::Data data;
        QVERIFY(store.read(&data, &error));
        QCOMPARE(data.tasks.size(), 1);
        QCOMPARE(data.tasks[0].id, id);
        QCOMPARE(data.tasks[0].title, QString("Pay the rent"));
        QCOMPARE(data.tasks[0].due, QDate(2026, 12, 5));
        QCOMPARE(data.tasks[0].repeat, QString("monthly"));
        QVERIFY(!data.tasks[0].done);
        QVERIFY(data.tasks[0].created.isValid());
    }

    void addRefusesAnEmptyTitleAndAnUnknownPeriod()
    {
        QTemporaryDir dir;
        Store store(dir.filePath("tasks.json"));
        QString id, error;
        QVERIFY(!store.add("   ", {}, "", &id, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!store.add("Call", {}, "hourly", &id, &error));
        QVERIFY(!QFile::exists(store.path()));
    }

    void doneAndUndone()
    {
        QTemporaryDir dir;
        Store store(dir.filePath("tasks.json"));
        QString id, error;
        QVERIFY(store.add("Call", QDate(2026, 12, 4), "", &id, &error));
        QVERIFY(store.setDone(id, true, QDate(2026, 12, 4), &error));

        Store::Data data;
        QVERIFY(store.read(&data, &error));
        QVERIFY(data.tasks[0].done);
        QVERIFY(data.tasks[0].completed.isValid());
        QCOMPARE(Store::bucket(data.tasks[0], QDate(2026, 12, 9)), QString("done"));

        QVERIFY(store.setDone(id, false, QDate(2026, 12, 4), &error));
        QVERIFY(store.read(&data, &error));
        QVERIFY(!data.tasks[0].done);
        QVERIFY(!data.tasks[0].completed.isValid());

        QVERIFY(!store.setDone("nope", true, QDate(2026, 12, 4), &error));
    }

    void aRepeatingTaskMovesToItsNextDate()
    {
        QTemporaryDir dir;
        Store store(dir.filePath("tasks.json"));
        QString id, error;
        QVERIFY(store.add("Water the plants", QDate(2026, 12, 1), "weekly", &id, &error));
        QVERIFY(store.setDone(id, true, QDate(2026, 12, 4), &error));

        Store::Data data;
        QVERIFY(store.read(&data, &error));
        QVERIFY(!data.tasks[0].done);
        QCOMPARE(data.tasks[0].due, QDate(2026, 12, 8));
    }

    void nextDates()
    {
        const QDate today(2026, 12, 4);
        QCOMPARE(Store::nextDue(QDate(2026, 12, 4), "daily", today), QDate(2026, 12, 5));
        // Long overdue: the next date is after today, not one step on.
        QCOMPARE(Store::nextDue(QDate(2026, 11, 1), "daily", today), QDate(2026, 12, 5));
        QCOMPARE(Store::nextDue(QDate(2026, 11, 20), "weekly", today), QDate(2026, 12, 11));
        // Done early: one step from its own date.
        QCOMPARE(Store::nextDue(QDate(2026, 12, 10), "weekly", today), QDate(2026, 12, 17));
        // The 31st stays the 31st after a shorter month.
        QCOMPARE(Store::nextDue(QDate(2026, 10, 31), "monthly", today), QDate(2026, 12, 31));
        QCOMPARE(Store::nextDue(QDate(2024, 2, 29), "yearly", today), QDate(2027, 2, 28));
        // No date: counted from today.
        QCOMPARE(Store::nextDue({}, "monthly", today), QDate(2027, 1, 4));
        QCOMPARE(Store::nextDue(QDate(2026, 12, 1), "", today), QDate(2026, 12, 1));
    }

    void editChangesTitleDateAndPeriod()
    {
        QTemporaryDir dir;
        Store store(dir.filePath("tasks.json"));
        QString id, error;
        QVERIFY(store.add("Call", {}, "", &id, &error));
        QVERIFY(store.edit(id, "Call the bank", QDate(2026, 12, 7), "yearly", &error));
        QVERIFY(!store.edit(id, "", {}, "", &error));

        Store::Data data;
        QVERIFY(store.read(&data, &error));
        QCOMPARE(data.tasks[0].title, QString("Call the bank"));
        QCOMPARE(data.tasks[0].due, QDate(2026, 12, 7));
        QCOMPARE(data.tasks[0].repeat, QString("yearly"));
    }

    void deleteCanBeTakenBack()
    {
        QTemporaryDir dir;
        Store store(dir.filePath("tasks.json"));
        QString first, second, restored, error;
        QVERIFY(store.add("One", {}, "", &first, &error));
        QVERIFY(store.add("Two", {}, "", &second, &error));
        QVERIFY(store.remove(first, &error));

        Store::Data data;
        QVERIFY(store.read(&data, &error));
        QCOMPARE(data.tasks.size(), 1);
        QCOMPARE(data.trash.size(), 1);

        QVERIFY(store.restore(&restored, &error));
        QCOMPARE(restored, first);
        QVERIFY(store.read(&data, &error));
        QCOMPARE(data.tasks.size(), 2);
        QVERIFY(data.trash.isEmpty());
        QVERIFY(!store.restore(&restored, &error));
    }

    void aBrokenFileIsLeftAsItIs()
    {
        QTemporaryDir dir;
        write(dir.filePath("tasks.json"), "not a list");
        Store store(dir.filePath("tasks.json"));
        Store::Data data;
        QString id, error;
        QVERIFY(!store.read(&data, &error));
        QVERIFY(!store.add("Call", {}, "", &id, &error));
        QCOMPARE(read(dir.filePath("tasks.json")), QByteArray("not a list"));
    }

    void fieldsOfALaterVersionSurviveASave()
    {
        QTemporaryDir dir;
        write(dir.filePath("tasks.json"),
              R"({"version": 2, "owner": "agent", "tasks": [{"id": "a", "title": "Old", "created": "2026-12-01T10:00:00Z", "note": "keep me"}]})");
        Store store(dir.filePath("tasks.json"));
        QString id, error;
        QVERIFY(store.add("New", {}, "", &id, &error));

        const QJsonObject object = QJsonDocument::fromJson(read(dir.filePath("tasks.json"))).object();
        QCOMPARE(object.value("owner").toString(), QString("agent"));
        QCOMPARE(object.value("tasks").toArray().size(), 2);
        QCOMPARE(object.value("tasks").toArray()[0].toObject().value("note").toString(), QString("keep me"));
    }

    void aTaskKeepsItsFolderAndAgent()
    {
        QTemporaryDir dir;
        Store store(dir.filePath("tasks.json"));
        QString id, error;
        QVERIFY2(store.add("Fix the build", {}, "", &id, &error, "/srv/projects/site/", "claude"), qPrintable(error));
        QVERIFY(!store.add("Bad folder", {}, "", nullptr, &error, "site", ""));
        QVERIFY(!store.add("Bad agent", {}, "", nullptr, &error, "", "rm -rf"));

        Store::Data data;
        QVERIFY(store.read(&data, &error));
        QCOMPARE(data.tasks.size(), 1);
        QCOMPARE(data.tasks[0].folder, QString("/srv/projects/site"));
        QCOMPARE(data.tasks[0].agent, QString("claude"));

        // A change to the title leaves them alone.
        QVERIFY(store.edit(id, "Fix the build today", {}, "", &error));
        QVERIFY(store.read(&data, &error));
        QCOMPARE(data.tasks[0].folder, QString("/srv/projects/site"));

        QVERIFY(store.assign(id, "", "codex", &error));
        QVERIFY(store.read(&data, &error));
        QVERIFY(data.tasks[0].folder.isEmpty());
        QCOMPARE(data.tasks[0].agent, QString("codex"));
        QVERIFY(!QJsonDocument::fromJson(read(store.path())).object().value("tasks").toArray()[0].toObject().contains("folder"));
        QVERIFY(!store.assign("nope", "", "", &error));
    }

    void aTaskKeepsItsInstructionAndLog()
    {
        QTemporaryDir dir;
        Store store(dir.filePath("tasks.json"));
        QString id, error;
        QVERIFY(store.add("Fix the build", {}, "", &id, &error, "/srv/projects/site", "claude"));
        QVERIFY(store.setInstruction(id, "  Run the tests.\r\nFix what fails.\x01 ", &error));
        QVERIFY(store.appendLog(id, "claude", "Two tests failed", &error));
        QVERIFY(store.appendLog(id, "", "Looks right", &error));
        QVERIFY(!store.appendLog(id, "claude", "  ", &error));
        QVERIFY(!store.appendLog("nope", "claude", "Lost", &error));
        QVERIFY(!store.setInstruction("nope", "Lost", &error));

        Store::Data data;
        QVERIFY(store.read(&data, &error));
        QCOMPARE(data.tasks[0].instruction, QString("Run the tests.\nFix what fails."));
        QCOMPARE(data.tasks[0].log.size(), 2);
        QCOMPARE(data.tasks[0].log[0].by, QString("claude"));
        QCOMPARE(data.tasks[0].log[0].text, QString("Two tests failed"));
        QVERIFY(data.tasks[0].log[0].at.isValid());
        QCOMPARE(data.tasks[0].log[1].by, QString("you"));

        // Other changes leave both alone, and a move to the trash and back too.
        QVERIFY(store.edit(id, "Fix the build today", {}, "", &error));
        QVERIFY(store.remove(id, &error));
        QVERIFY(store.restore(nullptr, &error));
        QVERIFY(store.read(&data, &error));
        QCOMPARE(data.tasks[0].log.size(), 2);
        QVERIFY(!data.tasks[0].instruction.isEmpty());

        // The agent is told the title, the instruction and how to report.
        const QString prompt = Agents::prompt(data.tasks[0]);
        QVERIFY(prompt.startsWith("Fix the build today\n\nRun the tests.\nFix what fails."));
        QVERIFY(prompt.contains(QString("makase log %1 --by claude -- ").arg(id)));

        QVERIFY(store.setInstruction(id, "", &error));
        QVERIFY(!QJsonDocument::fromJson(read(store.path())).object().value("tasks").toArray()[0].toObject().contains("instruction"));
    }

    void theLogKeepsItsNewestLines()
    {
        QTemporaryDir dir;
        QJsonArray log;
        for (int i = 0; i < Store::MaxLog; ++i)
            log.append(QJsonObject{{"at", "2026-12-01T10:00:00Z"}, {"by", "claude"}, {"text", QString("Line %1").arg(i)}});
        write(dir.filePath("tasks.json"), QJsonDocument(QJsonObject{{"tasks", QJsonArray{QJsonObject{
            {"id", "a"}, {"title", "Long work"}, {"log", log}}}}}).toJson());
        Store store(dir.filePath("tasks.json"));
        QString error;
        QVERIFY(store.appendLog("a", "claude", "The last one", &error));
        Store::Data data;
        QVERIFY(store.read(&data, &error));
        QCOMPARE(data.tasks[0].log.size(), int(Store::MaxLog));
        QCOMPARE(data.tasks[0].log.first().text, QString("Line 1"));
        QCOMPARE(data.tasks[0].log.last().text, QString("The last one"));
    }

    void settingsAreKeptInTheFile()
    {
        QTemporaryDir dir;
        write(dir.filePath("tasks.json"), R"({"tasks": [], "settings": {"later": true}})");
        Store store(dir.filePath("tasks.json"));
        QString error;
        QVERIFY(store.setParent("/srv/projects", true, &error));
        QVERIFY(store.setParent("/srv/projects/", true, &error));
        QVERIFY(store.setParent("/srv/clients", true, &error));
        QVERIFY(store.setFolder("/opt/tool", true, &error));
        QVERIFY(!store.setFolder("tool", true, &error));
        QVERIFY(store.setZoom(1.26, &error));

        Store::Data data;
        QVERIFY(store.read(&data, &error));
        QCOMPARE(data.parents, QStringList({"/srv/projects", "/srv/clients"}));
        QCOMPARE(data.folders, QStringList({"/opt/tool"}));
        QCOMPARE(data.zoom, 1.3);
        QVERIFY(QJsonDocument::fromJson(read(store.path())).object().value("settings").toObject().value("later").toBool());

        QVERIFY(store.setParent("/srv/projects", false, &error));
        QVERIFY(store.setZoom(9, &error));
        QVERIFY(store.read(&data, &error));
        QCOMPARE(data.parents, QStringList({"/srv/clients"}));
        QCOMPARE(data.zoom, Store::MaxZoom);
        // A file from before the settings reads as the usual size.
        QCOMPARE(Store::cleanZoom(0), 1.0);
    }

    void remotesAreShownWithoutALogin()
    {
        QCOMPARE(Projects::shortRemote("https://github.com/acme/site.git"), QString("github.com/acme/site"));
        QCOMPARE(Projects::shortRemote("git@github.com:acme/site.git"), QString("github.com/acme/site"));
        QCOMPARE(Projects::shortRemote("https://someone:secret-token@github.com/acme/site"), QString("github.com/acme/site"));
        QCOMPARE(Projects::shortRemote("ssh://git@example.org:2222/acme/site.git"), QString("example.org:2222/acme/site"));
        QCOMPARE(Projects::shortRemote("/srv/git/site.git"), QString("/srv/git/site.git"));
        QCOMPARE(Projects::shortRemote(""), QString());
    }

    void projectsAreTheFoldersInsideAParent()
    {
        QTemporaryDir dir;
        QDir root(dir.path());
        QVERIFY(root.mkpath("work/site/.git"));
        QVERIFY(root.mkpath("work/notes"));
        QVERIFY(root.mkpath("work/.hidden"));
        QVERIFY(root.mkpath("alone/.git"));
        write(dir.filePath("work/site/.git/config"),
              "[core]\n\tbare = false\n[remote \"backup\"]\n\turl = /srv/backup/site.git\n"
              "[remote \"origin\"]\n\turl = git@github.com:acme/site.git\n\tfetch = +refs/heads/*:refs/remotes/origin/*\n");
        write(dir.filePath("work/readme.txt"), "not a folder");

        const QList<Project> projects = Projects::list({dir.filePath("work"), dir.filePath("gone")},
                                                       {dir.filePath("alone"), dir.filePath("work/site")});
        QCOMPARE(projects.size(), 3);
        QCOMPARE(projects[0].name, QString("notes"));
        QVERIFY(!projects[0].git);
        QVERIFY(projects[0].remote.isEmpty());
        QCOMPARE(projects[1].name, QString("site"));
        QCOMPARE(projects[1].parent, dir.filePath("work"));
        QVERIFY(projects[1].git);
        QCOMPARE(projects[1].remote, QString("github.com/acme/site"));
        QCOMPARE(projects[2].name, QString("alone"));
        QVERIFY(projects[2].parent.isEmpty());
        QVERIFY(projects[2].git);
        QVERIFY(projects[2].remote.isEmpty());
    }

    // gh is replaced by a script that writes down what it was asked and
    // sets the remote, so nothing leaves this machine.
    void aRemoteIsMadeWithGh()
    {
        if (QStandardPaths::findExecutable("git").isEmpty())
            QSKIP("git is not installed");
        QTemporaryDir dir;
        QDir root(dir.path());
        QVERIFY(root.mkpath("bin"));
        QVERIFY(root.mkpath("work/site"));
        write(dir.filePath("bin/gh"),
              "#!/bin/sh\nprintf '%s\\n' \"$@\" > \"$(dirname \"$0\")/asked\"\n"
              "git -C \"$6\" remote add origin \"https://github.com/acme/$3.git\"\n");
        QFile::setPermissions(dir.filePath("bin/gh"), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        const QByteArray path = qgetenv("PATH");
        qputenv("PATH", dir.filePath("bin").toLocal8Bit() + ":" + path);
        // Outside any repository, whatever folder the tests run in.
        qputenv("GIT_CEILING_DIRECTORIES", dir.path().toLocal8Bit());

        QString remote, error;
        const bool made = Projects::createRemote(dir.filePath("work/site"), &remote, &error);
        const bool again = Projects::createRemote(dir.filePath("work/site"), &remote, &error);
        qputenv("PATH", path);
        qunsetenv("GIT_CEILING_DIRECTORIES");

        QVERIFY2(made, qPrintable(error));
        QCOMPARE(remote, QString("github.com/acme/site"));
        QVERIFY(QFileInfo(dir.filePath("work/site/.git")).isDir());
        // Private, named after the folder, and nothing to push yet.
        QCOMPARE(QString::fromUtf8(read(dir.filePath("bin/asked"))).split('\n', Qt::SkipEmptyParts),
                 QStringList({"repo", "create", "site", "--private", "--source", dir.filePath("work/site"), "--remote", "origin"}));
        QVERIFY(!again);
        QVERIFY(error.contains("already has a remote"));
    }

    void agentsHaveNames()
    {
        QCOMPARE(Agents::name("claude"), QString("Claude Code"));
        QCOMPARE(Agents::name("unheard-of"), QString("unheard-of"));
        QString error;
        QVERIFY(!Agents::start("", "", "Call", &error));
        QVERIFY(!Agents::start("claude", "/no/such/folder", "Call", &error));
    }

    void backendOffersProjectsAndKeepsTheZoom()
    {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("work/site"));
        Backend backend(dir.filePath("tasks.json"));
        backend.addParent("file://" + dir.filePath("work"));
        QCOMPARE(backend.parents(), QStringList({dir.filePath("work")}));
        QCOMPARE(backend.projects().size(), 1);
        QCOMPARE(backend.projects()[0].toMap().value("name").toString(), QString("site"));

        const QString id = backend.add("Fix the build", "", "", dir.filePath("work/site"), "claude");
        QCOMPARE(backend.tasks()[0].toMap().value("folderName").toString(), QString("site"));
        QCOMPARE(backend.tasks()[0].toMap().value("agentName").toString(), QString("Claude Code"));
        backend.assign(id, "", "");
        QVERIFY(backend.tasks()[0].toMap().value("agent").toString().isEmpty());

        QCOMPARE(backend.addFolder(dir.path() + "/"), dir.path());
        QCOMPARE(backend.projects().size(), 2);
        backend.removeFolder(dir.path());
        backend.removeParent(dir.filePath("work"));
        QVERIFY(backend.projects().isEmpty());

        backend.zoomBy(2);
        QCOMPARE(backend.zoom(), 1.2);
        QCOMPARE(Backend(dir.filePath("tasks.json")).zoom(), 1.2);
        backend.resetZoom();
        QCOMPARE(backend.zoom(), 1.0);
    }

    void sortedByDateThenDone()
    {
        auto task = [](const QString &id, const QDate &due, bool done, int minute) {
            Task t;
            t.id = id;
            t.title = id;
            t.due = due;
            t.done = done;
            t.created = QDateTime(QDate(2026, 12, 1), QTime(10, minute), QTimeZone::UTC);
            if (done)
                t.completed = QDateTime(QDate(2026, 12, 2), QTime(10, minute), QTimeZone::UTC);
            return t;
        };
        const QList<Task> sorted = Store::sorted({task("someday", {}, false, 0), task("done1", {}, true, 1),
                                                  task("later", QDate(2026, 12, 20), false, 2), task("done2", {}, true, 3),
                                                  task("late", QDate(2026, 11, 30), false, 4)});
        QStringList ids;
        for (const Task &t : sorted)
            ids << t.id;
        QCOMPARE(ids, QStringList({"late", "later", "someday", "done2", "done1"}));

        const QDate today(2026, 12, 4);
        QCOMPARE(Store::bucket(sorted[0], today), QString("overdue"));
        QCOMPARE(Store::bucket(sorted[1], today), QString("upcoming"));
        QCOMPARE(Store::bucket(sorted[2], today), QString("someday"));
        QCOMPARE(Store::bucket(task("now", today, false, 0), today), QString("today"));
    }

    void backendShowsTheListAndFollowsTheFile()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("tasks.json"));
        backend.setToday(QDate(2026, 12, 4));
        QVERIFY(backend.tasks().isEmpty());

        const QString id = backend.add("Call", "2026-12-03", "");
        QVERIFY(!id.isEmpty());
        QCOMPARE(backend.tasks().size(), 1);
        QCOMPARE(backend.tasks()[0].toMap().value("bucket").toString(), QString("overdue"));
        QCOMPARE(backend.tasks()[0].toMap().value("due").toString(), QString("2026-12-03"));

        // Another program (the bar panel, a command) adds a task.
        Store other(dir.filePath("tasks.json"));
        QString otherId, error;
        QVERIFY(other.add("From the panel", {}, "", &otherId, &error));
        QTRY_COMPARE(backend.tasks().size(), 2);

        backend.remove(id);
        QCOMPARE(backend.tasks().size(), 1);
        QVERIFY(backend.canRestore());
        backend.restore();
        QCOMPARE(backend.tasks().size(), 2);
        QVERIFY(!backend.canRestore());

        backend.setDone(id, true);
        QCOMPARE(backend.tasks()[1].toMap().value("bucket").toString(), QString("done"));
    }

    void backendReportsABrokenFile()
    {
        QTemporaryDir dir;
        write(dir.filePath("tasks.json"), "{{");
        Backend backend(dir.filePath("tasks.json"));
        QVERIFY(!backend.problem().isEmpty());
        QVERIFY(backend.add("Call", "", "").isEmpty());
        QCOMPARE(read(dir.filePath("tasks.json")), QByteArray("{{"));
    }

    // The window loads with every binding resolved.
    void theWindowLoads()
    {
        QTemporaryDir dir;
        Translator translator(dir.filePath("language"));
        Theme theme(dir.path());
        Backend backend(dir.filePath("tasks.json"));
        backend.setToday(QDate(2026, 12, 4));
        QVERIFY(QDir(dir.path()).mkpath("work/website"));
        backend.add("Call", "2026-12-03", "weekly", dir.filePath("work/website"), "claude");
        backend.addParent(dir.filePath("work"));

        QStringList warnings;
        QQmlApplicationEngine engine;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &list) {
            for (const auto &warning : list)
                warnings << warning.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        QCoreApplication::processEvents();
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join("\n")));

        // Each thing that opens over the list, and a larger size. With
        // MAKASE_SHOTS set to a folder, a picture of each is saved there.
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        QVERIFY(window);
        const QString shots = qEnvironmentVariable("MAKASE_SHOTS");
        auto look = [&](const QString &name) {
            QTest::qWait(50);
            if (!shots.isEmpty())
                window->grabWindow().save(shots + "/" + name + ".png");
        };
        look("list");
        // The page of a task, with an instruction and a log to show.
        const QString first = backend.tasks()[0].toMap().value("id").toString();
        backend.setInstruction(first, "Ask for the opening hours.\nWrite them into the notes.");
        backend.addNote(first, "The line was busy");
        QMetaObject::invokeMethod(window, "openDetail", Q_ARG(QVariant, backend.tasks()[0]));
        QCOMPARE(window->property("detailId").toString(), first);
        look("task");
        // A change on the page is saved as it is made.
        QMetaObject::invokeMethod(window, "saveDetail", Q_ARG(QVariant, "2026-12-09"), Q_ARG(QVariant, "monthly"));
        QCOMPARE(backend.tasks()[0].toMap().value("due").toString(), QString("2026-12-09"));
        QCOMPARE(backend.tasks()[0].toMap().value("repeat").toString(), QString("monthly"));
        QCOMPARE(backend.tasks()[0].toMap().value("instruction").toString(),
                 QString("Ask for the opening hours.\nWrite them into the notes."));
        QMetaObject::invokeMethod(window, "openPicker", Q_ARG(QVariant, "folder"), Q_ARG(QVariant, QVariant()));
        QCOMPARE(window->property("pickerEntries").toList().size(), 3);
        look("folders");
        QMetaObject::invokeMethod(window, "openPicker", Q_ARG(QVariant, "agent"), Q_ARG(QVariant, QVariant()));
        look("agents");
        QMetaObject::invokeMethod(window, "closePicker");

        // A pick from the list of a task in the list is saved to that task.
        const QString other = backend.add("Tidy up", "", "");
        QVariantMap added;
        for (const QVariant &entry : backend.tasks())
            if (entry.toMap().value("id").toString() == other)
                added = entry.toMap();
        QMetaObject::invokeMethod(window, "openPicker", Q_ARG(QVariant, "agent"), Q_ARG(QVariant, added));
        QVariantMap codex{{"value", "codex"}, {"label", "Codex"}, {"detail", "codex"}};
        QMetaObject::invokeMethod(window, "pick", Q_ARG(QVariant, codex));
        QMetaObject::invokeMethod(window, "openPicker", Q_ARG(QVariant, "folder"), Q_ARG(QVariant, added));
        look("task-folders");
        QVariantMap site{{"value", dir.filePath("work/website")}, {"label", "website"}, {"detail", ""}};
        QMetaObject::invokeMethod(window, "pick", Q_ARG(QVariant, site));
        for (const QVariant &entry : backend.tasks()) {
            if (entry.toMap().value("id").toString() != other)
                continue;
            QCOMPARE(entry.toMap().value("agent").toString(), QString("codex"));
            QCOMPARE(entry.toMap().value("folderName").toString(), QString("website"));
        }
        QCOMPARE(window->property("picker").toString(), QString());
        window->setProperty("selectedId", other);
        look("row");

        QMetaObject::invokeMethod(window, "closeDetail");
        QCOMPARE(window->property("detailId").toString(), QString());
        window->setProperty("settingsVisible", true);
        look("settings");
        window->setProperty("settingsVisible", false);
        backend.zoomBy(4);
        look("larger");
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join("\n")));
    }

    void themeFallsBack()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QString("black"));
        QCOMPARE(theme.fontSize(), 12);
    }

    void textIsTheSizeOfTheSystems()
    {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        write(dir.filePath("theme/shell.toml"), "[bar]\nbase-size = 40\n\n[font]  # sizes\nfamily = \"monospace\"\nbase-size = 14\n");
        QCOMPARE(Theme::readBaseSize(dir.filePath("theme/shell.toml")), 14);
        QCOMPARE(Theme::readBaseSize(dir.filePath("none.toml")), 0);
        QCOMPARE(Theme(dir.path()).fontSize(), 14);
        // The user's own setting wins over the theme's.
        write(dir.filePath("shell.toml"), "[font]\nbase-size = 11 # as the terminal\n");
        QCOMPARE(Theme(dir.path()).fontSize(), 11);

        // The zoom of version 0.2 is not taken for the new one.
        write(dir.filePath("tasks.json"), R"({"tasks": [], "settings": {"zoom": 0.7}})");
        Store store(dir.filePath("tasks.json"));
        Store::Data data;
        QString error;
        QVERIFY(store.read(&data, &error));
        QCOMPARE(data.zoom, 1.0);
    }

    void translatorPicksPluralForms()
    {
        QTemporaryDir dir;
        write(dir.filePath("language"), "ru\n");
        Translator translator(dir.filePath("language"));
        QCOMPARE(translator.language(), QString("ru"));
        QCOMPARE(translator.translate("Main", "%n to do", nullptr, 1), QString("%n дело"));
        QCOMPARE(translator.translate("Main", "%n to do", nullptr, 3), QString("%n дела"));
        QCOMPARE(translator.translate("Main", "%n to do", nullptr, 5), QString("%n дел"));
        QCOMPARE(translator.translate("Main", "Today"), QString("Сегодня"));
    }

private:
    static void write(const QString &path, const QByteArray &contents)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }

    static QByteArray read(const QString &path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }
};

QTEST_MAIN(MakaseTests)
#include "makase_tests.moc"
