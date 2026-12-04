#pragma once

#include <QDate>
#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>
#include <QVariantList>

#include "store.h"

// The list as the window sees it: read from the shared file, and read again
// whenever the bar panel or a command changes that file.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList tasks READ tasks NOTIFY changed)
    Q_PROPERTY(QString today READ todayKey NOTIFY changed)
    Q_PROPERTY(bool canRestore READ canRestore NOTIFY changed)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)

public:
    explicit Backend(const QString &path = {}, QObject *parent = nullptr);

    // Open items first, by date; each a map of id, title, due (yyyy-MM-dd
    // or empty), repeat, done and bucket.
    QVariantList tasks() const { return m_tasks; }
    QString todayKey() const { return m_today.toString("yyyy-MM-dd"); }
    bool canRestore() const { return m_canRestore; }
    QString problem() const { return m_problem; }

    Q_INVOKABLE QString add(const QString &title, const QString &due, const QString &repeat);
    Q_INVOKABLE void setDone(const QString &id, bool done);
    Q_INVOKABLE void edit(const QString &id, const QString &title, const QString &due, const QString &repeat);
    Q_INVOKABLE void remove(const QString &id);
    Q_INVOKABLE void restore();
    Q_INVOKABLE void reload();

    // The date the tests pretend it is.
    void setToday(const QDate &today);

signals:
    void changed();

private:
    void finish(bool ok, const QString &error);
    void watch();

    Store m_store;
    QVariantList m_tasks;
    QDate m_today;
    bool m_fixedToday = false;
    bool m_canRestore = false;
    QString m_problem;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce, m_clock;
};
