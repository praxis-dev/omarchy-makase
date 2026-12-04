#pragma once

#include <QDate>
#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <functional>

// One item of the list. `raw` keeps whatever else the file held for it, so a
// field written by a later version survives a save by this one.
struct Task {
    QString id;
    QString title;
    QDate due;          // invalid: no due date
    QString repeat;     // "", "daily", "weekly", "monthly" or "yearly"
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
        QJsonObject raw;
    };

    explicit Store(const QString &path = {});

    QString path() const { return m_path; }
    static QString defaultPath();

    // A missing file is an empty list. A file that cannot be read as a list
    // is an error, and nothing is written over it.
    bool read(Data *data, QString *error) const;

    bool add(const QString &title, const QDate &due, const QString &repeat, QString *id, QString *error);
    // Marking a repeating item done moves it to its next date instead.
    bool setDone(const QString &id, bool done, const QDate &today, QString *error);
    bool edit(const QString &id, const QString &title, const QDate &due, const QString &repeat, QString *error);
    bool remove(const QString &id, QString *error);
    // Puts the last deleted item back.
    bool restore(QString *id, QString *error);

    static bool validRepeat(const QString &repeat);
    static QString cleanTitle(const QString &title);
    // The first date after today that the period lands on, counted from due.
    static QDate nextDue(const QDate &due, const QString &repeat, const QDate &today);
    // Open items by date (dated ones first, the oldest date on top), then
    // the done ones, the latest done on top.
    static QList<Task> sorted(const QList<Task> &tasks);
    // "overdue", "today", "upcoming", "someday" or "done".
    static QString bucket(const Task &task, const QDate &today);

    static constexpr int MaxTitle = 200;
    static constexpr int MaxTrash = 20;

private:
    bool change(const std::function<bool(Data &, QString *)> &apply, QString *error);
    bool write(const Data &data, QString *error) const;

    QString m_path;
};
