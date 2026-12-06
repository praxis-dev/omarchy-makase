#include "agents.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

QList<Agent> Agents::known() {
    // The list of omarchy-default-agent, in its order.
    return {
        {"claude", "Claude Code"}, {"codex", "Codex"}, {"opencode", "OpenCode"}, {"pi", "Pi"},
        {"omp", "Oh My Pi"}, {"ori", "Ori"}, {"grok", "Grok"}, {"openclaw", "OpenClaw"},
        {"agy", "Antigravity"}, {"hermes", "Hermes"}, {"copilot", "GitHub Copilot"}, {"crush", "Crush"},
        {"cursor-agent", "Cursor CLI"}, {"muse", "Muse Code"}, {"kimi", "Kimi"}, {"qwen", "Qwen Code"},
        {"dsh", "DeepSeek Harness"}, {"mcode", "MiniMax Code"}, {"freebuff", "Freebuff"}, {"kilo", "Kilo"},
        {"devin", "Devin CLI"}, {"amp", "Amp"},
    };
}

QList<Agent> Agents::installed() {
    QList<Agent> list;
    for (const Agent &agent : known())
        if (!QStandardPaths::findExecutable(agent.id).isEmpty())
            list.append(agent);
    return list;
}

QString Agents::name(const QString &id) {
    for (const Agent &agent : known())
        if (agent.id == id)
            return agent.name;
    return id;
}

QString Agents::defaultId() {
    QFile file(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/omarchy/defaults/agent");
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(file.readLine()).trimmed();
}

bool Agents::start(const QString &agent, const QString &folder, const QString &prompt, QString *error) {
    auto fail = [&](const QString &message) {
        if (error) *error = message;
        return false;
    };
    if (agent.isEmpty())
        return fail("The task has no agent");
    if (!folder.isEmpty() && !QFileInfo(folder).isDir())
        return fail(QString("%1 is not a folder").arg(folder));
    QString launcher = QStandardPaths::findExecutable("omarchy-agent");
    if (launcher.isEmpty())
        launcher = QStandardPaths::findExecutable("omarchy-agent", {"/usr/share/omarchy/bin"});
    if (launcher.isEmpty())
        return fail("Omarchy's agent launcher (omarchy-agent) was not found");

    // The prompt is the value of --prompt, one argument, so a title that
    // starts with a dash is still read as text.
    QStringList args{"--agent", agent};
    if (!prompt.isEmpty())
        args << "--prompt" << prompt;
    if (!QProcess::startDetached(launcher, args, folder.isEmpty() ? QDir::homePath() : folder))
        return fail(QString("Cannot run %1").arg(launcher));
    return true;
}

QString Agents::prompt(const Task &task) {
    QString text = task.title;
    if (!task.instruction.isEmpty())
        text += "\n\n" + task.instruction;
    // The agent reports into the log; marking the task done stays with the user.
    text += QString("\n\nThis is task %1 of the Makase to-do list. Write what you did, what you found and what "
                    "you need from me into its log, one short entry each time, with:\n"
                    "makase log %1 --by %2 -- \"<text>\"\n"
                    "Write a last entry when the task is finished. Do not mark the task done yourself.")
                .arg(task.id, task.agent);
    return text;
}

bool Agents::startTask(Store &store, const Task &task, QString *error) {
    if (!start(task.agent, task.folder, prompt(task), error))
        return false;
    const QString where = task.folder.isEmpty() ? QString() : QString(" in %1").arg(task.folder);
    // The agent is running whether or not the line could be written.
    store.appendLog(task.id, "makase", QString("Started %1%2").arg(name(task.agent), where), nullptr);
    return true;
}
