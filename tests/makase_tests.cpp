#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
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
        backend.add("Call", "2026-12-03", "weekly");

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
    }

    void themeFallsBack()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QString("black"));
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
