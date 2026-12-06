#pragma once

#include <QDate>
#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <functional>

// One line of a task's log: what was done, by whom and when.
struct LogEntry {
    QDateTime at;
    QString by;     // "you", "makase", or the id of an agent
    QString text;
};

// One item of the list. `raw` keeps whatever else the file held for it, so a
// field written by a later version survives a save by this one.
struct Task {
    QString id;
    QString title;
    QDate due;          // invalid: no due date
    QString repeat;     // "", "daily", "weekly", "monthly" or "yearly"
    QString folder;     // the project the task is about, a full path; "" for none
    QString agent;      // the Omarchy agent given the task, by id; "" for none
    QString instruction;  // what to do, in as many lines as it takes; the agent's prompt
    QList<LogEntry> log;  // oldest first
    bool done = false;
    QDateTime created;
    QDateTime completed;
    QJsonObject raw;

    QJsonObject toJson() const;
    static Task fromJson(const QJsonObject &object);
};

// The list on disk: one JSON file that the window, the commands and the bar
// panel all share. Every change reads the file, changes it and writes it back
// under a lock, so two of them changing it at once cannot lose an item.
class Store {
public:
    struct Data {
        QList<Task> tasks;
        // Deleted items, newest last, so a delete can be taken back.
        QList<Task> trash;
        // Settings. Parents: folders whose subfolders are projects. Folders:
        // projects added one by one. Zoom: the size of the window's contents,
        // as a share of the size the system's font gives them.
        QStringList parents;
        QStringList folders;
        double zoom = 1.0;
        QJsonObject raw;
    };

    explicit Store(const QString &path = {});

    QString path() const { return m_path; }
    static QString defaultPath();

    // A missing file is an empty list. A file that cannot be read as a list
    // is an error, and nothing is written over it.
    bool read(Data *data, QString *error) const;

    bool add(const QString &title, const QDate &due, const QString &repeat, QString *id, QString *error,
             const QString &folder = {}, const QString &agent = {});
    // Marking a repeating item done moves it to its next date instead.
    bool setDone(const QString &id, bool done, const QDate &today, QString *error);
    bool edit(const QString &id, const QString &title, const QDate &due, const QString &repeat, QString *error);
    // The project and the agent of a task; an empty one takes it away.
    bool assign(const QString &id, const QString &folder, const QString &agent, QString *error);
    bool setInstruction(const QString &id, const QString &instruction, QString *error);
    // Adds a line to the task's log; the oldest go when there are too many.
    bool appendLog(const QString &id, const QString &by, const QString &text, QString *error);
    // Adds a folder to the parents or to the single projects, or takes it out.
    bool setParent(const QString &folder, bool listed, QString *error);
    bool setFolder(const QString &folder, bool listed, QString *error);
    bool setZoom(double zoom, QString *error);
    bool remove(const QString &id, QString *error);
    // Puts the last deleted item back.
    bool restore(QString *id, QString *error);

    static bool validRepeat(const QString &repeat);
    static QString cleanTitle(const QString &title);
    // A full path with no trailing slash, or "" when the text is not one.
    static QString cleanFolder(const QString &folder);
    // Agent ids are short lowercase names, such as claude or cursor-agent.
    static bool validAgent(const QString &agent);
    static double cleanZoom(double zoom);
    // Text of several lines: line breaks and tabs stay, other control
    // characters go, and it is cut at the limit.
    static QString cleanText(const QString &text, int limit);
    // The first date after today that the period lands on, counted from due.
    static QDate nextDue(const QDate &due, const QString &repeat, const QDate &today);
    // Open items by date (dated ones first, the oldest date on top), then
    // the done ones, the latest done on top.
    static QList<Task> sorted(const QList<Task> &tasks);
    // "overdue", "today", "upcoming", "someday" or "done".
    static QString bucket(const Task &task, const QDate &today);

    static constexpr int MaxTitle = 200;
    static constexpr int MaxTrash = 20;
    static constexpr int MaxInstruction = 20000;
    static constexpr int MaxLogText = 4000;
    static constexpr int MaxLog = 500;
    static constexpr double MinZoom = 0.7;
    static constexpr double MaxZoom = 2.0;

private:
    bool change(const std::function<bool(Data &, QString *)> &apply, QString *error);
    bool write(const Data &data, QString *error) const;
    bool setListed(QStringList Data::*list, const QString &folder, bool listed, QString *error);

    QString m_path;
};
