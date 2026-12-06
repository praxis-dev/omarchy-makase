#include "projects.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

namespace {
// The address of origin in a repository's config file, or of its first
// remote when none is called origin.
QString remoteIn(const QString &configPath) {
    QFile file(configPath);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    static const QRegularExpression section("^\\[\\s*remote\\s+\"(.*)\"\\s*\\]$");
    static const QRegularExpression url("^url\\s*=\\s*(.+)$");
    QString first, name;
    bool inRemote = false;
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.startsWith('[')) {
            const auto match = section.match(line);
            inRemote = match.hasMatch();
            name = match.captured(1);
            continue;
        }
        const auto match = inRemote ? url.match(line) : QRegularExpressionMatch();
        if (!match.hasMatch())
            continue;
        if (name == "origin")
            return match.captured(1);
        if (first.isEmpty())
            first = match.captured(1);
    }
    return first;
}

// Runs a program and waits for it. False when it could not run or failed;
// *output then holds what it said.
bool run(const QString &program, const QStringList &args, QString *output, int seconds = 120) {
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(program, args);
    if (!process.waitForStarted(5000)) {
        if (output) *output = QString("Cannot run %1").arg(program);
        return false;
    }
    process.closeWriteChannel();
    const bool finished = process.waitForFinished(seconds * 1000);
    if (!finished)
        process.kill();
    if (output) *output = QString::fromUtf8(process.readAll()).trimmed();
    return finished && process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}
}

QString Projects::shortRemote(const QString &url) {
    QString text = url.trimmed();
    if (text.isEmpty())
        return {};
    // A path on this machine is shown as it is.
    if (text.startsWith('/') || text.startsWith('.'))
        return text;
    static const QRegularExpression scheme("^[a-zA-Z][a-zA-Z0-9+.-]*://");
    const bool hasScheme = text.contains(scheme);
    text.remove(scheme);
    // user@ or user:token@ before the host.
    const int slash = text.indexOf('/');
    const int at = text.lastIndexOf('@', slash < 0 ? -1 : slash);
    if (at >= 0)
        text = text.mid(at + 1);
    // git@host:owner/name has a colon where a slash goes.
    if (!hasScheme) {
        const int colon = text.indexOf(':');
        if (colon > 0 && (text.indexOf('/') < 0 || colon < text.indexOf('/')))
            text[colon] = '/';
    }
    if (text.endsWith(".git"))
        text.chop(4);
    while (text.endsWith('/'))
        text.chop(1);
    return text;
}

Project Projects::inspect(const QString &path, const QString &parent) {
    Project project;
    project.path = QDir::cleanPath(path);
    project.name = QFileInfo(project.path).fileName();
    project.parent = parent;
    const QFileInfo dotGit(project.path + "/.git");
    project.git = dotGit.exists();
    if (dotGit.isDir()) {
        project.remote = shortRemote(remoteIn(dotGit.filePath() + "/config"));
    } else if (dotGit.isFile()) {
        // A worktree or a submodule keeps its config elsewhere: ask git.
        QString url;
        if (run("git", {"-C", project.path, "config", "--get", "remote.origin.url"}, &url, 5))
            project.remote = shortRemote(url);
    }
    return project;
}

QList<Project> Projects::list(const QStringList &parents, const QStringList &folders) {
    QList<Project> projects;
    QStringList seen;
    for (const QString &parent : parents) {
        const QDir dir(parent);
        for (const QString &name : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase)) {
            const QString path = dir.filePath(name);
            if (seen.contains(path))
                continue;
            seen.append(path);
            projects.append(inspect(path, parent));
        }
    }
    for (const QString &folder : folders) {
        if (seen.contains(folder))
            continue;
        seen.append(folder);
        projects.append(inspect(folder));
    }
    return projects;
}

bool Projects::createRemote(const QString &folder, QString *remote, QString *error) {
    auto fail = [&](const QString &message) {
        if (error) *error = message;
        return false;
    };
    const QString path = QDir::cleanPath(folder);
    if (!QFileInfo(path).isDir())
        return fail(QString("%1 is not a folder").arg(path));
    const Project before = inspect(path);
    if (!before.remote.isEmpty())
        return fail(QString("%1 already has a remote: %2").arg(path, before.remote));
    if (QStandardPaths::findExecutable("git").isEmpty())
        return fail("The git program was not found");
    if (QStandardPaths::findExecutable("gh").isEmpty())
        return fail("The gh program (GitHub's command line) was not found; it makes the remote");

    QString output;
    if (!before.git) {
        // A folder inside another repository is that repository's business.
        if (run("git", {"-C", path, "rev-parse", "--show-toplevel"}, &output, 10))
            return fail(QString("%1 is part of the repository %2").arg(path, output));
        if (!run("git", {"-C", path, "init", "--quiet"}, &output, 30))
            return fail(QString("Cannot make %1 a repository: %2").arg(path, output));
    }
    QStringList args{"repo", "create", QFileInfo(path).fileName(), "--private", "--source", path, "--remote", "origin"};
    // Only what is committed can be pushed; a new repository has nothing yet.
    if (run("git", {"-C", path, "rev-parse", "--verify", "--quiet", "HEAD"}, nullptr, 10))
        args << "--push";
    if (!run("gh", args, &output, 300))
        return fail(output.isEmpty() ? QString("gh could not make the remote") : output);

    const Project after = inspect(path);
    if (after.remote.isEmpty())
        return fail(QString("gh finished, but %1 still has no remote").arg(path));
    if (remote) *remote = after.remote;
    return true;
}
