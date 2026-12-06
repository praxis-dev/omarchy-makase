#pragma once

#include <QDate>
#include <QFileSystemWatcher>
#include <QObject>
#include <QProcess>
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
    Q_PROPERTY(QVariantList projects READ projects NOTIFY changed)
    Q_PROPERTY(QStringList parents READ parents NOTIFY changed)
    Q_PROPERTY(QVariantList agents READ agents CONSTANT)
    Q_PROPERTY(double zoom READ zoom NOTIFY changed)
    Q_PROPERTY(QString creating READ creating NOTIFY changed)
    Q_PROPERTY(QString notice READ notice NOTIFY changed)

public:
    explicit Backend(const QString &path = {}, QObject *parent = nullptr);

    // Open items first, by date; each a map of id, title, due (yyyy-MM-dd
    // or empty), repeat, done, bucket, folder, folderName, agent,
    // agentName, instruction and log (the newest line first, each a map of
    // at, by and text).
    QVariantList tasks() const { return m_tasks; }
    QString todayKey() const { return m_today.toString("yyyy-MM-dd"); }
    bool canRestore() const { return m_canRestore; }
    QString problem() const { return m_problem; }
    // The folders a task can be given, each a map of path, name, parent
    // ("" when added by itself), git and remote.
    QVariantList projects() const { return m_projects; }
    QStringList parents() const { return m_parents; }
    // The agents installed here, each a map of id and name.
    QVariantList agents() const { return m_agents; }
    double zoom() const { return m_zoom; }
    // The folder a remote is being made for; "" when none is.
    QString creating() const { return m_creating; }
    // What the last remote or agent start came to, when it failed.
    QString notice() const { return m_notice; }

    Q_INVOKABLE QString add(const QString &title, const QString &due, const QString &repeat,
                            const QString &folder = {}, const QString &agent = {});
    Q_INVOKABLE void assign(const QString &id, const QString &folder, const QString &agent);
    Q_INVOKABLE void setInstruction(const QString &id, const QString &instruction);
    // A line in the task's log from the user.
    Q_INVOKABLE void addNote(const QString &id, const QString &text);
    // A folder comes as a path or as the file:// address a folder dialog
    // gives. addFolder returns the path as it is kept.
    Q_INVOKABLE void addParent(const QString &folder);
    Q_INVOKABLE void removeParent(const QString &folder);
    Q_INVOKABLE QString addFolder(const QString &folder);
    Q_INVOKABLE void removeFolder(const QString &folder);
    // Looks at the folders again: a project made since is then listed.
    Q_INVOKABLE void rescan();
    // Runs `makase remote` beside the window, which stays usable meanwhile.
    Q_INVOKABLE void createRemote(const QString &folder);
    // Opens the task's agent in the task's folder, with the title and the
    // instruction as its first message.
    Q_INVOKABLE void start(const QString &id);
    Q_INVOKABLE void zoomBy(int steps);
    Q_INVOKABLE void resetZoom();
    // A path with the home folder written as ~.
    Q_INVOKABLE QString shortPath(const QString &path) const;
    Q_INVOKABLE QString agentName(const QString &id) const;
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
    QVariantList m_projects, m_agents;
    QStringList m_parents;
    double m_zoom = 1.0;
    QString m_creating, m_notice;
    QProcess m_remote;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce, m_clock;
};
