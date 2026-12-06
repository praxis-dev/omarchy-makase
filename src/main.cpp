// makase: a to-do list. With no arguments it opens the window; with a
// command it changes or prints the list and needs no display, which is how
// the bar panel and agents use it.

#include <QCoreApplication>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QTextStream>
#include <QUrl>

#include <QDir>
#include <QFileInfo>

#include "agents.h"
#include "backend.h"
#include "projects.h"
#include "store.h"
#include "theme.h"
#include "translator.h"

namespace {
const char *Version = "0.3.0";

const char *Usage =
    "makase                     open the window\n"
    "makase list                print the list\n"
    "makase add <title> [--due <date>] [--repeat <period>] [--folder <folder>] [--agent <agent>]\n"
    "                   [--instruction <text>]\n"
    "makase edit <id> [--title <title>] [--due <date>] [--repeat <period>] [--folder <folder>] [--agent <agent>]\n"
    "                 [--instruction <text>]\n"
    "makase done <id>           mark done (a repeating task moves to its next date)\n"
    "makase undone <id>         mark not done\n"
    "makase delete <id>         delete\n"
    "makase restore             put the last deleted task back\n"
    "makase show <id>           print one task with its instruction and its log\n"
    "makase log <id> [--by <who>] <text>    add a line to the task's log; with no text, print the log\n"
    "makase start <id>          open the task's agent in the task's folder, with the title and the\n"
    "                           instruction as its first message\n"
    "makase projects            print the folders a task can be given, with their remotes\n"
    "makase parents [add|remove <folder>]   folders whose subfolders are projects\n"
    "makase folders [add|remove <folder>]   projects added one by one\n"
    "makase remote <folder>     make a private GitHub repository for a folder with no remote (needs gh)\n"
    "makase agents              print the agents installed here\n"
    "\n"
    "<date> is YYYY-MM-DD, today, tomorrow or none.\n"
    "<period> is daily, weekly, monthly, yearly or none.\n"
    "<folder> is a path, or none. <agent> is an id from makase agents, or none.\n"
    "Every command takes --json. Errors go to stderr with exit code 1.\n";

int fail(const QString &message) {
    QTextStream(stderr) << "makase: " << message << "\n";
    return 1;
}

// Sets *date; "none" gives an invalid date, which means no due date.
bool parseDate(const QString &text, QDate *date) {
    const QDate today = QDate::currentDate();
    if (text == "none" || text.isEmpty()) *date = QDate();
    else if (text == "today") *date = today;
    else if (text == "tomorrow") *date = today.addDays(1);
    else {
        *date = QDate::fromString(text, "yyyy-MM-dd");
        return date->isValid();
    }
    return true;
}

// The full path of a folder given on the command line; "" when it is not one.
QString folderPath(const QString &text) {
    const QFileInfo info(QDir::current(), text);
    return info.isDir() ? QDir::cleanPath(info.absoluteFilePath()) : QString();
}

int command(QStringList args) {
    const bool json = args.removeAll("--json") > 0;
    const QString name = args.takeFirst();

    // Options with a value, taken out of the arguments; what is left is the
    // title or the id.
    QString title, dueText, repeat, folder, agent, instruction, by = "you";
    bool hasTitle = false, hasDue = false, hasRepeat = false, hasFolder = false, hasAgent = false, hasInstruction = false;
    QStringList rest;
    for (int i = 0; i < args.size(); ++i) {
        const QString &arg = args[i];
        // "--" ends the options: what follows is text, even with a dash.
        if (arg == "--") {
            rest.append(args.mid(i + 1));
            break;
        }
        if (arg == "--title" || arg == "--due" || arg == "--repeat" || arg == "--folder" || arg == "--agent"
            || arg == "--instruction" || arg == "--by") {
            if (i + 1 >= args.size())
                return fail(QString("%1 needs a value").arg(arg));
            const QString value = args[++i];
            if (arg == "--title") { title = value; hasTitle = true; }
            else if (arg == "--due") { dueText = value; hasDue = true; }
            else if (arg == "--folder") { folder = value == "none" ? QString() : value; hasFolder = true; }
            else if (arg == "--instruction") { instruction = value; hasInstruction = true; }
            else if (arg == "--by") { by = value; }
            else if (arg == "--agent") { agent = value == "none" ? QString() : value; hasAgent = true; }
            else { repeat = value == "none" ? QString() : value; hasRepeat = true; }
        } else if (arg.startsWith("--")) {
            return fail(QString("Unknown option %1").arg(arg));
        } else {
            rest.append(arg);
        }
    }
    QDate due;
    if (hasDue && !parseDate(dueText, &due))
        return fail(QString("%1 is not a date: use YYYY-MM-DD, today, tomorrow or none").arg(dueText));

    if (hasFolder && !folder.isEmpty()) {
        const QString path = folderPath(folder);
        if (path.isEmpty())
            return fail(QString("%1 is not a folder").arg(folder));
        folder = path;
    }
    if (hasAgent && !agent.isEmpty()) {
        bool found = false;
        for (const Agent &entry : Agents::known())
            found = found || entry.id == agent;
        if (!found)
            return fail(QString("%1 is not an agent Omarchy knows; makase agents lists those installed").arg(agent));
    }

    Store store;
    QString error, id = rest.value(0);
    QTextStream out(stdout);
    auto answer = [&](bool ok) {
        if (!ok)
            return fail(error);
        if (json)
            out << QJsonDocument(QJsonObject{{"ok", true}, {"id", id}}).toJson(QJsonDocument::Compact) << "\n";
        return 0;
    };

    if (name == "list") {
        Store::Data data;
        if (!store.read(&data, &error))
            return fail(error);
        const QDate today = QDate::currentDate();
        QJsonArray array;
        for (const Task &task : Store::sorted(data.tasks)) {
            const QString bucket = Store::bucket(task, today);
            if (json) {
                QJsonObject object = task.toJson();
                object["bucket"] = bucket;
                array.append(object);
            } else {
                out << task.id << "  " << (task.done ? "[x]" : "[ ]") << "  "
                    << (task.due.isValid() ? task.due.toString("yyyy-MM-dd") : QString("----------")) << "  "
                    << task.title << (task.repeat.isEmpty() ? QString() : "  (" + task.repeat + ")")
                    << (bucket == "overdue" ? "  overdue" : "")
                    << (task.folder.isEmpty() ? QString() : "  " + task.folder)
                    << (task.agent.isEmpty() ? QString() : "  @" + task.agent) << "\n";
            }
        }
        if (json)
            out << QJsonDocument(QJsonObject{{"tasks", array}}).toJson(QJsonDocument::Compact) << "\n";
        return 0;
    }
    if (name == "add") {
        if (rest.isEmpty())
            return fail("add needs a title");
        if (!store.add(rest.join(' '), due, repeat, &id, &error, folder, agent))
            return fail(error);
        return answer(!hasInstruction || store.setInstruction(id, instruction, &error));
    }
    if (name == "restore")
        return answer(store.restore(&id, &error));

    if (name == "agents") {
        const QString chosen = Agents::defaultId();
        QJsonArray array;
        for (const Agent &entry : Agents::installed()) {
            if (json)
                array.append(QJsonObject{{"id", entry.id}, {"name", entry.name}, {"default", entry.id == chosen}});
            else
                out << entry.id << "  " << entry.name << (entry.id == chosen ? "  (Omarchy's default)" : "") << "\n";
        }
        if (json)
            out << QJsonDocument(QJsonObject{{"agents", array}}).toJson(QJsonDocument::Compact) << "\n";
        return 0;
    }
    if (name == "projects" || name == "parents" || name == "folders") {
        if (name != "projects" && !rest.isEmpty()) {
            if (rest.size() != 2 || (rest[0] != "add" && rest[0] != "remove"))
                return fail(QString("Use: makase %1 add <folder>, or makase %1 remove <folder>").arg(name));
            const bool adding = rest[0] == "add";
            // A folder that is gone can still be taken off the list.
            QString path = folderPath(rest[1]);
            if (path.isEmpty() && !adding)
                path = QDir::cleanPath(QFileInfo(QDir::current(), rest[1]).absoluteFilePath());
            if (path.isEmpty())
                return fail(QString("%1 is not a folder").arg(rest[1]));
            id = path;
            return answer(name == "parents" ? store.setParent(path, adding, &error)
                                            : store.setFolder(path, adding, &error));
        }
        Store::Data data;
        if (!store.read(&data, &error))
            return fail(error);
        if (name != "projects") {
            const QStringList list = name == "parents" ? data.parents : data.folders;
            if (json)
                out << QJsonDocument(QJsonObject{{name, QJsonArray::fromStringList(list)}}).toJson(QJsonDocument::Compact) << "\n";
            else
                for (const QString &entry : list)
                    out << entry << "\n";
            return 0;
        }
        QJsonArray array;
        for (const Project &project : Projects::list(data.parents, data.folders)) {
            if (json)
                array.append(QJsonObject{{"path", project.path}, {"name", project.name}, {"parent", project.parent},
                                         {"git", project.git}, {"remote", project.remote}});
            else
                out << project.path << "  " << (project.remote.isEmpty() ? QString("no remote") : project.remote) << "\n";
        }
        if (json)
            out << QJsonDocument(QJsonObject{{"projects", array}}).toJson(QJsonDocument::Compact) << "\n";
        return 0;
    }
    if (name == "remote") {
        if (rest.size() != 1)
            return fail("remote needs one folder");
        const QString path = folderPath(rest[0]);
        if (path.isEmpty())
            return fail(QString("%1 is not a folder").arg(rest[0]));
        QString remote;
        if (!Projects::createRemote(path, &remote, &error))
            return fail(error);
        if (json)
            out << QJsonDocument(QJsonObject{{"ok", true}, {"remote", remote}}).toJson(QJsonDocument::Compact) << "\n";
        else
            out << remote << "\n";
        return 0;
    }

    if (name == "log" && rest.size() > 1)
        return answer(store.appendLog(id, by, rest.mid(1).join(' '), &error));

    if (name != "edit" && name != "done" && name != "undone" && name != "delete" && name != "start"
        && name != "show" && name != "log")
        return fail(QString("Unknown command %1; see makase --help").arg(name));
    if (rest.size() != 1)
        return fail(QString("%1 needs one task id; makase list shows them").arg(name));
    if (name == "done" || name == "undone")
        return answer(store.setDone(id, name == "done", QDate::currentDate(), &error));
    if (name == "delete")
        return answer(store.remove(id, &error));

    // edit: what is not given stays as it is.
    Store::Data data;
    if (!store.read(&data, &error))
        return fail(error);
    for (const Task &task : data.tasks) {
        if (task.id != id)
            continue;
        if (name == "start") {
            if (task.agent.isEmpty())
                return fail(QString("The task %1 has no agent; give it one with makase edit %1 --agent <agent>").arg(id));
            return answer(Agents::startTask(store, task, &error));
        }
        if (name == "show" || name == "log") {
            if (json) {
                out << QJsonDocument(name == "show" ? task.toJson() : QJsonObject{{"log", task.toJson().value("log").toArray()}})
                           .toJson(QJsonDocument::Compact) << "\n";
                return 0;
            }
            if (name == "show") {
                out << task.id << "  " << (task.done ? "[x]" : "[ ]") << "  " << task.title << "\n";
                if (task.due.isValid()) out << "due: " << task.due.toString("yyyy-MM-dd") << "\n";
                if (!task.repeat.isEmpty()) out << "repeat: " << task.repeat << "\n";
                if (!task.folder.isEmpty()) out << "folder: " << task.folder << "\n";
                if (!task.agent.isEmpty()) out << "agent: " << task.agent << "\n";
                if (!task.instruction.isEmpty()) out << "\n" << task.instruction << "\n";
                if (!task.log.isEmpty()) out << "\n";
            }
            for (const LogEntry &entry : task.log)
                out << entry.at.toLocalTime().toString("yyyy-MM-dd HH:mm") << "  " << entry.by << "  " << entry.text << "\n";
            return 0;
        }
        if (hasInstruction && !store.setInstruction(id, instruction, &error))
            return fail(error);
        if ((hasTitle || hasDue || hasRepeat || !(hasFolder || hasAgent || hasInstruction))
            && !store.edit(id, hasTitle ? title : task.title, hasDue ? due : task.due,
                           hasRepeat ? repeat : task.repeat, &error))
            return fail(error);
        if (hasFolder || hasAgent)
            return answer(store.assign(id, hasFolder ? folder : task.folder, hasAgent ? agent : task.agent, &error));
        return answer(true);
    }
    return fail(QString("No task with the id %1").arg(id));
}

int window(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("makase");
    app.setApplicationVersion(Version);

    // Matches the window to makase.desktop, so the compositor (Wayland
    // app_id) and the launcher pick up the installed icon.
    app.setDesktopFileName("makase");
    app.setWindowIcon(QIcon::fromTheme("makase"));

    QQuickStyle::setStyle("Material");

    // The font picked under Omarchy's Style > Font is the system's monospace
    // font, the one the bar and its panels are set in.
    QFont font = app.font();
    font.setFamily(QFontDatabase::systemFont(QFontDatabase::FixedFont).family());
    app.setFont(font);

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Backend backend;

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    return app.exec();
}
}

int main(int argc, char *argv[]) {
    QStringList args;
    for (int i = 1; i < argc; ++i)
        args.append(QString::fromLocal8Bit(argv[i]));

    if (args.isEmpty() || args.first() == "open")
        return window(argc, argv);

    // A command: no window libraries are started, so it runs without a display.
    QCoreApplication app(argc, argv);
    app.setApplicationName("makase");
    if (args.first() == "--help" || args.first() == "-h" || args.first() == "help") {
        QTextStream(stdout) << Usage;
        return 0;
    }
    if (args.first() == "--version") {
        QTextStream(stdout) << "makase " << Version << "\n";
        return 0;
    }
    return command(args);
}
