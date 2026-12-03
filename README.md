# Makase

A to-do list for Omarchy that works on its own items. "Makase" is Japanese
for "leave it to me"; Omarchy takes its name from omakase, "I leave it to you".

Nothing is built yet. This file holds the vision only.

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

## Open questions

- How an item gets in: typed, dictated, or both.
- What Makase may do without asking, and what always needs a yes.
- How it gets your attention when it needs something: a notification, the
  bar icon, or both.
- What it works on: files and apps on this machine only, or also mail,
  repos and servers reached from it.
- Its relation to the `/backlog` command, which already stores items and
  executes them per repo.
