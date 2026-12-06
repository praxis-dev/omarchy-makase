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
#include <cmath>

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

QJsonArray toArray(const QStringList &list) {
    QJsonArray array;
    for (const QString &entry : list)
        array.append(entry);
    return array;
}

QStringList folderList(const QJsonValue &value) {
    QStringList list;
    for (const auto &entry : value.toArray()) {
        const QString folder = Store::cleanFolder(entry.toString());
        if (!folder.isEmpty() && !list.contains(folder))
            list.append(folder);
    }
    return list;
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
    if (!folder.isEmpty()) object["folder"] = folder; else object.remove("folder");
    if (!agent.isEmpty()) object["agent"] = agent; else object.remove("agent");
    if (!instruction.isEmpty()) object["instruction"] = instruction; else object.remove("instruction");
    QJsonArray entries;
    for (const LogEntry &entry : log)
        entries.append(QJsonObject{{"at", stamp(entry.at)}, {"by", entry.by}, {"text", entry.text}});
    if (!entries.isEmpty()) object["log"] = entries; else object.remove("log");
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
    task.folder = Store::cleanFolder(object.value("folder").toString());
    const QString agent = object.value("agent").toString();
    task.agent = Store::validAgent(agent) ? agent : QString();
    task.instruction = Store::cleanText(object.value("instruction").toString(), Store::MaxInstruction);
    for (const auto &value : object.value("log").toArray()) {
        const QJsonObject entry = value.toObject();
        const QString text = Store::cleanText(entry.value("text").toString(), Store::MaxLogText);
        if (!text.isEmpty())
            task.log.append({fromStamp(entry.value("at")), Store::cleanTitle(entry.value("by").toString()).left(40), text});
    }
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

QString Store::cleanFolder(const QString &folder) {
    static const QRegularExpression control("[\\x00-\\x1f\\x7f]");
    if (!folder.startsWith('/') || folder.contains(control))
        return {};
    return QDir::cleanPath(folder);
}

QString Store::cleanText(const QString &text, int limit) {
    static const QRegularExpression control("[\\x00-\\x08\\x0b-\\x1f\\x7f]");
    return QString(text).replace("\r\n", "\n").replace(control, " ").trimmed().left(limit);
}

bool Store::validAgent(const QString &agent) {
    static const QRegularExpression id("^[a-z0-9][a-z0-9-]{0,31}$");
    return agent.isEmpty() || id.match(agent).hasMatch();
}

double Store::cleanZoom(double zoom) {
    if (!(zoom > 0))
        return 1.0;
    // In steps of a tenth, so stepping up and down lands on the same sizes.
    return std::clamp(std::round(zoom * 10) / 10, MinZoom, MaxZoom);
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
    const QJsonObject settings = data->raw.value("settings").toObject();
    data->parents = folderList(settings.value("parents"));
    data->folders = folderList(settings.value("folders"));
    // "scale" counts from the system's font size. The "zoom" of version
    // 0.2 counted from a fixed size; it is left in the file and not read.
    data->zoom = cleanZoom(settings.value("scale").toDouble(1.0));
    return true;
}

bool Store::write(const Data &data, QString *error) const {
    QJsonObject object = data.raw;
    object["version"] = 1;
    object["tasks"] = toArray(data.tasks);
    object["trash"] = toArray(data.trash);
    // Settings the code does not know are kept, like the fields of a task.
    QJsonObject settings = object.value("settings").toObject();
    settings["parents"] = toArray(data.parents);
    settings["folders"] = toArray(data.folders);
    settings["scale"] = data.zoom;
    object["settings"] = settings;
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

namespace {
// Sets *clean to the folder as it is kept; false when it is not a full path.
bool checkAssignment(const QString &folder, const QString &agent, QString *clean, QString *error) {
    *clean = Store::cleanFolder(folder);
    if (!folder.isEmpty() && clean->isEmpty()) {
        if (error) *error = QString("%1 is not a full path to a folder").arg(folder);
        return false;
    }
    if (!Store::validAgent(agent)) {
        if (error) *error = QString("%1 is not the id of an agent").arg(agent);
        return false;
    }
    return true;
}
}

bool Store::add(const QString &title, const QDate &due, const QString &repeat, QString *id, QString *error,
                const QString &folder, const QString &agent) {
    QString cleanedFolder;
    if (!checkAssignment(folder, agent, &cleanedFolder, error))
        return false;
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
        task.folder = cleanedFolder;
        task.agent = agent;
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

bool Store::assign(const QString &id, const QString &folder, const QString &agent, QString *error) {
    QString cleanedFolder;
    if (!checkAssignment(folder, agent, &cleanedFolder, error))
        return false;
    return change([&](Data &data, QString *problem) {
        const int index = indexOf(data.tasks, id);
        if (index < 0)
            return unknown(id, problem);
        data.tasks[index].folder = cleanedFolder;
        data.tasks[index].agent = agent;
        return true;
    }, error);
}

bool Store::setInstruction(const QString &id, const QString &instruction, QString *error) {
    return change([&](Data &data, QString *problem) {
        const int index = indexOf(data.tasks, id);
        if (index < 0)
            return unknown(id, problem);
        data.tasks[index].instruction = cleanText(instruction, MaxInstruction);
        return true;
    }, error);
}

bool Store::appendLog(const QString &id, const QString &by, const QString &text, QString *error) {
    const QString clean = cleanText(text, MaxLogText);
    if (clean.isEmpty()) {
        if (error) *error = "A log line needs text";
        return false;
    }
    return change([&](Data &data, QString *problem) {
        const int index = indexOf(data.tasks, id);
        if (index < 0)
            return unknown(id, problem);
        QList<LogEntry> &log = data.tasks[index].log;
        const QString who = cleanTitle(by).left(40);
        log.append({QDateTime::currentDateTimeUtc(), who.isEmpty() ? QString("you") : who, clean});
        while (log.size() > MaxLog)
            log.removeFirst();
        return true;
    }, error);
}

bool Store::setListed(QStringList Data::*list, const QString &folder, bool listed, QString *error) {
    const QString clean = cleanFolder(folder);
    if (clean.isEmpty()) {
        if (error) *error = QString("%1 is not a full path to a folder").arg(folder);
        return false;
    }
    return change([&](Data &data, QString *) {
        (data.*list).removeAll(clean);
        if (listed)
            (data.*list).append(clean);
        return true;
    }, error);
}

bool Store::setParent(const QString &folder, bool listed, QString *error) {
    return setListed(&Data::parents, folder, listed, error);
}

bool Store::setFolder(const QString &folder, bool listed, QString *error) {
    return setListed(&Data::folders, folder, listed, error);
}

bool Store::setZoom(double zoom, QString *error) {
    return change([&](Data &data, QString *) {
        data.zoom = cleanZoom(zoom);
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
