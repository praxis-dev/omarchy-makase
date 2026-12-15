import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Quickshell
import Quickshell.Io
import qs.Commons
import qs.Commons as Commons
import qs.Ui
import "Model.js" as Model

// Makase in the bar: the number of tasks due, and a panel with the list, a
// line to add a task with its date, and a tick and a cross on every row.
//
// The panel reads the task file itself and follows it; every change goes
// through the makase program, which the window uses too, so the file has
// one writer's rules.
Panel {
  id: root
  moduleName: "praxis-dev.makase"
  ipcTarget: "praxis-dev.makase"
  manageIpc: false

  readonly property color foreground: bar ? bar.foreground : Commons.Color.foreground
  readonly property color urgent: bar ? bar.urgent : Commons.Color.urgent
  readonly property color dim: Qt.darker(foreground, 1.55)
  readonly property string fontFamily: bar ? bar.fontFamily : Style.font.family
  readonly property var formatLocale: Qt.locale(Commons.I18n.formatLocale)

  // The task file, as last read.
  property var tasks: []
  property bool canRestore: false
  property bool broken: false
  // The makase program was not found.
  property bool missing: false
  property string problem: ""

  property double now: Date.now()
  readonly property string today: Model.dateKey(new Date(now))
  readonly property string tomorrow: Model.addDays(today, 1)

  // Done tasks beyond this many are left to the window.
  readonly property int doneShown: {
    var n = parseInt(String(settings && settings.doneShown !== undefined ? settings.doneShown : 5), 10)
    return Math.max(0, Math.min(50, isFinite(n) ? n : 5))
  }
  readonly property var sections: Model.sections(tasks, today, doneShown)
  readonly property var rows: Model.rows(sections)
  readonly property var ids: Model.taskIds(sections)
  readonly property var counts: Model.counts(tasks, today)
  readonly property int dueCount: counts.overdue + counts.today

  // The quick add line: its date, and the calendar that picks it.
  property string newDue: ""
  property bool pickerOpen: false
  property int viewYear: 2026
  property int viewMonth: 0
  readonly property int weekStart: formatLocale.firstDayOfWeek % 7
  readonly property var weeks: Model.monthGrid(viewYear, viewMonth, weekStart)

  // Keyboard cursor over the tasks.
  property bool cursorActive: false
  property int cursorIndex: 0
  readonly property string cursorId: cursorActive && cursorIndex < ids.length ? ids[cursorIndex] : ""

  // The task whose title is shown in full; the others keep to two lines.
  property string expandedId: ""

  // The title of the task just deleted, to offer it back.
  property string deletedTitle: ""

  readonly property Item content: panel.loadedContent
  readonly property string storePath: (Quickshell.env("XDG_DATA_HOME") || (Quickshell.env("HOME") + "/.local/share")) + "/makase/tasks.json"

  // The program may live in ~/.local/bin, which a service's PATH can lack.
  readonly property var program: ["sh", "-c", "PATH=\"$HOME/.local/bin:$PATH\"; exec makase \"$@\"", "makase"]

  readonly property string metaText: {
    if (missing) return strings.t("meta.missing")
    if (broken) return strings.t("meta.broken")
    if (counts.open === 0) return strings.t("meta.clear")
    var open = strings.tn("meta.open", counts.open).replace("%1", Commons.I18n.formatNumber(counts.open))
    if (counts.overdue === 0) return open
    return open + " · " + strings.tn("meta.overdue", counts.overdue).replace("%1", Commons.I18n.formatNumber(counts.overdue))
  }

  Commons.Translations { id: strings; directory: Qt.resolvedUrl("i18n") }

  function dueLabel(key) {
    if (!key) return ""
    var near = Model.relativeDay(key, today)
    if (near !== "") return strings.t("day." + near)
    var sameYear = key.slice(0, 4) === today.slice(0, 4)
    return Model.parseKey(key).toLocaleDateString(formatLocale, sameYear ? "ddd d MMM" : "d MMM yyyy")
  }

  function applyStore(raw) {
    var store = Model.parseStore(raw)
    broken = store.failed
    tasks = store.tasks
    canRestore = store.canRestore
    if (!canRestore) deletedTitle = ""
  }

  // Commands run one at a time, in the order they were asked for.
  property var _queue: []
  function run(args) {
    _queue = _queue.concat([args])
    _next()
  }
  function _next() {
    if (actionProcess.running || _queue.length === 0) return
    var args = _queue[0]
    _queue = _queue.slice(1)
    actionProcess.command = program.concat(args)
    actionProcess.running = true
  }

  function taskById(id) {
    for (var i = 0; i < tasks.length; i++) if (tasks[i].id === id) return tasks[i]
    return null
  }

  function add(title) {
    var clean = Model.cleanTitle(title)
    if (clean === "") return false
    deletedTitle = ""
    // "--" ends the options, so a title that starts with a dash stays a title.
    run(["add", "--due", newDue === "" ? "none" : newDue, "--", clean])
    return true
  }

  function toggleDone(id) {
    var task = taskById(id)
    if (!task) return
    deletedTitle = ""
    run([task.done ? "undone" : "done", id])
  }

  function remove(id) {
    var task = taskById(id)
    if (!task) return
    deletedTitle = task.title
    run(["delete", id])
  }

  function restore() {
    deletedTitle = ""
    run(["restore"])
  }

  // The window that is open comes forward; otherwise one is started. The
  // panel closes first: it holds the keyboard, and a window that comes up
  // without it stays behind a fullscreen app.
  function openApp() {
    root.close()
    Quickshell.execDetached(["sh", "-c",
      "PATH=\"$HOME/.local/bin:$PATH\"; hyprctl clients -j 2>/dev/null | grep -q '\"class\": \"makase\"' && hyprctl dispatch 'hl.dsp.focus({ window = \"class:makase\" })' >/dev/null 2>&1 || exec makase"])
  }

  function setDue(key) {
    newDue = key
    showMonth(key)
  }

  function showMonth(key) {
    var date = Model.parseKey(key || today)
    viewYear = date.getFullYear()
    viewMonth = date.getMonth()
  }

  function stepMonth(by) {
    var next = Model.stepMonth(viewYear, viewMonth, by)
    viewYear = next.year
    viewMonth = next.month
  }

  function togglePicker() {
    pickerOpen = !pickerOpen
    if (pickerOpen) showMonth(newDue)
  }

  function toggleExpanded(id) { expandedId = expandedId === id ? "" : id }

  function hasCursorAt(id) { return cursorActive && cursorId === id }

  function setCursor(index) {
    if (ids.length === 0) return
    cursorActive = true
    cursorIndex = Math.max(0, Math.min(ids.length - 1, index))
  }

  function setCursorId(id) {
    var index = ids.indexOf(id)
    if (index >= 0) setCursor(index)
  }

  // With the calendar open the arrows walk its days; otherwise the tasks.
  function moveCursor(dx, dy) {
    if (pickerOpen) {
      setDue(Model.addDays(newDue || today, dx + dy * 7))
      return
    }
    if (dy === 0) {
      // Right opens the title under the cursor in full, Left folds it.
      if (cursorId !== "") expandedId = dx > 0 ? cursorId : ""
      return
    }
    if (!cursorActive) setCursor(dy > 0 ? 0 : ids.length - 1)
    else setCursor(cursorIndex + dy)
  }

  function activateCursor() {
    if (pickerOpen) {
      if (newDue === "") newDue = today
      pickerOpen = false
      focusField()
    } else if (cursorId !== "") {
      toggleDone(cursorId)
    }
  }

  function focusField() { if (content) content.focusField() }
  function focusList() { if (content) content.forceActiveFocus() }

  implicitWidth: button.implicitWidth
  implicitHeight: button.implicitHeight

  onIdsChanged: {
    if (cursorIndex >= ids.length) cursorIndex = Math.max(0, ids.length - 1)
    if (ids.length === 0) cursorActive = false
  }

  onOpenedChanged: if (opened) {
    now = Date.now()
    cursorActive = false
    cursorIndex = 0
    expandedId = ""
    pickerOpen = false
    newDue = ""
    problem = ""
    storeFile.reload()
  }

  FileView {
    id: storeFile
    path: root.storePath
    watchChanges: true
    printErrors: false
    onLoaded: root.applyStore(text())
    onFileChanged: reload()
    // No file yet is an empty list.
    onLoadFailed: root.applyStore("")
  }

  // A safety net behind the file watch, and the turn of the day.
  Timer {
    interval: root.opened ? 5000 : 60000
    running: true
    repeat: true
    onTriggered: {
      root.now = Date.now()
      storeFile.reload()
    }
  }

  Process {
    id: actionProcess
    stdout: StdioCollector { waitForEnd: true }
    stderr: StdioCollector { id: actionErrors; waitForEnd: true }
    onExited: function(exitCode) {
      // The shell answers 127 when it cannot find the program.
      root.missing = exitCode === 127
      root.problem = exitCode !== 0 && exitCode !== 127 ? String(actionErrors.text).trim() : ""
      storeFile.reload()
      root._next()
    }
  }

  ShellIpc {
    target: root.ipcTarget
    function open(): void { root.open() }
    function close(): void { root.close() }
    function toggle(): void { root.toggle() }
    function status(): string {
      if (root.missing) return "missing"
      if (root.broken) return "broken"
      return root.counts.open + " to do, " + root.counts.overdue + " overdue, " + root.counts.today + " today"
    }
  }

  BarIconButton {
    id: button
    anchors.fill: parent
    bar: root.bar
    iconComponent: Component {
      Item {
        Mark {
          id: barMark
          x: (parent.width - width) / 2
          y: (parent.height - height) / 2
          size: button.iconSize
          color: root.barForeground
        }
        // The bar measures a shape by its path, not by its strokes. This box
        // tells it what the mark really covers, so it is centered and sized
        // like the icons beside it.
        Rectangle {
          x: barMark.x + barMark.ink.x
          y: barMark.y + barMark.ink.y
          width: barMark.ink.width
          height: barMark.ink.height
          color: "transparent"
        }
      }
    }
    labelText: root.dueCount > 0 ? Commons.I18n.formatNumber(root.dueCount) : ""
    active: root.missing || root.broken
    onPressed: function(buttonCode) {
      if (buttonCode === Qt.MiddleButton) root.openApp()
      else root.toggle()
    }
  }

  KeyboardPanel {
    id: panel
    anchorItem: button
    owner: root
    bar: root.bar
    open: root.opened
    // Open and type: the line to add a task has the keys first.
    focusTarget: panel.loadedContent ? panel.loadedContent.field : null
    contentWidth: panel.fittedContentWidth(Style.space(620))
    contentHeight: panel.fittedContentHeight(panel.loadedContentHeight, Style.space(680))

    content: PanelKeyCatcher {
      id: keys
      property alias field: titleField
      function focusField() { titleField.forceActiveFocus() }
      // The first open builds this content after the panel asked for the
      // focus, so it takes the focus itself once.
      Component.onCompleted: Qt.callLater(focusField)

      implicitHeight: column.implicitHeight
      anchors.fill: parent
      blocked: titleField.activeFocus
      onMoveRequested: function(dx, dy) { root.moveCursor(dx, dy) }
      onActivateRequested: root.activateCursor()
      onDeleteRequested: if (!root.pickerOpen && root.cursorId !== "") root.remove(root.cursorId)
      onCloseRequested: {
        if (root.pickerOpen) root.pickerOpen = false
        else root.close()
      }
      onTabRequested: function(direction) { root.switchPanel(direction) }
      onTextKey: function(t) {
        if (t === "a" || t === "A" || t === "n" || t === "N") titleField.forceActiveFocus()
        else if (t === "d" || t === "D") root.togglePicker()
        else if (t === "o" || t === "O") root.openApp()
        else if ((t === "u" || t === "U") && root.canRestore) root.restore()
      }

      Flickable {
        id: panelFlick
        anchors.fill: parent
        contentWidth: width
        contentHeight: column.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        flickableDirection: Flickable.VerticalFlick
        interactive: contentHeight > height
        ScrollBar.vertical: ScrollBar { id: scroll; policy: ScrollBar.AsNeeded }

        Column {
          id: column
          // Leave the scrollbar its own strip, so it never lies over the text.
          width: panelFlick.width - (panelFlick.interactive ? scroll.width + Style.space(8) : 0)
          spacing: Style.space(12)

          Item {
            id: header
            width: parent.width
            implicitHeight: hero.implicitHeight
            // The hero's trailingControl resolves `root` to PanelHero, so it
            // reaches panel state through this item instead.
            readonly property string openGlyph: Model.GLYPHS.open
            readonly property string openTip: strings.t("open")
            function openApp() { root.openApp() }

            PanelHero {
              id: hero
              width: parent.width
              title: strings.t("title")
              meta: root.metaText
              foreground: root.foreground
              fontFamily: root.fontFamily
              iconOpacity: root.counts.open > 0 ? 1.0 : 0.5
              iconComponent: Component {
                Mark {
                  size: Style.font.display
                  color: hero.foreground
                }
              }

              trailingControl: Component {
                PanelActionButton {
                  iconText: header.openGlyph
                  tooltipText: header.openTip
                  foreground: hero.foreground
                  fontFamily: hero.fontFamily
                  onClicked: header.openApp()
                }
              }
            }
          }

          PanelSeparator { foreground: root.foreground }

          // Quick add: the title, its date, and the button that adds it.
          RowLayout {
            width: parent.width
            spacing: Style.spacing.controlGap

            TextField {
              id: titleField
              Layout.fillWidth: true
              foreground: root.foreground
              font.family: root.fontFamily
              placeholderText: strings.t("add.placeholder")
              maximumLength: Model.MAX_TITLE
              // Enter adds and keeps the keys here, to add several in a row.
              onAccepted: if (root.add(text)) text = ""
              // Escape closes an empty line, and otherwise hands the keys to
              // the list; Down goes to the list.
              Keys.onEscapePressed: {
                if (root.pickerOpen) root.pickerOpen = false
                else if (text === "") root.close()
                else keys.forceActiveFocus()
              }
              Keys.onDownPressed: { keys.forceActiveFocus(); root.setCursor(0) }
            }

            Button {
              Layout.fillHeight: true
              iconText: Model.GLYPHS.calendar
              text: root.newDue === "" ? strings.t("day.none") : root.dueLabel(root.newDue)
              tooltipText: strings.t("add.date")
              bordered: true
              selected: root.pickerOpen
              foreground: root.foreground
              fontFamily: root.fontFamily
              onClicked: root.togglePicker()
            }

            PanelActionButton {
              size: titleField.height
              bordered: true
              enabled: titleField.text.trim() !== ""
              iconText: Model.GLYPHS.plus
              tooltipText: strings.t("add")
              foreground: root.foreground
              fontFamily: root.fontFamily
              onClicked: if (root.add(titleField.text)) titleField.text = ""
            }
          }

          // The date picker: three quick choices, then a month.
          Column {
            id: picker
            visible: root.pickerOpen
            width: parent.width
            spacing: Style.space(6)
            readonly property real cell: Math.floor(width / 7)

            Row {
              spacing: Style.spacing.controlGap

              Button {
                text: strings.t("day.none")
                selected: root.newDue === ""
                foreground: root.foreground
                fontFamily: root.fontFamily
                onClicked: { root.newDue = ""; root.pickerOpen = false; titleField.forceActiveFocus() }
              }
              Button {
                text: strings.t("day.today")
                selected: root.newDue === root.today
                foreground: root.foreground
                fontFamily: root.fontFamily
                onClicked: { root.setDue(root.today); root.pickerOpen = false; titleField.forceActiveFocus() }
              }
              Button {
                text: strings.t("day.tomorrow")
                selected: root.newDue === root.tomorrow
                foreground: root.foreground
                fontFamily: root.fontFamily
                onClicked: { root.setDue(root.tomorrow); root.pickerOpen = false; titleField.forceActiveFocus() }
              }
            }

            Item {
              width: parent.width
              implicitHeight: monthTitle.implicitHeight + Style.space(10)

              PanelActionButton {
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                iconText: Model.GLYPHS.previous
                foreground: root.foreground
                fontFamily: root.fontFamily
                onClicked: root.stepMonth(-1)
              }
              Text {
                id: monthTitle
                textFormat: Text.PlainText
                anchors.centerIn: parent
                text: root.formatLocale.standaloneMonthName(root.viewMonth) + " " + root.viewYear
                color: root.foreground
                font.family: root.fontFamily
                font.pixelSize: Style.font.body
                font.bold: true
                font.capitalization: Font.Capitalize
              }
              PanelActionButton {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                iconText: Model.GLYPHS.next
                foreground: root.foreground
                fontFamily: root.fontFamily
                onClicked: root.stepMonth(1)
              }
            }

            Row {
              Repeater {
                model: Model.weekdays(root.weekStart)
                Text {
                  required property int modelData
                  textFormat: Text.PlainText
                  width: picker.cell
                  horizontalAlignment: Text.AlignHCenter
                  text: root.formatLocale.standaloneDayName(modelData, Locale.ShortFormat)
                  color: root.dim
                  font.family: root.fontFamily
                  font.pixelSize: Style.font.caption
                  elide: Text.ElideRight
                }
              }
            }

            Repeater {
              model: root.weeks
              Row {
                id: weekRow
                required property var modelData
                Repeater {
                  model: weekRow.modelData
                  Button {
                    required property var modelData
                    width: picker.cell
                    text: modelData.day
                    selected: modelData.key === root.newDue
                    bordered: modelData.key === root.today
                    opacity: modelData.inMonth ? 1.0 : 0.4
                    foreground: root.foreground
                    fontFamily: root.fontFamily
                    onClicked: { root.setDue(modelData.key); root.pickerOpen = false; titleField.forceActiveFocus() }
                  }
                }
              }
            }

            PanelSeparator { foreground: root.foreground }
          }

          Text {
            textFormat: Text.PlainText
            visible: root.missing || root.broken || root.problem !== ""
            width: parent.width
            text: root.missing ? strings.t("missing") : root.broken ? strings.t("broken") : root.problem
            color: root.urgent
            font.family: root.fontFamily
            font.pixelSize: Style.font.bodySmall
            wrapMode: Text.WordWrap
          }

          Text {
            textFormat: Text.PlainText
            visible: root.rows.length === 0 && !root.broken
            width: parent.width
            text: strings.t("empty")
            color: root.dim
            font.family: root.fontFamily
            font.pixelSize: Style.font.body
            wrapMode: Text.WordWrap
          }

          // The list: a heading for each group of dates, then its tasks.
          // Rows follow the count, not the list itself, so the row under the
          // pointer is not rebuilt at every read of the file.
          Column {
            visible: root.rows.length > 0
            width: parent.width
            spacing: Style.space(2)

            Repeater {
              model: root.rows.length

              Item {
                id: slot
                required property int index
                readonly property var entry: root.rows[index] || ({})
                readonly property var task: entry.task || null
                width: column.width
                implicitHeight: task ? taskRow.implicitHeight : headingText.implicitHeight + Style.space(index === 0 ? 4 : 16)

                Text {
                  id: headingText
                  textFormat: Text.PlainText
                  visible: slot.task === null
                  anchors.left: parent.left
                  anchors.bottom: parent.bottom
                  anchors.bottomMargin: Style.space(4)
                  text: slot.entry.heading ? strings.t("section." + slot.entry.heading) : ""
                  color: slot.entry.heading === "overdue" ? root.urgent : root.dim
                  font.family: root.fontFamily
                  font.pixelSize: Style.font.body
                }

                Text {
                  textFormat: Text.PlainText
                  visible: slot.task === null
                  // Ends where the dates of the rows end.
                  anchors.right: parent.right
                  anchors.rightMargin: Style.space(39)
                  anchors.bottom: parent.bottom
                  anchors.bottomMargin: Style.space(4)
                  text: slot.entry.count ? Commons.I18n.formatNumber(slot.entry.count) : ""
                  color: root.dim
                  font.family: root.fontFamily
                  font.pixelSize: Style.font.bodySmall
                }

                TaskRow {
                  id: taskRow
                  visible: slot.task !== null
                  width: parent.width
                  task: slot.task || ({})
                }
              }
            }
          }

          // A delete can be taken back until the next change.
          RowLayout {
            visible: root.deletedTitle !== "" && root.canRestore
            width: parent.width
            spacing: Style.space(8)

            Text {
              textFormat: Text.PlainText
              Layout.fillWidth: true
              text: strings.t("deleted").replace("%1", root.deletedTitle)
              color: root.dim
              font.family: root.fontFamily
              font.pixelSize: Style.font.bodySmall
              elide: Text.ElideRight
            }

            Button {
              text: strings.t("undo")
              bordered: true
              foreground: root.foreground
              fontFamily: root.fontFamily
              onClicked: root.restore()
            }
          }

          Text {
            textFormat: Text.PlainText
            width: parent.width
            text: strings.t("keys")
            color: root.dim
            font.family: root.fontFamily
            font.pixelSize: Style.font.caption
            wrapMode: Text.WordWrap
          }
        }
      }
    }
  }

  // One task: the tick, the title, its period and date, and the cross that
  // deletes it. A click on the tick marks it done; a click anywhere else on
  // the row shows the whole title, which otherwise keeps to two lines.
  component TaskRow: CursorSurface {
    id: row
    property var task: ({})
    readonly property bool overdue: Model.bucket(task, root.today) === "overdue"
    readonly property bool expanded: root.expandedId !== "" && root.expandedId === task.id
    // The height of the first line: everything beside the title is centered
    // on it, so a title of several lines keeps its tick and date at the top.
    readonly property real head: Math.max(titleMetrics.height, removeButton.height)
    function headMargin(item) { return Math.round((head - item.implicitHeight) / 2) }

    FontMetrics { id: titleMetrics; font: titleText.font }

    hasCursor: root.hasCursorAt(task.id || "")
    foreground: root.foreground
    implicitHeight: Math.max(Style.space(34), rowLayout.implicitHeight + Style.space(10))

    MouseArea {
      anchors.fill: parent
      hoverEnabled: true
      cursorShape: Qt.PointingHandCursor
      onEntered: root.setCursorId(row.task.id || "")
      onClicked: root.toggleExpanded(row.task.id || "")
    }

    RowLayout {
      id: rowLayout
      anchors.left: parent.left
      anchors.right: parent.right
      anchors.verticalCenter: parent.verticalCenter
      anchors.leftMargin: Style.space(10)
      anchors.rightMargin: Style.space(6)
      spacing: Style.space(10)

      Text {
        id: tick
        textFormat: Text.PlainText
        Layout.alignment: Qt.AlignTop
        Layout.topMargin: row.headMargin(tick)
        text: row.task.done ? Model.GLYPHS.checked : Model.GLYPHS.unchecked
        color: row.task.done ? root.dim : root.foreground
        font.family: root.fontFamily
        font.pixelSize: Style.font.icon

        // The only place a click marks the task done; wider than the glyph,
        // so it is easy to hit.
        MouseArea {
          anchors.fill: parent
          anchors.margins: -Style.space(8)
          cursorShape: Qt.PointingHandCursor
          onClicked: root.toggleDone(row.task.id || "")
        }
      }

      Text {
        textFormat: Text.PlainText
        id: titleText
        Layout.fillWidth: true
        Layout.alignment: Qt.AlignTop
        Layout.topMargin: Math.round((row.head - titleMetrics.height) / 2)
        text: row.task.title || ""
        color: row.task.done ? root.dim : root.foreground
        font.family: root.fontFamily
        font.pixelSize: Style.font.body
        font.bold: !row.task.done
        font.strikeout: row.task.done === true
        wrapMode: Text.Wrap
        maximumLineCount: row.expanded ? 1000 : 2
        elide: Text.ElideRight
      }

      Text {
        textFormat: Text.PlainText
        id: folderText
        visible: text !== ""
        Layout.alignment: Qt.AlignTop
        Layout.topMargin: row.headMargin(folderText)
        Layout.maximumWidth: Style.space(110)
        text: row.task.folderName || ""
        color: root.dim
        font.family: root.fontFamily
        font.pixelSize: Style.font.caption
        elide: Text.ElideRight
      }

      Text {
        textFormat: Text.PlainText
        id: repeatText
        visible: (row.task.repeat || "") !== ""
        Layout.alignment: Qt.AlignTop
        Layout.topMargin: row.headMargin(repeatText)
        text: Model.GLYPHS.repeat + " " + (row.task.repeat ? strings.t("repeat." + row.task.repeat) : "")
        color: root.dim
        font.family: root.fontFamily
        font.pixelSize: Style.font.caption
      }

      Text {
        textFormat: Text.PlainText
        id: dueText
        visible: text !== ""
        Layout.alignment: Qt.AlignTop
        Layout.topMargin: row.headMargin(dueText)
        text: root.dueLabel(row.task.due || "")
        color: row.overdue ? root.urgent : row.task.done ? root.dim : root.foreground
        font.family: root.fontFamily
        font.pixelSize: Style.font.bodySmall
      }

      PanelActionButton {
        id: removeButton
        Layout.alignment: Qt.AlignTop
        iconText: Model.GLYPHS.remove
        tooltipText: strings.t("delete")
        foreground: root.foreground
        hoverColor: root.urgent
        fontFamily: root.fontFamily
        opacity: row.hasCursor ? 1.0 : 0.0
        onHovered: function(on) { if (on) root.setCursorId(row.task.id || "") }
        onClicked: root.remove(row.task.id || "")
      }
    }
  }
}
