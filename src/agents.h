#pragma once

#include <QList>
#include <QString>

struct Agent {
    QString id;    // what `omarchy agent --agent` takes
    QString name;
};

// The coding agents Omarchy can launch.
namespace Agents {
// Every agent Omarchy knows, by the names its own menu gives them.
QList<Agent> known();
// Those of them whose program is on this machine.
QList<Agent> installed();
QString name(const QString &id);
// Omarchy's default agent, or "" when none was chosen.
QString defaultId();

// Opens the agent in a terminal, in the folder, with the prompt as its
// first message. Omarchy starts agents so that they do not stop to ask.
bool start(const QString &agent, const QString &folder, const QString &prompt, QString *error);
}
