.pragma library

// Pure helpers for Makase: reading the task file, grouping the list by date,
// and the calendar of the date picker. The bar panel and the window both
// load this file. Tested with `node --test`.

var GLYPHS = {
  checked: String.fromCodePoint(0xF0132),
  unchecked: String.fromCodePoint(0xF0131),
  calendar: String.fromCodePoint(0xF00ED),
  repeat: String.fromCodePoint(0xF0456),
  plus: String.fromCodePoint(0xF0415),
  remove: String.fromCodePoint(0xF0156),
  open: String.fromCodePoint(0xF03CC),
  previous: String.fromCodePoint(0xF0141),
  next: String.fromCodePoint(0xF0142)
}

var REPEATS = ["", "daily", "weekly", "monthly", "yearly"]
var BUCKETS = ["overdue", "today", "upcoming", "someday", "done"]
var MAX_TITLE = 200

function pad(value) { return value < 10 ? "0" + value : String(value) }

// A day as "YYYY-MM-DD" in local time, the form the file keeps.
function dateKey(date) {
  return date.getFullYear() + "-" + pad(date.getMonth() + 1) + "-" + pad(date.getDate())
}

function validKey(key) {
  if (typeof key !== "string" || !/^\d{4}-\d{2}-\d{2}$/.test(key)) return false
  var parts = key.split("-")
  var date = new Date(Number(parts[0]), Number(parts[1]) - 1, Number(parts[2]))
  return dateKey(date) === key
}

// Local noon, so adding days never lands on the wrong side of a clock change.
function parseKey(key) {
  var parts = key.split("-")
  return new Date(Number(parts[0]), Number(parts[1]) - 1, Number(parts[2]), 12)
}

function addDays(key, days) {
  var date = parseKey(key)
  date.setDate(date.getDate() + days)
  return dateKey(date)
}

// Whole days from one day to another; negative when `to` is earlier.
function diffDays(from, to) {
  return Math.round((parseKey(to).getTime() - parseKey(from).getTime()) / 86400000)
}

function cleanTitle(title) {
  return String(title === undefined || title === null ? "" : title)
    .replace(/[\u0000-\u001f\u007f]/g, " ").replace(/\s+/g, " ").trim().slice(0, MAX_TITLE)
}

// The last part of a task's folder, which is how the list names it.
function folderName(folder) {
  if (typeof folder !== "string" || folder.charAt(0) !== "/") return ""
  var parts = folder.replace(/[\u0000-\u001f\u007f]/g, " ").split("/").filter(function(part) { return part !== "" })
  return parts.length > 0 ? parts[parts.length - 1] : ""
}

// The tasks of the file, each with only the fields the list shows. A broken
// file is an empty list marked as failed.
function parseStore(raw) {
  var result = { tasks: [], canRestore: false, failed: false }
  if (raw === undefined || raw === null || String(raw).trim() === "") return result
  var data
  try { data = JSON.parse(raw) } catch (e) { result.failed = true; return result }
  if (!data || typeof data !== "object" || Array.isArray(data) || (data.tasks !== undefined && !Array.isArray(data.tasks))) {
    result.failed = true
    return result
  }
  var list = data.tasks || []
  for (var i = 0; i < list.length; i++) {
    var entry = list[i]
    if (!entry || typeof entry !== "object") continue
    var title = cleanTitle(entry.title)
    if (typeof entry.id !== "string" || entry.id === "" || title === "") continue
    result.tasks.push({
      id: entry.id,
      title: title,
      due: validKey(entry.due) ? entry.due : "",
      repeat: REPEATS.indexOf(entry.repeat) > 0 ? entry.repeat : "",
      done: entry.done === true,
      folderName: folderName(entry.folder),
      created: typeof entry.created === "string" ? entry.created : "",
      completed: typeof entry.completed === "string" ? entry.completed : ""
    })
  }
  result.canRestore = Array.isArray(data.trash) && data.trash.length > 0
  return result
}

function bucket(task, today) {
  if (task.done) return "done"
  if (!task.due) return "someday"
  if (task.due < today) return "overdue"
  return task.due === today ? "today" : "upcoming"
}

// Open tasks by date (dated ones first, the oldest date on top), then the
// done ones, the latest done on top.
function sorted(tasks) {
  var list = tasks.map(function(task, index) { return { task: task, index: index } })
  list.sort(function(a, b) {
    var x = a.task, y = b.task
    if (x.done !== y.done) return x.done ? 1 : -1
    if (x.done) return x.completed === y.completed ? a.index - b.index : (x.completed > y.completed ? -1 : 1)
    if ((x.due !== "") !== (y.due !== "")) return x.due !== "" ? -1 : 1
    if (x.due !== y.due) return x.due < y.due ? -1 : 1
    if (x.created !== y.created) return x.created < y.created ? -1 : 1
    return a.index - b.index
  })
  return list.map(function(entry) { return entry.task })
}

// The list as it is drawn: one section per bucket that has tasks, in the
// order of BUCKETS. doneLimit, when given, keeps only that many done tasks
// and says how many were left out.
function sections(tasks, today, doneLimit) {
  var groups = {}
  var ordered = sorted(tasks)
  for (var i = 0; i < ordered.length; i++) {
    var name = bucket(ordered[i], today)
    if (!groups[name]) groups[name] = []
    groups[name].push(ordered[i])
  }
  var result = []
  for (var b = 0; b < BUCKETS.length; b++) {
    var list = groups[BUCKETS[b]]
    if (!list) continue
    var hidden = 0
    if (BUCKETS[b] === "done" && doneLimit !== undefined && list.length > doneLimit) {
      hidden = list.length - doneLimit
      list = list.slice(0, doneLimit)
    }
    if (list.length > 0 || hidden > 0) result.push({ bucket: BUCKETS[b], tasks: list, hidden: hidden })
  }
  return result
}

// The sections as one flat list of rows: a heading, then its tasks.
function rows(sectionList) {
  var result = []
  for (var i = 0; i < sectionList.length; i++) {
    result.push({ heading: sectionList[i].bucket, count: sectionList[i].tasks.length + sectionList[i].hidden })
    for (var j = 0; j < sectionList[i].tasks.length; j++) result.push({ task: sectionList[i].tasks[j] })
  }
  return result
}

function taskIds(sectionList) {
  var ids = []
  for (var i = 0; i < sectionList.length; i++)
    for (var j = 0; j < sectionList[i].tasks.length; j++) ids.push(sectionList[i].tasks[j].id)
  return ids
}

function counts(tasks, today) {
  var result = { open: 0, overdue: 0, today: 0, done: 0 }
  for (var i = 0; i < tasks.length; i++) {
    var name = bucket(tasks[i], today)
    if (name === "done") result.done++
    else result.open++
    if (name === "overdue") result.overdue++
    if (name === "today") result.today++
  }
  return result
}

// "today", "tomorrow", "yesterday", or "" when the day needs its date written.
function relativeDay(key, today) {
  if (!key) return ""
  var days = diffDays(today, key)
  return days === 0 ? "today" : days === 1 ? "tomorrow" : days === -1 ? "yesterday" : ""
}

// Six weeks around a month (month is 0 to 11), each a list of seven days.
// weekStart is the first day of the week, 0 for Sunday to 6 for Saturday.
function monthGrid(year, month, weekStart) {
  var first = new Date(year, month, 1, 12)
  var lead = (first.getDay() - weekStart + 7) % 7
  var weeks = []
  for (var week = 0; week < 6; week++) {
    var days = []
    for (var day = 0; day < 7; day++) {
      var date = new Date(year, month, 1 - lead + week * 7 + day, 12)
      days.push({ key: dateKey(date), day: date.getDate(), inMonth: date.getMonth() === month })
    }
    weeks.push(days)
  }
  return weeks
}

// The numbers of the days of the week in the order a calendar shows them.
function weekdays(weekStart) {
  var result = []
  for (var i = 0; i < 7; i++) result.push((weekStart + i) % 7)
  return result
}

// A month some months away from another, as { year, month }.
function stepMonth(year, month, by) {
  var date = new Date(year, month + by, 1, 12)
  return { year: date.getFullYear(), month: date.getMonth() }
}

if (typeof module !== "undefined") {
  module.exports = { GLYPHS, REPEATS, BUCKETS, MAX_TITLE, dateKey, validKey, parseKey, addDays, diffDays, cleanTitle, folderName, parseStore, bucket, sorted, sections, rows, taskIds, counts, relativeDay, monthGrid, weekdays, stepMonth }
}
