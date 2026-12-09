# Makase

A to-do list for Omarchy that works on its own items. "Makase" is Japanese
for "leave it to me"; Omarchy takes its name from omakase, "I leave it to you".

![The Makase window: a new task being typed, the date picker open, and the list by date](screenshot.png)

Built so far: the list itself. A window to plan in and a panel in the bar,
both on one task file. Makase does not yet do any item itself; that is the
vision below.

## What it does now

- **Window** (`makase`, in the app list as Makase): add a task, give it a
  due date and a period (once, every day, week, month or year), mark it
  done, delete it. Each task has its own page (Enter, E or a double click)
  with its date and period, its folder (the project it is about), its
  agent, an instruction of any length, and a log.
- **Bar panel**: the number of tasks overdue or due today beside the icon;
  the panel lists the tasks by date, ticks them off, deletes them, and adds
  a new one with a date from a calendar.
- **Commands** for scripts and agents: `makase list`, `add`, `edit`, `done`,
  `undone`, `delete`, `restore`, `show`, `log`, `start`, `projects`,
  `parents`, `folders`, `remote`, `agents`, each with `--json`. `makase --help` lists them.

A repeating task that is marked done is not closed: it moves to its next
date. A deleted task can be put back (Ctrl + Z in the window, Undo in the
panel, `makase restore`); the last 20 are kept.

### Instruction and log

- **Instruction**: what should be done and how, written on the task's page.
  It is saved as you leave the field or close the page.
- **Log**: what happened to the task, the newest line on top. You add a note
  on the page; an agent adds lines with `makase log <id> --by <agent> --
  "<text>"`; Makase adds a line when it starts an agent. The last 500 lines
  of a task are kept.
- **What a started agent is told**: the title, then the instruction, then
  how to write into the log. It is told not to mark the task done; that
  stays with you.

### Folders and agents

- **Folder**: in the form, Folder opens the list of projects; type to narrow
  it. The list holds every folder directly inside a *parent folder*, and the
  folders added one by one with "+ Folder…".
- **A task already in the list**: select it and press F for the folder or A
  for the agent, or click "+ folder" or "+ agent" on its row (a click on the
  folder or agent it has changes it). The pick is saved at once.
- **Settings** (the comma key, or Settings at the bottom): add and remove
  parent folders, and see every project with its remote.
- **Remote**: a project shows where it is pushed, without any login written
  into the address. One with no remote has a "Create remote" button: it
  makes a **private** GitHub repository named after the folder with `gh`,
  sets it as `origin` and pushes what is already committed. A folder that is
  not a repository becomes one first. Nothing is committed for you.
- **Agent**: any coding agent Omarchy can launch and that is installed
  (Claude Code, Codex, OpenCode and the others of `omarchy default agent`).
  The arrow on a task's row, S, or Start on the task's page opens that agent
  in a terminal in the task's folder with the title and the instruction as
  its first message, the way
  `omarchy agent` opens it: it does not stop to ask. Makase never starts an
  agent by itself.
- **Size**: the text in the window is the size of the text in Omarchy's bar
  and panels (`[font] base-size` in `~/.config/omarchy/shell.toml`, else the
  theme's, else 12 pixels) and follows a change of it. Ctrl + plus and
  Ctrl + minus make everything larger or smaller from there, Ctrl + 0 goes
  back to the system's size. Your own size is kept.

The tasks are in `~/.local/share/makase/tasks.json`. Installing, updating
and removing Makase never touch that file.

![The bar panel](panel/preview.png)

## Install

```sh
bin/install          # builds an Arch package and installs it (asks for the password)
bin/install --user   # or: into your home folder, no password
```

Both link the bar panel. The first time, turn it on:

```sh
omarchy plugin enable praxis-dev.makase
```

## Keys

In the window:

| Key | Does |
|-----|------|
| N | New task |
| Enter | Add the task, or open the selected one |
| Up, Down (or K, J) | Move through the list |
| Space | Mark done or not done |
| Right, Left (or L, H) | Show the whole title, or fold it |
| E | Open the task: date, repeat, folder, agent, instruction, log |
| D or Delete | Delete the task |
| F | Give the task a folder, or change it |
| A | Give the task an agent, or change it |
| S | Start the task's agent |
| , | Settings |
| Ctrl + plus, Ctrl + minus | Larger, smaller (Ctrl + 0: the usual size) |
| Ctrl + Z | Put the last deleted task back |
| Esc | Leave the text field, or close the task |
| ? | Show the keys |
| Q | Quit |

In the panel the line to add a task has the keys when it opens: type and
press Enter. Down goes to the list.

| Key | Does |
|-----|------|
| A | New task |
| D | Open the date picker; arrows pick the day, Enter takes it |
| Up, Down | Move through the list |
| Space or Enter | Mark done or not done |
| Right, Left | Show the whole title, or fold it |
| X or Delete | Delete the task |
| U | Put the last deleted task back |
| O | Open the window |
| Esc | Close |

A middle click on the bar icon opens the window.

## Develop

```sh
bin/build    # build/makase
bin/test     # the C++ tests and the tests of the list logic (node)
```

## Vision

You write down what needs doing. For each item Makase does one of two things:

- it does the item itself, when it can;
- it asks you for the part only you can do (a decision, a password, a
  signature, a phone call), then carries on.

The list is the one place that shows what is done, what is in progress and
what is waiting for you.

## Decided

- Two faces: a bar panel for the day-to-day list, and an app (a window) for
  extensive planning.
- PC only for now. No phone, no web.
- Built on existing, proven tools wherever they make the outcome exact and
  repeatable: schedulers such as cron or systemd timers, workflow runners
  such as n8n. The agent decides what to do; a fixed tool does it the same
  way every time. The agent's own judgement is used only where no fixed
  tool fits.

- The task list is one JSON file. The panel reads it; every change goes
  through the `makase` program.

## Open questions

- How an item gets in: typed, dictated, or both.
- What Makase may do without asking, and what always needs a yes.
- How it gets your attention when it needs something: a notification, the
  bar icon, or both.
- What it works on: files and apps on this machine only, or also mail,
  repos and servers reached from it.
- Its relation to the `/backlog` command, which already stores items and
  executes them per repo.
