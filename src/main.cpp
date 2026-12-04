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

#include "backend.h"
#include "store.h"
#include "theme.h"
#include "translator.h"

namespace {
const char *Version = "0.1.0";

const char *Usage =
    "makase                     open the window\n"
    "makase list                print the list\n"
    "makase add <title> [--due <date>] [--repeat <period>]\n"
    "makase edit <id> [--title <title>] [--due <date>] [--repeat <period>]\n"
    "makase done <id>           mark done (a repeating task moves to its next date)\n"
    "makase undone <id>         mark not done\n"
    "makase delete <id>         delete\n"
    "makase restore             put the last deleted task back\n"
    "\n"
    "<date> is YYYY-MM-DD, today, tomorrow or none.\n"
    "<period> is daily, weekly, monthly, yearly or none.\n"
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

int command(QStringList args) {
    const bool json = args.removeAll("--json") > 0;
    const QString name = args.takeFirst();

    // Options with a value, taken out of the arguments; what is left is the
    // title or the id.
    QString title, dueText, repeat;
    bool hasTitle = false, hasDue = false, hasRepeat = false;
    QStringList rest;
    for (int i = 0; i < args.size(); ++i) {
        const QString &arg = args[i];
        // "--" ends the options: what follows is text, even with a dash.
        if (arg == "--") {
            rest.append(args.mid(i + 1));
            break;
        }
        if (arg == "--title" || arg == "--due" || arg == "--repeat") {
            if (i + 1 >= args.size())
                return fail(QString("%1 needs a value").arg(arg));
            const QString value = args[++i];
            if (arg == "--title") { title = value; hasTitle = true; }
            else if (arg == "--due") { dueText = value; hasDue = true; }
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
                    << (bucket == "overdue" ? "  overdue" : "") << "\n";
            }
        }
        if (json)
            out << QJsonDocument(QJsonObject{{"tasks", array}}).toJson(QJsonDocument::Compact) << "\n";
        return 0;
    }
    if (name == "add") {
        if (rest.isEmpty())
            return fail("add needs a title");
        return answer(store.add(rest.join(' '), due, repeat, &id, &error));
    }
    if (name == "restore")
        return answer(store.restore(&id, &error));

    if (name != "edit" && name != "done" && name != "undone" && name != "delete")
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
    for (const Task &task : data.tasks)
        if (task.id == id)
            return answer(store.edit(id, hasTitle ? title : task.title, hasDue ? due : task.due,
                                     hasRepeat ? repeat : task.repeat, &error));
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
