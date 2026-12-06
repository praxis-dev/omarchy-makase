const test = require("node:test")
const assert = require("node:assert")
const fs = require("node:fs")
const path = require("node:path")

// Model.js is a QML library: drop its pragma line and load the rest.
const source = fs.readFileSync(path.join(__dirname, "..", "Model.js"), "utf8").replace(/^\.pragma library\s*$/m, "")
const model = { exports: {} }
new Function("module", source)(model)
const Model = model.exports

const TODAY = "2026-12-04"

function task(id, fields) {
  return Object.assign({ id, title: "Task " + id, due: "", repeat: "", done: false, created: "2026-12-01T10:00:00Z", completed: "" }, fields)
}

test("an empty or missing file is an empty list", () => {
  assert.deepStrictEqual(Model.parseStore(""), { tasks: [], canRestore: false, failed: false })
  assert.deepStrictEqual(Model.parseStore(undefined).tasks, [])
})

test("a broken file is marked as failed", () => {
  assert.strictEqual(Model.parseStore("not json").failed, true)
  assert.strictEqual(Model.parseStore("[]").failed, true)
  assert.strictEqual(Model.parseStore('{"tasks": 5}').failed, true)
})

test("the file's tasks are read, and bad ones dropped", () => {
  const store = Model.parseStore(JSON.stringify({
    version: 1,
    tasks: [
      { id: "a", title: "  Pay\nrent ", due: "2026-12-05", repeat: "monthly", done: false, created: "2026-12-01T10:00:00Z" },
      { id: "b", title: "Call", due: "2026-02-31", repeat: "hourly", done: true, completed: "2026-12-02T10:00:00Z" },
      { id: "", title: "No id" },
      { id: "c", title: "   " },
      null
    ],
    trash: [{ id: "z", title: "Gone" }]
  }))
  assert.strictEqual(store.failed, false)
  assert.strictEqual(store.canRestore, true)
  assert.deepStrictEqual(store.tasks.map(t => t.id), ["a", "b"])
  assert.strictEqual(store.tasks[0].title, "Pay rent")
  assert.strictEqual(store.tasks[0].repeat, "monthly")
  assert.strictEqual(store.tasks[1].due, "")
  assert.strictEqual(store.tasks[1].repeat, "")
  assert.strictEqual(store.tasks[1].done, true)
})

test("days are added and counted across months and years", () => {
  assert.strictEqual(Model.addDays("2026-12-31", 1), "2027-01-01")
  assert.strictEqual(Model.addDays("2026-03-01", -1), "2026-02-28")
  assert.strictEqual(Model.diffDays("2026-12-04", "2026-12-05"), 1)
  assert.strictEqual(Model.diffDays("2026-12-04", "2026-11-04"), -30)
  assert.strictEqual(Model.validKey("2026-02-30"), false)
  assert.strictEqual(Model.validKey("2028-02-29"), true)
})

test("a task falls in one bucket", () => {
  assert.strictEqual(Model.bucket(task("a", { due: "2026-12-03" }), TODAY), "overdue")
  assert.strictEqual(Model.bucket(task("a", { due: TODAY }), TODAY), "today")
  assert.strictEqual(Model.bucket(task("a", { due: "2026-12-05" }), TODAY), "upcoming")
  assert.strictEqual(Model.bucket(task("a"), TODAY), "someday")
  assert.strictEqual(Model.bucket(task("a", { due: "2026-12-03", done: true }), TODAY), "done")
})

test("sections come in order, dated tasks by date, done ones latest first", () => {
  const tasks = [
    task("someday2", { created: "2026-12-02T10:00:00Z" }),
    task("someday1"),
    task("later", { due: "2026-12-20" }),
    task("soon", { due: "2026-12-05" }),
    task("now", { due: TODAY }),
    task("late", { due: "2026-11-30" }),
    task("done1", { done: true, completed: "2026-12-01T10:00:00Z" }),
    task("done2", { done: true, completed: "2026-12-03T10:00:00Z" })
  ]
  const sections = Model.sections(tasks, TODAY)
  assert.deepStrictEqual(sections.map(s => s.bucket), ["overdue", "today", "upcoming", "someday", "done"])
  assert.deepStrictEqual(Model.taskIds(sections), ["late", "now", "soon", "later", "someday1", "someday2", "done2", "done1"])
  assert.deepStrictEqual(Model.counts(tasks, TODAY), { open: 6, overdue: 1, today: 1, done: 2 })
})

test("the done section can be cut short", () => {
  const tasks = [1, 2, 3].map(n => task("d" + n, { done: true, completed: "2026-12-0" + n + "T10:00:00Z" }))
  const sections = Model.sections(tasks, TODAY, 2)
  assert.deepStrictEqual(Model.taskIds(sections), ["d3", "d2"])
  assert.strictEqual(sections[0].hidden, 1)
  const rows = Model.rows(sections)
  assert.deepStrictEqual(rows[0], { heading: "done", count: 3 })
  assert.strictEqual(rows.length, 3)
})

test("near days have a name", () => {
  assert.strictEqual(Model.relativeDay(TODAY, TODAY), "today")
  assert.strictEqual(Model.relativeDay("2026-12-05", TODAY), "tomorrow")
  assert.strictEqual(Model.relativeDay("2026-12-03", TODAY), "yesterday")
  assert.strictEqual(Model.relativeDay("2026-12-06", TODAY), "")
  assert.strictEqual(Model.relativeDay("", TODAY), "")
})

test("a month is six weeks from the first day of the week", () => {
  // December 2026 starts on a Tuesday.
  const monday = Model.monthGrid(2026, 11, 1)
  assert.strictEqual(monday.length, 6)
  assert.strictEqual(monday[0][0].key, "2026-11-30")
  assert.strictEqual(monday[0][0].inMonth, false)
  assert.strictEqual(monday[0][1].key, "2026-12-01")
  assert.strictEqual(monday[0][1].inMonth, true)
  assert.strictEqual(monday[5][6].key, "2027-01-10")
  const sunday = Model.monthGrid(2026, 11, 0)
  assert.strictEqual(sunday[0][0].key, "2026-11-29")
  assert.deepStrictEqual(Model.weekdays(1), [1, 2, 3, 4, 5, 6, 0])
  assert.deepStrictEqual(Model.stepMonth(2026, 11, 1), { year: 2027, month: 0 })
  assert.deepStrictEqual(Model.stepMonth(2026, 0, -1), { year: 2025, month: 11 })
})

test("a task's folder is named by its last part", () => {
  assert.strictEqual(Model.folderName("/srv/projects/website"), "website")
  assert.strictEqual(Model.folderName("/srv/projects/website/"), "website")
  assert.strictEqual(Model.folderName("website"), "")
  assert.strictEqual(Model.folderName(undefined), "")
  const store = Model.parseStore(JSON.stringify({ tasks: [{ id: "a", title: "Fix the form", folder: "/srv/projects/website", agent: "claude" }] }))
  assert.strictEqual(store.tasks[0].folderName, "website")
})
