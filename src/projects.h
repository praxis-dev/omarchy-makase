#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// A folder a task can be about.
struct Project {
    QString path;
    QString name;      // the folder's own name
    QString parent;    // the parent folder it was found in; "" when added by itself
    bool git = false;  // has a repository of its own
    QString remote;    // where it is pushed, without any login in the address; "" for none
};

// The projects on offer, and the remote of each. Reads folders and the
// repositories' own config files; only createRemote changes anything.
namespace Projects {
// Every folder directly inside a parent, then the folders added by
// themselves that are not among them.
QList<Project> list(const QStringList &parents, const QStringList &folders);
Project inspect(const QString &path, const QString &parent = {});

// "github.com/owner/name" from any way of writing a remote's address. A
// login or token written into the address is left out.
QString shortRemote(const QString &url);

// Makes a private GitHub repository named after the folder and sets it as
// the folder's origin, with the gh program. A folder that is not a
// repository becomes one first; what is committed already is pushed.
// Nothing is committed here.
bool createRemote(const QString &path, QString *remote, QString *error);
}
