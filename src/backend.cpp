#include "backend.h"

#include <QDir>
#include <QFileInfo>
#include <QVariantMap>

namespace {
QDate fromKey(const QString &key) {
    return QDate::fromString(key, "yyyy-MM-dd");
}
}

Backend::Backend(const QString &path, QObject *parent)
    : QObject(parent), m_store(path), m_today(QDate::currentDate()) {
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(60);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_debounce.start(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_debounce.start(); });
    connect(&m_debounce, &QTimer::timeout, this, &Backend::reload);

    // At midnight "today" becomes "overdue": look at the date once a minute.
    m_clock.setInterval(60000);
    connect(&m_clock, &QTimer::timeout, this, [this] {
        if (!m_fixedToday && QDate::currentDate() != m_today)
            reload();
    });
    m_clock.start();

    QDir().mkpath(QFileInfo(m_store.path()).absolutePath());
    reload();
}

void Backend::setToday(const QDate &today) {
    m_today = today;
    m_fixedToday = true;
    reload();
}

// A save replaces the file, which drops it from the watch; the folder stays
// watched, and the file is added again after every change.
void Backend::watch() {
    const QString folder = QFileInfo(m_store.path()).absolutePath();
    if (!m_watcher.directories().contains(folder) && QFileInfo::exists(folder))
        m_watcher.addPath(folder);
    if (!m_watcher.files().contains(m_store.path()) && QFileInfo::exists(m_store.path()))
        m_watcher.addPath(m_store.path());
}

void Backend::reload() {
    watch();
    if (!m_fixedToday)
        m_today = QDate::currentDate();

    Store::Data data;
    QString error;
    const bool ok = m_store.read(&data, &error);
    QVariantList tasks;
    for (const Task &task : Store::sorted(data.tasks)) {
        QVariantMap map;
        map["id"] = task.id;
        map["title"] = task.title;
        map["due"] = task.due.isValid() ? task.due.toString("yyyy-MM-dd") : QString();
        map["repeat"] = task.repeat;
        map["done"] = task.done;
        map["bucket"] = Store::bucket(task, m_today);
        tasks.append(map);
    }
    m_tasks = tasks;
    m_canRestore = !data.trash.isEmpty();
    m_problem = ok ? QString() : error;
    emit changed();
}

void Backend::finish(bool ok, const QString &error) {
    reload();
    if (!ok && m_problem.isEmpty()) {
        m_problem = error;
        emit changed();
    }
}

QString Backend::add(const QString &title, const QString &due, const QString &repeat) {
    QString id, error;
    finish(m_store.add(title, fromKey(due), repeat, &id, &error), error);
    return id;
}

void Backend::setDone(const QString &id, bool done) {
    QString error;
    finish(m_store.setDone(id, done, m_today, &error), error);
}

void Backend::edit(const QString &id, const QString &title, const QString &due, const QString &repeat) {
    QString error;
    finish(m_store.edit(id, title, fromKey(due), repeat, &error), error);
}

void Backend::remove(const QString &id) {
    QString error;
    finish(m_store.remove(id, &error), error);
}

void Backend::restore() {
    QString error;
    finish(m_store.restore(nullptr, &error), error);
}
