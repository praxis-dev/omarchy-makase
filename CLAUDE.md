# Makase

A to-do list for Omarchy: a window (`makase`, C++ and Qt Quick), a bar panel
(`panel/`, Omarchy plugin `praxis-dev.makase`) and commands, all on one task
file. Private for now. Keep personal details out of code, tests, commits and
pictures: the pictures use made-up tasks.

- `src/store.*`: the task file and every change to it. The only code that
  writes the file.
- `src/backend.*`: the list for the window; follows the file.
- `src/projects.*`: the folders a task can be given and the remote of each;
  `createRemote` is the only code that changes a folder, and the only code
  that reaches GitHub (through `gh`).
- `src/agents.*`: the agents Omarchy can launch, and starting one.
- `src/main.cpp`: the commands, and the window when there is no command.
- `src/Main.qml`, `src/DueCalendar.qml`: the window.
- `panel/Model.js`: grouping by date and the calendar, as plain functions.
  The panel and the window both load it (the window through
  `src/resources.qrc`); tested with `node --test`.
- `panel/Panel.qml`: the bar icon and the panel.
- `panel/Mark.qml`: the mark of Makase, a caret drawn as a triangle with no
  bottom side. The bar, the panel and the window draw this one file;
  `pkgbuild/makase.svg` repeats it for the app list.

## Rules

- The task file is `$XDG_DATA_HOME/makase/tasks.json` and holds the user's
  real tasks. Never delete or rewrite it in a check; try things with
  `XDG_DATA_HOME` set to a scratch folder, or with made-up tasks that you
  remove again one by one.
- Only `Store` writes the file: under a lock, read, change, write beside and
  rename. The panel reads the file and runs `makase` for every change.
- A file that is not a task list is left as it is and reported; nothing is
  written over it.
- A new version must read the file an older one wrote. Add fields with a
  default; never rename or repurpose one. Fields the code does not know are
  kept on save (`Task::raw`, `Data::raw`).
- Task titles come from the user and from a file: every `Text` that shows
  one sets `textFormat: Text.PlainText`, and a title reaches a command only
  as an argument, after `--`.
- Marking a repeating task done moves its date; it is never closed.
- Settings (parent folders, single folders, zoom) are in the task file under
  `settings`, written by `Store` like everything else.
- A remote is shown through `Projects::shortRemote`, which drops a login or
  token written into the address. Never show or log the raw address.
- The instruction and the log lines are text of several lines from the user
  and from agents: shown with `Text.PlainText`, cleaned by
  `Store::cleanText`. The log is only added to, never rewritten.
- An agent gets `Agents::prompt`: title, instruction, how to log. It is not
  told to mark a task done; whether it may is still an open question.
- A remote is made, and an agent started, only when the user asks for that
  one (a click, a key, a command). Tests replace `gh` with a script; never
  run the real one in a check.
- All text in the window is one size, `font.pixelSize: 15`, which the window
  scales to the system's font size (`theme.fontSize`). Tell text apart with
  bold and the dim color, not with another size.
- Every visible string is translated: `src/i18n/` for the window (the
  English text is the key), `panel/i18n/` for the panel (named keys).
- Do not name a panel property after an `Item` one (`left`, `top`, `state`).
- Hyprland here is configured in Lua: `hyprctl dispatch` takes
  `hl.dsp.focus({ window = "class:makase" })`, not the old `focuswindow`.
- Never edit `/usr/share/omarchy`.

## Checks

```bash
bin/test && omarchy plugin validate panel
omarchy-shell praxis-dev.makase status
```

After a change to `src/`, run `bin/install --user` (or `bin/install`, which
asks for the password). After a change to `panel/`, run
`omarchy restart shell`: the linked folder is not reliably reloaded.
