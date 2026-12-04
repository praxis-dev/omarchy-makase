#include "store.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>
#include <algorithm>

namespace {
const char *DateFormat = "yyyy-MM-dd";

QString stamp(const QDateTime &time) {
    return time.isValid() ? time.toUTC().toString(Qt::ISODate) : QString();
}

QDateTime fromStamp(const QJsonValue &value) {
    return QDateTime::fromString(value.toString(), Qt::ISODate);
}

QJsonArray toArray(const QList<Task> &tasks) {
    QJsonArray array;
    for (const Task &task : tasks)
        array.append(task.toJson());
    return array;
}

QList<Task> fromArray(const QJsonValue &value) {
    QList<Task> tasks;
    for (const auto &entry : value.toArray()) {
        const Task task = Task::fromJson(entry.toObject());
        if (!task.id.isEmpty() && !task.title.isEmpty())
            tasks.append(task);
    }
    return tasks;
}

int indexOf(const QList<Task> &tasks, const QString &id) {
    for (int i = 0; i < tasks.size(); ++i)
        if (tasks[i].id == id)
            return i;
    return -1;
}

bool unknown(const QString &id, QString *error) {
    if (error)
        *error = QString("No task with the id %1").arg(id);
    return false;
}
}

QJsonObject Task::toJson() const {
    QJsonObject object = raw;
    object["id"] = id;
    object["title"] = title;
    object["done"] = done;
    object["created"] = stamp(created);
    // Absent rather than empty, so the file reads plainly.
    if (due.isValid()) object["due"] = due.toString(DateFormat); else object.remove("due");
    if (!repeat.isEmpty()) object["repeat"] = repeat; else object.remove("repeat");
    if (completed.isValid()) object["completed"] = stamp(completed); else object.remove("completed");
    return object;
}

Task Task::fromJson(const QJsonObject &object) {
    Task task;
    task.raw = object;
    task.id = object.value("id").toString();
    task.title = Store::cleanTitle(object.value("title").toString());
    task.due = QDate::fromString(object.value("due").toString(), DateFormat);
    const QString repeat = object.value("repeat").toString();
    task.repeat = Store::validRepeat(repeat) ? repeat : QString();
    task.done = object.value("done").toBool();
    task.created = fromStamp(object.value("created"));
    task.completed = fromStamp(object.value("completed"));
    return task;
}

Store::Store(const QString &path) : m_path(path.isEmpty() ? defaultPath() : path) {}

QString Store::defaultPath() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/makase/tasks.json";
}

bool Store::validRepeat(const QString &repeat) {
    return repeat.isEmpty() || repeat == "daily" || repeat == "weekly" || repeat == "monthly" || repeat == "yearly";
}

// One line, no control characters, not longer than a line can show.
QString Store::cleanTitle(const QString &title) {
    static const QRegularExpression control("[\\x00-\\x1f\\x7f]");
    return QString(title).replace(control, " ").simplified().left(MaxTitle);
}

QDate Store::nextDue(const QDate &due, const QString &repeat, const QDate &today) {
    if (!validRepeat(repeat) || repeat.isEmpty())
        return due;
    const QDate start = due.isValid() ? due : today;
    // Counted from the first date each time, so the 31st of a month stays the
    // 31st after passing through a shorter month.
    for (int step = 1; step < 100000; ++step) {
        const QDate next = repeat == "daily" ? start.addDays(step)
                         : repeat == "weekly" ? start.addDays(7 * step)
                         : repeat == "monthly" ? start.addMonths(step)
                         : start.addYears(step);
        if (next > today)
            return next;
    }
    return today.addDays(1);
}

QList<Task> Store::sorted(const QList<Task> &tasks) {
    QList<Task> list = tasks;
    std::stable_sort(list.begin(), list.end(), [](const Task &a, const Task &b) {
        if (a.done != b.done)
            return !a.done;
        if (a.done)
            return a.completed > b.completed;
        if (a.due.isValid() != b.due.isValid())
            return a.due.isValid();
        if (a.due.isValid() && a.due != b.due)
            return a.due < b.due;
        return a.created < b.created;
    });
    return list;
}

QString Store::bucket(const Task &task, const QDate &today) {
    if (task.done) return "done";
    if (!task.due.isValid()) return "someday";
    if (task.due < today) return "overdue";
    return task.due == today ? "today" : "upcoming";
}

bool Store::read(Data *data, QString *error) const {
    *data = Data();
    QFile file(m_path);
    if (!file.exists())
        return true;
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = QString("Cannot read %1: %2").arg(m_path, file.errorString());
        return false;
    }
    QJsonParseError parse;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parse);
    if (parse.error != QJsonParseError::NoError || !document.isObject()
        || (document.object().contains("tasks") && !document.object().value("tasks").isArray())) {
        if (error) *error = QString("%1 is not a task list; it was left as it is").arg(m_path);
        return false;
    }
    data->raw = document.object();
    data->tasks = fromArray(data->raw.value("tasks"));
    data->trash = fromArray(data->raw.value("trash"));
    return true;
}

bool Store::write(const Data &data, QString *error) const {
    QJsonObject object = data.raw;
    object["version"] = 1;
    object["tasks"] = toArray(data.tasks);
    object["trash"] = toArray(data.trash);
    // Written beside the file and renamed over it, so a crash halfway leaves
    // the old list whole.
    QSaveFile file(m_path);
    if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(object).toJson()) < 0 || !file.commit()) {
        if (error) *error = QString("Cannot write %1: %2").arg(m_path, file.errorString());
        return false;
    }
    return true;
}

bool Store::change(const std::function<bool(Data &, QString *)> &apply, QString *error) {
    if (!QDir().mkpath(QFileInfo(m_path).absolutePath())) {
        if (error) *error = QString("Cannot make the folder for %1").arg(m_path);
        return false;
    }
    QLockFile lock(m_path + ".lock");
    lock.setStaleLockTime(10000);
    if (!lock.tryLock(5000)) {
        if (error) *error = QString("%1 is in use by another program").arg(m_path);
        return false;
    }
    Data data;
    return read(&data, error) && apply(data, error) && write(data, error);
}

bool Store::add(const QString &title, const QDate &due, const QString &repeat, QString *id, QString *error) {
    const QString clean = cleanTitle(title);
    if (clean.isEmpty()) {
        if (error) *error = "A task needs a title";
        return false;
    }
    if (!validRepeat(repeat)) {
        if (error) *error = QString("Unknown period %1: use daily, weekly, monthly or yearly").arg(repeat);
        return false;
    }
    return change([&](Data &data, QString *) {
        Task task;
        do {
            task.id = QUuid::createUuid().toString(QUuid::Id128).left(8);
        } while (indexOf(data.tasks, task.id) >= 0 || indexOf(data.trash, task.id) >= 0);
        task.title = clean;
        task.due = due;
        task.repeat = repeat;
        task.created = QDateTime::currentDateTimeUtc();
        data.tasks.append(task);
        if (id) *id = task.id;
        return true;
    }, error);
}

bool Store::setDone(const QString &id, bool done, const QDate &today, QString *error) {
    return change([&](Data &data, QString *problem) {
        const int index = indexOf(data.tasks, id);
        if (index < 0)
            return unknown(id, problem);
        Task &task = data.tasks[index];
        if (done && !task.repeat.isEmpty()) {
            task.due = nextDue(task.due, task.repeat, today);
            task.raw["lastDone"] = today.toString(DateFormat);
            return true;
        }
        task.done = done;
        task.completed = done ? QDateTime::currentDateTimeUtc() : QDateTime();
        return true;
    }, error);
}

bool Store::edit(const QString &id, const QString &title, const QDate &due, const QString &repeat, QString *error) {
    const QString clean = cleanTitle(title);
    if (clean.isEmpty()) {
        if (error) *error = "A task needs a title";
        return false;
    }
    if (!validRepeat(repeat)) {
        if (error) *error = QString("Unknown period %1: use daily, weekly, monthly or yearly").arg(repeat);
        return false;
    }
    return change([&](Data &data, QString *problem) {
        const int index = indexOf(data.tasks, id);
        if (index < 0)
            return unknown(id, problem);
        data.tasks[index].title = clean;
        data.tasks[index].due = due;
        data.tasks[index].repeat = repeat;
        return true;
    }, error);
}

bool Store::remove(const QString &id, QString *error) {
    return change([&](Data &data, QString *problem) {
        const int index = indexOf(data.tasks, id);
        if (index < 0)
            return unknown(id, problem);
        data.trash.append(data.tasks.takeAt(index));
        while (data.trash.size() > MaxTrash)
            data.trash.removeFirst();
        return true;
    }, error);
}

bool Store::restore(QString *id, QString *error) {
    return change([&](Data &data, QString *problem) {
        if (data.trash.isEmpty()) {
            if (problem) *problem = "Nothing was deleted";
            return false;
        }
        const Task task = data.trash.takeLast();
        data.tasks.append(task);
        if (id) *id = task.id;
        return true;
    }, error);
}
