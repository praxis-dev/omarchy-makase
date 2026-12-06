#include "backend.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QUrl>
#include <QVariantMap>

#include "agents.h"
#include "projects.h"

namespace {
QDate fromKey(const QString &key) {
    return QDate::fromString(key, "yyyy-MM-dd");
}

QString toPath(const QString &folder) {
    return folder.startsWith("file:") ? QUrl(folder).toLocalFile() : folder;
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

    for (const Agent &agent : Agents::installed())
        m_agents.append(QVariantMap{{"id", agent.id}, {"name", agent.name}});

    m_remote.setProcessChannelMode(QProcess::MergedChannels);
    connect(&m_remote, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        const QString said = QString::fromUtf8(m_remote.readAll()).trimmed();
        m_creating.clear();
        m_notice = status == QProcess::NormalExit && code == 0 ? QString() : said;
        reload();
    });
    connect(&m_remote, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        m_creating.clear();
        m_notice = m_remote.errorString();
        emit changed();
    });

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
        map["folder"] = task.folder;
        map["folderName"] = QFileInfo(task.folder).fileName();
        map["agent"] = task.agent;
        map["agentName"] = task.agent.isEmpty() ? QString() : Agents::name(task.agent);
        map["instruction"] = task.instruction;
        QVariantList log;
        for (auto entry = task.log.crbegin(); entry != task.log.crend(); ++entry)
            log.append(QVariantMap{{"at", entry->at.toLocalTime()}, {"by", entry->by}, {"text", entry->text}});
        map["log"] = log;
        tasks.append(map);
    }
    m_tasks = tasks;
    QVariantList projects;
    for (const Project &project : Projects::list(data.parents, data.folders))
        projects.append(QVariantMap{{"path", project.path}, {"name", project.name}, {"parent", project.parent},
                                    {"git", project.git}, {"remote", project.remote}});
    m_projects = projects;
    m_parents = data.parents;
    m_zoom = data.zoom;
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

QString Backend::add(const QString &title, const QString &due, const QString &repeat,
                     const QString &folder, const QString &agent) {
    QString id, error;
    finish(m_store.add(title, fromKey(due), repeat, &id, &error, folder, agent), error);
    return id;
}

void Backend::assign(const QString &id, const QString &folder, const QString &agent) {
    QString error;
    finish(m_store.assign(id, folder, agent, &error), error);
}

void Backend::setInstruction(const QString &id, const QString &instruction) {
    QString error;
    finish(m_store.setInstruction(id, instruction, &error), error);
}

void Backend::addNote(const QString &id, const QString &text) {
    QString error;
    finish(m_store.appendLog(id, "you", text, &error), error);
}

void Backend::addParent(const QString &folder) {
    QString error;
    finish(m_store.setParent(toPath(folder), true, &error), error);
}

void Backend::removeParent(const QString &folder) {
    QString error;
    finish(m_store.setParent(folder, false, &error), error);
}

QString Backend::addFolder(const QString &folder) {
    const QString path = Store::cleanFolder(toPath(folder));
    QString error;
    const bool ok = m_store.setFolder(toPath(folder), true, &error);
    finish(ok, error);
    return ok ? path : QString();
}

void Backend::removeFolder(const QString &folder) {
    QString error;
    finish(m_store.setFolder(folder, false, &error), error);
}

void Backend::rescan() {
    reload();
}

void Backend::createRemote(const QString &folder) {
    if (!m_creating.isEmpty() || m_remote.state() != QProcess::NotRunning)
        return;
    m_creating = folder;
    m_notice.clear();
    emit changed();
    // The folder is an argument after "--", never part of a command line.
    m_remote.start(QCoreApplication::applicationFilePath(), {"remote", "--", folder});
}

void Backend::start(const QString &id) {
    Store::Data data;
    QString error;
    m_notice.clear();
    if (m_store.read(&data, &error)) {
        for (const Task &task : data.tasks) {
            if (task.id != id)
                continue;
            if (!Agents::startTask(m_store, task, &error))
                m_notice = error;
            break;
        }
    }
    reload();
}

void Backend::zoomBy(int steps) {
    QString error;
    finish(m_store.setZoom(m_zoom + 0.1 * steps, &error), error);
}

void Backend::resetZoom() {
    QString error;
    finish(m_store.setZoom(1.0, &error), error);
}

QString Backend::shortPath(const QString &path) const {
    const QString home = QDir::homePath();
    if (path == home)
        return "~";
    return path.startsWith(home + "/") ? "~" + path.mid(home.size()) : path;
}

QString Backend::agentName(const QString &id) const {
    return id.isEmpty() ? QString() : Agents::name(id);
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
