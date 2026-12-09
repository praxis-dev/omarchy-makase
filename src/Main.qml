import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Dialogs
import QtQuick.Layouts
import "Model.js" as Model

ApplicationWindow {
    id: win
    width: 720
    height: 820
    minimumWidth: 520
    minimumHeight: 480
    visible: true
    title: "Makase"
    color: theme.background

    Material.theme: theme.dark ? Material.Dark : Material.Light
    Material.accent: theme.accent
    Material.foreground: theme.foreground
    Material.background: theme.background
    Material.roundedScale: theme.radius

    property bool helpVisible: false
    property bool calendarOpen: false
    // The task under the keyboard cursor, by id so it stays put when the
    // list changes under it.
    property string selectedId: ""
    // All text in the window is one size, 15 pixels as drawn; only the
    // symbols on buttons differ. With no zoom of the user's the window is
    // scaled so that text is the size of the text in Omarchy's bar and
    // panels; Ctrl + plus and minus count from there.
    readonly property real zoom: backend.zoom * theme.fontSize / 15

    // The task whose page is open; empty when none is.
    property string detailId: ""
    property bool detailCalendarOpen: false
    property string formDue: ""
    property string formRepeat: ""
    property string formFolder: ""
    property string formAgent: ""
    property bool justDeleted: false
    property bool settingsVisible: false
    // The list to pick from that is open: "folder", "agent" or "" for none.
    property string picker: ""
    property int pickerIndex: 0
    // The task the open list is for; "" when it is for the form.
    property string pickerTaskId: ""

    readonly property string today: backend.today
    readonly property string tomorrow: Model.addDays(today, 1)
    readonly property var sections: Model.sections(backend.tasks, today)
    readonly property var rows: Model.rows(sections)
    readonly property var ids: Model.taskIds(sections)
    readonly property var counts: Model.counts(backend.tasks, today)
    readonly property var current: {
        for (const task of backend.tasks)
            if (task.id === selectedId)
                return task
        return null
    }
    readonly property bool typing: input.activeFocus
    // The task whose title is shown in full; the others keep to two lines.
    property string expandedId: ""
    function toggleExpanded(task) {
        if (task)
            expandedId = expandedId === task.id ? "" : task.id
    }
    // The keys of the list are off while something else has them.
    readonly property bool busy: typing || picker !== "" || settingsVisible || detailId !== ""
    readonly property var detail: taskById(detailId)

    onDetailChanged: if (detailId !== "" && detail === null) detailId = ""

    function projectAt(path) {
        for (const project of backend.projects)
            if (project.path === path)
                return project
        return null
    }

    function folderName(path) {
        return path === "" ? "" : path.slice(path.lastIndexOf("/") + 1)
    }

    readonly property var formProject: projectAt(formFolder)

    // What the open list offers, narrowed to what was typed.
    readonly property var pickerEntries: {
        translator.language
        const list = []
        if (picker === "folder") {
            list.push({ value: "", label: qsTr("No folder"), detail: "" })
            for (const project of backend.projects)
                list.push({ value: project.path, label: project.name, detail: project.remote || qsTr("No remote") })
        } else if (picker === "agent") {
            list.push({ value: "", label: qsTr("No agent"), detail: "" })
            for (const agent of backend.agents)
                list.push({ value: agent.id, label: agent.name, detail: agent.id })
        }
        const needle = pickerField.text.trim().toLowerCase()
        const found = needle === "" ? list : list.filter(entry => entry.value !== "" && entry.label.toLowerCase().indexOf(needle) >= 0)
        if (picker === "folder")
            found.push({ value: "+", label: qsTr("+ Folder…"), detail: "" })
        return found
    }

    // For a task, the pick is saved to it at once; with no task it goes to
    // the form.
    function openPicker(which, task) {
        calendarOpen = false
        backend.rescan()
        pickerField.text = ""
        pickerTaskId = task ? task.id : ""
        picker = which
        const now = task ? (which === "folder" ? task.folder : task.agent)
                         : (which === "folder" ? formFolder : formAgent)
        pickerIndex = Math.max(0, pickerEntries.findIndex(entry => entry.value === now))
        pickerField.forceActiveFocus()
    }

    function closePicker() {
        picker = ""
        if (detailId !== "")
            detailKeys.forceActiveFocus()
        else if (pickerTaskId !== "")
            keys.forceActiveFocus()
        else
            input.forceActiveFocus()
    }

    function taskById(id) {
        for (const task of backend.tasks)
            if (task.id === id)
                return task
        return null
    }

    function setFolder(taskId, folder) {
        const task = taskById(taskId)
        if (task)
            backend.assign(taskId, folder, task.agent)
    }

    // A task's page: everything about it, each change saved as it is made.
    function openDetail(task) {
        if (!task)
            return
        calendarOpen = false
        detailCalendarOpen = false
        selectedId = task.id
        detailId = task.id
        detailTitle.text = task.title
        detailInstruction.text = task.instruction
        detailNote.text = ""
        backend.rescan()
        detailKeys.forceActiveFocus()
    }

    // Saves what was typed into the title and the instruction, with the
    // given date and period when they change too.
    function saveDetail(due, repeat) {
        const task = detail
        if (!task)
            return
        const title = detailTitle.text.trim() || task.title
        const newDue = due === undefined ? task.due : due
        const newRepeat = repeat === undefined ? task.repeat : repeat
        if (title !== task.title || newDue !== task.due || newRepeat !== task.repeat)
            backend.edit(task.id, title, newDue, newRepeat)
        if (detailInstruction.text.trim() !== task.instruction)
            backend.setInstruction(task.id, detailInstruction.text)
    }

    function closeDetail() {
        saveDetail()
        detailId = ""
        detailCalendarOpen = false
        keys.forceActiveFocus()
    }

    function addNote() {
        if (detailNote.text.trim() === "" || !detail)
            return
        backend.addNote(detail.id, detailNote.text)
        detailNote.text = ""
    }

    function logWho(by) {
        translator.language
        if (by === "you")
            return qsTr("You")
        if (by === "makase")
            return "Makase"
        return backend.agentName(by)
    }

    function logTime(at) {
        translator.language
        const sameYear = at.getFullYear() === Model.parseKey(today).getFullYear()
        return at.toLocaleString(Qt.locale(), sameYear ? "d MMM HH:mm" : "d MMM yyyy HH:mm")
    }

    function pick(entry) {
        if (!entry)
            return
        if (entry.value === "+") {
            picker = ""
            folderDialog.taskId = pickerTaskId
            askFolder("task")
            return
        }
        const task = taskById(pickerTaskId)
        if (task && picker === "folder") {
            setFolder(task.id, entry.value)
        } else if (task) {
            backend.assign(task.id, task.folder, entry.value)
        } else if (picker === "folder") {
            formFolder = entry.value
        } else {
            formAgent = entry.value
        }
        closePicker()
    }

    function askFolder(purpose) {
        folderDialog.purpose = purpose
        folderDialog.open()
    }

    function start(task) {
        if (!task || task.agent === "")
            return
        if (detailId === task.id)
            saveDetail()
        backend.start(task.id)
    }

    function closeOverlays() {
        if (picker !== "")
            closePicker()
        else if (detailId !== "")
            closeDetail()
        else if (settingsVisible)
            settingsVisible = false
        else
            helpVisible = false
    }

    FolderDialog {
        id: folderDialog
        // Where the picked folder goes: "task", "parent" or "project".
        property string purpose: ""
        // The task a "task" folder is for; "" when it is for the form.
        property string taskId: ""
        onAccepted: {
            const folder = String(selectedFolder)
            if (purpose === "parent") {
                backend.addParent(folder)
            } else {
                const path = backend.addFolder(folder)
                if (purpose === "task" && path !== "" && taskId !== "")
                    win.setFolder(taskId, path)
                else if (purpose === "task" && path !== "")
                    win.formFolder = path
            }
        }
    }

    onIdsChanged: if (selectedId !== "" && ids.indexOf(selectedId) < 0) selectedId = ""

    function dueLabel(key) {
        // Read so that the text follows a language switch.
        translator.language
        if (!key)
            return ""
        const near = Model.relativeDay(key, today)
        if (near === "today")
            return qsTr("Today")
        if (near === "tomorrow")
            return qsTr("Tomorrow")
        if (near === "yesterday")
            return qsTr("Yesterday")
        const sameYear = key.slice(0, 4) === today.slice(0, 4)
        return Model.parseKey(key).toLocaleDateString(Qt.locale(), sameYear ? "ddd d MMM" : "d MMM yyyy")
    }

    function repeatLabel(repeat) {
        if (repeat === "daily")
            return qsTr("Every day")
        if (repeat === "weekly")
            return qsTr("Every week")
        if (repeat === "monthly")
            return qsTr("Every month")
        if (repeat === "yearly")
            return qsTr("Every year")
        return qsTr("Once")
    }

    function heading(bucket) {
        if (bucket === "overdue")
            return qsTr("Overdue")
        if (bucket === "today")
            return qsTr("Today")
        if (bucket === "upcoming")
            return qsTr("Upcoming")
        if (bucket === "someday")
            return qsTr("No date")
        return qsTr("Done")
    }

    readonly property string metaText: {
        translator.language
        if (counts.open === 0)
            return qsTr("Nothing to do")
        const open = qsTr("%n to do", "", counts.open)
        return counts.overdue > 0 ? qsTr("%1 · %2").arg(open).arg(qsTr("%n overdue", "", counts.overdue)) : open
    }

    function clearForm() {
        input.text = ""
        formDue = ""
        formRepeat = ""
        formFolder = ""
        formAgent = ""
        calendarOpen = false
    }

    function submit() {
        const title = input.text.trim()
        if (title === "")
            return
        justDeleted = false
        // The field keeps the focus, the date, the folder and the agent, to
        // add several in a row.
        const id = backend.add(title, formDue, formRepeat, formFolder, formAgent)
        if (id !== "")
            selectedId = id
        input.text = ""
    }

    // Escape leaves the field.
    function leaveForm() {
        calendarOpen = false
        keys.forceActiveFocus()
    }

    function toggleCalendar() {
        calendarOpen = !calendarOpen
        if (calendarOpen)
            calendar.show(formDue)
    }

    function move(by) {
        if (ids.length === 0)
            return
        const index = ids.indexOf(selectedId)
        selectedId = ids[index < 0 ? (by > 0 ? 0 : ids.length - 1) : Math.max(0, Math.min(ids.length - 1, index + by))]
        keys.forceActiveFocus()
        reveal()
    }

    // Scrolls the list so the selected row is in view.
    function reveal() {
        for (let i = 0; i < rows.length; i++) {
            if (!rows[i].task || rows[i].task.id !== selectedId)
                continue
            const item = rowRepeater.itemAt(i)
            if (!item)
                return
            if (item.y < flick.contentY)
                flick.contentY = Math.max(0, item.y - 36)
            else if (item.y + item.height > flick.contentY + flick.height)
                flick.contentY = item.y + item.height - flick.height
            return
        }
    }

    function toggleDone(task) {
        if (!task)
            return
        justDeleted = false
        backend.setDone(task.id, !task.done)
    }

    function remove(task) {
        if (!task)
            return
        // The cursor moves to the row that takes the deleted one's place.
        const index = ids.indexOf(task.id)
        const next = ids[index + 1] || ids[index - 1] || ""
        if (detailId === task.id)
            detailId = ""
        backend.remove(task.id)
        if (selectedId === task.id || selectedId === "")
            selectedId = next
        justDeleted = true
    }

    function restore() {
        if (!backend.canRestore)
            return
        backend.restore()
        justDeleted = false
    }

    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; enabled: !win.busy; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Escape"; context: Qt.ApplicationShortcut; enabled: win.helpVisible || win.settingsVisible || win.picker !== "" || win.detailId !== ""; onActivated: win.closeOverlays() }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; enabled: !win.busy; onActivated: Qt.quit() }
    Shortcut { sequence: "N"; context: Qt.ApplicationShortcut; enabled: !win.busy; onActivated: { win.clearForm(); input.forceActiveFocus() } }
    Shortcut { sequence: "Space"; context: Qt.ApplicationShortcut; enabled: !win.busy; onActivated: win.toggleDone(win.current) }
    Shortcut { sequences: ["E", "Return", "Enter"]; context: Qt.ApplicationShortcut; enabled: !win.busy; onActivated: win.openDetail(win.current) }
    Shortcut { sequences: ["D", "Delete"]; context: Qt.ApplicationShortcut; enabled: !win.busy; onActivated: win.remove(win.current) }
    Shortcut { sequences: [StandardKey.Undo]; context: Qt.ApplicationShortcut; enabled: !win.busy; onActivated: win.restore() }
    Shortcut { sequences: ["Down", "J"]; context: Qt.ApplicationShortcut; enabled: !win.busy; onActivated: win.move(1) }
    Shortcut { sequence: "F"; context: Qt.ApplicationShortcut; enabled: !win.busy && win.current !== null; onActivated: win.openPicker("folder", win.current) }
    Shortcut { sequence: "A"; context: Qt.ApplicationShortcut; enabled: !win.busy && win.current !== null; onActivated: win.openPicker("agent", win.current) }
    Shortcut { sequence: "S"; context: Qt.ApplicationShortcut; enabled: !win.busy; onActivated: win.start(win.current) }
    Shortcut { sequence: ","; context: Qt.ApplicationShortcut; enabled: !win.busy; onActivated: { backend.rescan(); win.settingsVisible = true } }
    // The size of everything in the window; it is kept for the next time.
    Shortcut { sequences: [StandardKey.ZoomIn, "Ctrl+="]; context: Qt.ApplicationShortcut; onActivated: backend.zoomBy(1) }
    Shortcut { sequences: [StandardKey.ZoomOut]; context: Qt.ApplicationShortcut; onActivated: backend.zoomBy(-1) }
    Shortcut { sequence: "Ctrl+0"; context: Qt.ApplicationShortcut; onActivated: backend.resetZoom() }
    Shortcut { sequences: ["Right", "L"]; context: Qt.ApplicationShortcut; enabled: !win.busy && win.current !== null; onActivated: win.expandedId = win.current.id }
    Shortcut { sequences: ["Left", "H"]; context: Qt.ApplicationShortcut; enabled: !win.busy; onActivated: win.expandedId = "" }
    Shortcut { sequences: ["Up", "K"]; context: Qt.ApplicationShortcut; enabled: !win.busy; onActivated: win.move(-1) }

    // A choice among a few: the picked one is boxed, the others are quiet.
    component Chip: Rectangle {
        id: chip
        property string text
        property bool selected: false
        signal clicked()

        implicitWidth: chipLabel.implicitWidth + 20
        implicitHeight: 28
        radius: Math.min(4, theme.radius)
        color: selected || chipHover.hovered ? theme.surface : "transparent"
        border.width: 1
        border.color: selected ? theme.dim : "transparent"

        Label {
            id: chipLabel
            anchors.centerIn: parent
            text: chip.text
            font.pixelSize: 15
            font.bold: chip.selected
            color: chip.selected ? theme.foreground : theme.dim
        }
        HoverHandler { id: chipHover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: chip.clicked() }
    }

    // A tick box, drawn rather than typed so it does not depend on the font.
    component Check: Rectangle {
        id: check
        property bool checked: false
        signal toggled()

        width: 18
        height: 18
        radius: Math.min(4, theme.radius)
        color: checked ? theme.dim : "transparent"
        border.width: 1
        border.color: checkHover.hovered ? theme.foreground : theme.dim

        Rectangle { visible: check.checked; x: 3.5; y: 9; width: 6; height: 2; rotation: 45; color: theme.background }
        Rectangle { visible: check.checked; x: 6; y: 8; width: 10; height: 2; rotation: -50; color: theme.background }

        HoverHandler { id: checkHover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: check.toggled() }
    }

    component Hairline: Rectangle {
        Layout.fillWidth: true
        height: 1
        color: theme.line
    }

    // The rows of the form wrap when the window is narrow or the zoom large.
    component FormLabel: Label {
        width: 72
        height: 28
        verticalAlignment: Text.AlignVCenter
        font.pixelSize: 15
        color: theme.dim
    }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        id: keys
        // Drawn at the window's size divided by the zoom and then scaled up
        // by it, so everything grows together and still fills the window.
        width: win.contentItem.width / win.zoom
        height: win.contentItem.height / win.zoom
        scale: win.zoom
        transformOrigin: Item.TopLeft
        focus: true
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        // A click on empty space takes the keys back from the text field.
        TapHandler { onTapped: keys.forceActiveFocus() }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 24
            anchors.bottomMargin: 14
            spacing: 14

            // Header: the mark, the name, and the count in capitals.
            RowLayout {
                Layout.fillWidth: true
                spacing: 14

                // The same mark as in the bar and the panel.
                Mark {
                    size: 34
                    color: theme.foreground
                    opacity: win.counts.open > 0 ? 1 : 0.5
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Label { text: "Makase"; font.pixelSize: 15; font.bold: true }
                    Label {
                        text: win.metaText
                        font.pixelSize: 15
                        font.capitalization: Font.AllUppercase
                        font.letterSpacing: 1.5
                        color: theme.dim
                    }
                }
            }

            Hairline {}

            // The form: one line to type in, then the date and the period.
            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Rectangle {
                    Layout.fillWidth: true
                    height: 40
                    radius: theme.radius
                    color: input.activeFocus ? theme.surface : "transparent"
                    border.width: 1
                    border.color: input.activeFocus ? theme.dim : theme.line

                    TextInput {
                        id: input
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        verticalAlignment: TextInput.AlignVCenter
                        color: theme.foreground
                        font.pixelSize: 15
                        clip: true
                        selectByMouse: true
                        maximumLength: Model.MAX_TITLE
                        selectionColor: theme.accent
                        selectedTextColor: theme.accentForeground
                        onAccepted: win.submit()
                        Keys.onEscapePressed: win.leaveForm()
                    }

                    Label {
                        anchors.fill: input
                        verticalAlignment: Text.AlignVCenter
                        visible: input.text === ""
                        text: qsTr("New task")
                        font.pixelSize: 15
                        color: theme.dim
                        elide: Text.ElideRight
                    }
                }

                Rectangle {
                    id: addButton
                    readonly property bool ready: input.text.trim() !== ""
                    implicitWidth: addLabel.implicitWidth + 28
                    height: 40
                    radius: theme.radius
                    color: addHover.hovered && ready ? theme.surface : "transparent"
                    border.width: 1
                    border.color: ready ? theme.foreground : theme.line

                    Label {
                        id: addLabel
                        anchors.centerIn: parent
                        text: qsTr("Add")
                        font.pixelSize: 15
                        font.bold: true
                        color: addButton.ready ? theme.foreground : theme.dim
                    }
                    HoverHandler { id: addHover; cursorShape: addButton.ready ? Qt.PointingHandCursor : Qt.ArrowCursor }
                    TapHandler { onTapped: win.submit() }
                }
            }

            Flow {
                Layout.fillWidth: true
                spacing: 4

                FormLabel { text: qsTr("Due") }
                Chip { text: qsTr("No date"); selected: win.formDue === ""; onClicked: { win.formDue = ""; win.calendarOpen = false } }
                Chip { text: qsTr("Today"); selected: win.formDue === win.today; onClicked: { win.formDue = win.today; win.calendarOpen = false } }
                Chip { text: qsTr("Tomorrow"); selected: win.formDue === win.tomorrow; onClicked: { win.formDue = win.tomorrow; win.calendarOpen = false } }
                Chip {
                    readonly property bool other: win.formDue !== "" && win.formDue !== win.today && win.formDue !== win.tomorrow
                    text: (other ? win.dueLabel(win.formDue) : qsTr("Pick a date")) + (win.calendarOpen ? "  ‹" : "  ›")
                    selected: other
                    onClicked: win.toggleCalendar()
                }
                Item { Layout.fillWidth: true }
            }

            DueCalendar {
                id: calendar
                visible: win.calendarOpen
                Layout.leftMargin: 76
                selected: win.formDue
                today: win.today
                onPicked: function(key) { win.formDue = key; win.calendarOpen = false }
            }

            Flow {
                Layout.fillWidth: true
                spacing: 4

                FormLabel { text: qsTr("Repeat") }
                Repeater {
                    model: Model.REPEATS
                    Chip {
                        required property string modelData
                        text: win.repeatLabel(modelData)
                        selected: win.formRepeat === modelData
                        onClicked: win.formRepeat = modelData
                    }
                }
                Item { Layout.fillWidth: true }
            }

            Flow {
                Layout.fillWidth: true
                spacing: 4

                FormLabel { text: qsTr("Folder") }
                Chip {
                    text: (win.formFolder !== "" ? win.folderName(win.formFolder) : qsTr("No folder")) + "  ›"
                    selected: win.formFolder !== ""
                    onClicked: win.openPicker("folder", null)
                }
                Label {
                    visible: win.formProject !== null && win.formProject.remote !== ""
                    leftPadding: 8
                    height: 28
                    width: Math.min(implicitWidth, 320)
                    verticalAlignment: Text.AlignVCenter
                    text: win.formProject ? win.formProject.remote : ""
                    textFormat: Text.PlainText
                    font.pixelSize: 15
                    color: theme.dim
                    elide: Text.ElideMiddle
                }
                Chip {
                    visible: win.formFolder !== "" && (win.formProject === null || win.formProject.remote === "")
                    text: backend.creating === win.formFolder ? qsTr("Creating the remote…") : qsTr("Create remote")
                    onClicked: backend.createRemote(win.formFolder)
                }
                Item { Layout.fillWidth: true }
            }

            Flow {
                Layout.fillWidth: true
                spacing: 4

                FormLabel { text: qsTr("Agent") }
                Chip {
                    text: (win.formAgent !== "" ? backend.agentName(win.formAgent) : qsTr("No agent")) + "  ›"
                    selected: win.formAgent !== ""
                    onClicked: win.openPicker("agent", null)
                }
                Item { Layout.fillWidth: true }
            }

            Hairline {}

            Label {
                visible: backend.notice !== ""
                Layout.fillWidth: true
                text: backend.notice
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                maximumLineCount: 4
                elide: Text.ElideRight
                font.pixelSize: 15
                color: theme.urgent
            }

            Label {
                visible: backend.problem !== ""
                Layout.fillWidth: true
                text: backend.problem
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                font.pixelSize: 15
                color: theme.urgent
            }

            Label {
                visible: win.rows.length === 0 && backend.problem === ""
                Layout.fillWidth: true
                text: qsTr("Nothing here yet. Press N, type a task and press Enter.")
                wrapMode: Text.WordWrap
                font.pixelSize: 15
                color: theme.dim
            }

            // The list: a heading for each group of dates, then its tasks.
            Flickable {
                id: flick
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: width
                contentHeight: list.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { id: scroll; policy: ScrollBar.AsNeeded }

                Column {
                    id: list
                    width: flick.width - (flick.contentHeight > flick.height ? scroll.width + 6 : 0)

                    // Rows follow the count, so a change to one task does not
                    // rebuild the list and throw the scroll position away.
                    Repeater {
                        id: rowRepeater
                        model: win.rows.length

                        Item {
                            id: row
                            required property int index
                            readonly property var entry: win.rows[index] || ({})
                            readonly property var task: entry.task || null
                            readonly property bool isSelected: task !== null && task.id === win.selectedId
                            width: list.width
                            readonly property bool expanded: task !== null && task.id === win.expandedId
                            // A title of several lines makes the row taller;
                            // everything beside it stays on the first line.
                            readonly property real head: 44
                            function headMargin(item) { return Math.round((head - (item.implicitHeight || item.height)) / 2) }
                            height: task ? Math.max(head, titleLabel.implicitHeight + head - titleMetrics.height) : (index === 0 ? 28 : 46)

                            FontMetrics { id: titleMetrics; font: titleLabel.font }

                            Label {
                                visible: row.task === null
                                anchors.left: parent.left
                                anchors.bottom: parent.bottom
                                anchors.bottomMargin: 8
                                text: win.heading(row.entry.heading || "")
                                font.pixelSize: 15
                                color: row.entry.heading === "overdue" ? theme.urgent : theme.dim
                            }

                            Label {
                                visible: row.task === null
                                // Ends where the dates of the rows end.
                                anchors.right: parent.right
                                anchors.rightMargin: 48
                                anchors.bottom: parent.bottom
                                anchors.bottomMargin: 8
                                text: row.entry.count || ""
                                font.pixelSize: 15
                                color: theme.dim
                            }

                            Rectangle {
                                visible: row.task !== null
                                anchors.fill: parent
                                radius: theme.radius
                                color: row.isSelected || rowHover.hovered ? theme.surface : "transparent"
                                border.width: row.isSelected ? 1 : 0
                                border.color: theme.dim

                                HoverHandler { id: rowHover }
                                TapHandler {
                                    onTapped: { win.selectedId = row.task.id; keys.forceActiveFocus() }
                                    onDoubleTapped: win.openDetail(row.task)
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 14
                                    anchors.rightMargin: 8
                                    spacing: 12

                                    Check {
                                        id: rowCheck
                                        Layout.alignment: Qt.AlignTop
                                        Layout.topMargin: row.headMargin(rowCheck)
                                        checked: row.task ? row.task.done : false
                                        onToggled: win.toggleDone(row.task)
                                    }

                                    // A click on the title shows all of
                                    // it, and a second one folds it again.
                                    Label {
                                        id: titleLabel
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 120
                                        Layout.alignment: Qt.AlignTop
                                        Layout.topMargin: Math.round((row.head - titleMetrics.height) / 2)
                                        wrapMode: Text.Wrap
                                        maximumLineCount: row.expanded ? 1000 : 2
                                        TapHandler { onTapped: win.toggleExpanded(row.task) }
                                        text: row.task ? row.task.title : ""
                                        textFormat: Text.PlainText
                                        font.pixelSize: 15
                                        font.bold: row.task !== null && !row.task.done
                                        font.strikeout: row.task !== null && row.task.done
                                        color: row.task && row.task.done ? theme.dim : theme.foreground
                                        elide: Text.ElideRight
                                    }

                                    // Left of the folder, so the dates of all
                                    // rows stay in one column.
                                    Rectangle {
                                        Layout.alignment: Qt.AlignTop
                                        Layout.topMargin: 8
                                        visible: row.task !== null && row.task.agent !== "" && !row.task.done
                                        width: 28
                                        height: 28
                                        radius: Math.min(4, theme.radius)
                                        color: startHover.hovered ? theme.line : "transparent"
                                        opacity: row.isSelected || rowHover.hovered ? 1 : 0

                                        Label {
                                            anchors.centerIn: parent
                                            text: "▸"
                                            font.pixelSize: 18
                                            color: startHover.hovered ? theme.foreground : theme.dim
                                        }
                                        HoverHandler { id: startHover; cursorShape: Qt.PointingHandCursor }
                                        TapHandler { onTapped: win.start(row.task) }
                                    }

                                    // The folder and the agent give way to
                                    // the title when the row is narrow.
                                    // A click on either changes it; a task
                                    // that has none offers to add one when
                                    // the row is pointed at or selected.
                                    Label {
                                        id: folderLabel
                                        Layout.alignment: Qt.AlignTop
                                        Layout.topMargin: row.headMargin(folderLabel)
                                        readonly property bool offer: row.task !== null && !row.task.done && (row.isSelected || rowHover.hovered)
                                        visible: text !== "" && row.width >= 500
                                        Layout.maximumWidth: 150
                                        text: !row.task ? "" : row.task.folderName !== "" ? row.task.folderName : offer ? qsTr("+ folder") : ""
                                        textFormat: Text.PlainText
                                        font.pixelSize: 15
                                        font.underline: folderHover.hovered
                                        color: folderHover.hovered ? theme.foreground : theme.dim
                                        elide: Text.ElideRight
                                        HoverHandler { id: folderHover; cursorShape: Qt.PointingHandCursor }
                                        TapHandler { onTapped: { win.selectedId = row.task.id; win.openPicker("folder", row.task) } }
                                    }

                                    Label {
                                        id: agentLabel
                                        Layout.alignment: Qt.AlignTop
                                        Layout.topMargin: row.headMargin(agentLabel)
                                        readonly property bool offer: row.task !== null && !row.task.done && (row.isSelected || rowHover.hovered)
                                        visible: text !== "" && row.width >= 500
                                        text: !row.task ? "" : row.task.agentName !== "" ? row.task.agentName : offer ? qsTr("+ agent") : ""
                                        textFormat: Text.PlainText
                                        font.pixelSize: 15
                                        font.underline: agentHover.hovered
                                        color: agentHover.hovered ? theme.foreground : theme.dim
                                        HoverHandler { id: agentHover; cursorShape: Qt.PointingHandCursor }
                                        TapHandler { onTapped: { win.selectedId = row.task.id; win.openPicker("agent", row.task) } }
                                    }

                                    Label {
                                        id: repeatText
                                        Layout.alignment: Qt.AlignTop
                                        Layout.topMargin: row.headMargin(repeatText)
                                        visible: row.task !== null && row.task.repeat !== ""
                                        text: row.task ? win.repeatLabel(row.task.repeat) : ""
                                        font.pixelSize: 15
                                        color: theme.dim
                                    }

                                    Label {
                                        id: dueText
                                        Layout.alignment: Qt.AlignTop
                                        Layout.topMargin: row.headMargin(dueText)
                                        visible: text !== ""
                                        text: row.task ? win.dueLabel(row.task.due) : ""
                                        font.pixelSize: 15
                                        color: row.task && row.task.bucket === "overdue" ? theme.urgent
                                             : row.task && row.task.done ? theme.dim : theme.foreground
                                    }

                                    Rectangle {
                                        Layout.alignment: Qt.AlignTop
                                        Layout.topMargin: 8
                                        width: 28
                                        height: 28
                                        radius: Math.min(4, theme.radius)
                                        color: removeHover.hovered ? theme.line : "transparent"
                                        opacity: row.isSelected || rowHover.hovered ? 1 : 0

                                        Label {
                                            anchors.centerIn: parent
                                            text: "×"
                                            font.pixelSize: 18
                                            color: removeHover.hovered ? theme.urgent : theme.dim
                                        }
                                        HoverHandler { id: removeHover; cursorShape: Qt.PointingHandCursor }
                                        TapHandler { onTapped: win.remove(row.task) }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Hairline {}

            RowLayout {
                Layout.fillWidth: true

                Label {
                    Layout.fillWidth: true
                    text: win.justDeleted && backend.canRestore ? qsTr("Deleted. Ctrl + Z puts it back.") : ""
                    font.pixelSize: 15
                    color: theme.dim
                    elide: Text.ElideRight
                }
                Label {
                    text: qsTr("Settings")
                    font.pixelSize: 15
                    color: settingsHover.hovered ? theme.foreground : theme.dim
                    HoverHandler { id: settingsHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: { backend.rescan(); win.settingsVisible = true } }
                }
                Label { text: "·"; font.pixelSize: 15; color: theme.dim }
                Label {
                    text: qsTr("? for the keys")
                    font.pixelSize: 15
                    color: theme.dim
                }
            }
        }

        // A task's page: its title, date, period, folder and agent, the
        // instruction for the agent, and the log of what was done.
        Rectangle {
            visible: win.detailId !== ""
            anchors.fill: parent
            color: Qt.rgba(theme.background.r, theme.background.g, theme.background.b, 0.92)

            TapHandler { onTapped: win.closeDetail() }

            Rectangle {
                id: detailKeys
                anchors.centerIn: parent
                width: Math.min(parent.width - 32, 680)
                height: parent.height - 32
                radius: theme.radius
                color: theme.background
                border.width: 1
                border.color: theme.dim

                // A click inside takes the keys from a text field, which
                // saves what was typed there.
                TapHandler { onTapped: detailKeys.forceActiveFocus() }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 20
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        Check {
                            checked: win.detail ? win.detail.done : false
                            onToggled: { win.saveDetail(); win.toggleDone(win.detail) }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            height: 38
                            radius: theme.radius
                            color: detailTitle.activeFocus ? theme.surface : "transparent"
                            border.width: 1
                            border.color: detailTitle.activeFocus ? theme.dim : theme.line

                            TextInput {
                                id: detailTitle
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12
                                verticalAlignment: TextInput.AlignVCenter
                                color: theme.foreground
                                font.pixelSize: 15
                                font.bold: true
                                clip: true
                                selectByMouse: true
                                maximumLength: Model.MAX_TITLE
                                selectionColor: theme.accent
                                selectedTextColor: theme.accentForeground
                                onEditingFinished: win.saveDetail()
                                onAccepted: detailKeys.forceActiveFocus()
                            }
                        }

                        Chip { text: qsTr("Close"); onClicked: win.closeDetail() }
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 4

                        FormLabel { text: qsTr("Due") }
                        Chip { text: qsTr("No date"); selected: win.detail !== null && win.detail.due === ""; onClicked: { win.saveDetail(""); win.detailCalendarOpen = false } }
                        Chip { text: qsTr("Today"); selected: win.detail !== null && win.detail.due === win.today; onClicked: { win.saveDetail(win.today); win.detailCalendarOpen = false } }
                        Chip { text: qsTr("Tomorrow"); selected: win.detail !== null && win.detail.due === win.tomorrow; onClicked: { win.saveDetail(win.tomorrow); win.detailCalendarOpen = false } }
                        Chip {
                            readonly property string due: win.detail ? win.detail.due : ""
                            readonly property bool other: due !== "" && due !== win.today && due !== win.tomorrow
                            text: (other ? win.dueLabel(due) : qsTr("Pick a date")) + (win.detailCalendarOpen ? "  ‹" : "  ›")
                            selected: other
                            onClicked: {
                                win.detailCalendarOpen = !win.detailCalendarOpen
                                if (win.detailCalendarOpen)
                                    detailCalendar.show(due)
                            }
                        }
                    }

                    DueCalendar {
                        id: detailCalendar
                        visible: win.detailCalendarOpen
                        Layout.leftMargin: 76
                        selected: win.detail ? win.detail.due : ""
                        today: win.today
                        onPicked: function(key) { win.saveDetail(key); win.detailCalendarOpen = false }
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 4

                        FormLabel { text: qsTr("Repeat") }
                        Repeater {
                            model: Model.REPEATS
                            Chip {
                                required property string modelData
                                text: win.repeatLabel(modelData)
                                selected: win.detail !== null && win.detail.repeat === modelData
                                onClicked: win.saveDetail(undefined, modelData)
                            }
                        }
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 4

                        readonly property string folder: win.detail ? win.detail.folder : ""
                        readonly property var project: win.projectAt(folder)

                        FormLabel { text: qsTr("Folder") }
                        Chip {
                            text: (parent.folder !== "" ? win.folderName(parent.folder) : qsTr("No folder")) + "  ›"
                            selected: parent.folder !== ""
                            onClicked: { win.saveDetail(); win.openPicker("folder", win.detail) }
                        }
                        Label {
                            visible: parent.project !== null && parent.project.remote !== ""
                            leftPadding: 8
                            height: 28
                            width: Math.min(implicitWidth, 320)
                            verticalAlignment: Text.AlignVCenter
                            text: parent.project ? parent.project.remote : ""
                            textFormat: Text.PlainText
                            font.pixelSize: 15
                            color: theme.dim
                            elide: Text.ElideMiddle
                        }
                        Chip {
                            visible: parent.folder !== "" && (parent.project === null || parent.project.remote === "")
                            text: backend.creating === parent.folder ? qsTr("Creating the remote…") : qsTr("Create remote")
                            onClicked: backend.createRemote(parent.folder)
                        }
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 4

                        readonly property string agent: win.detail ? win.detail.agent : ""

                        FormLabel { text: qsTr("Agent") }
                        Chip {
                            text: (parent.agent !== "" ? backend.agentName(parent.agent) : qsTr("No agent")) + "  ›"
                            selected: parent.agent !== ""
                            onClicked: { win.saveDetail(); win.openPicker("agent", win.detail) }
                        }
                        Chip {
                            visible: parent.agent !== ""
                            text: "▸  " + qsTr("Start")
                            selected: true
                            onClicked: win.start(win.detail)
                        }
                    }

                    Label {
                        visible: backend.notice !== ""
                        Layout.fillWidth: true
                        text: backend.notice
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        maximumLineCount: 3
                        elide: Text.ElideRight
                        font.pixelSize: 15
                        color: theme.urgent
                    }

                    Label {
                        Layout.topMargin: 4
                        text: qsTr("Instruction")
                        font.pixelSize: 15
                        color: theme.dim
                    }

                    // What the agent is told, after the title.
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredHeight: 160
                        Layout.minimumHeight: 70
                        radius: theme.radius
                        color: detailInstruction.activeFocus ? theme.surface : "transparent"
                        border.width: 1
                        border.color: detailInstruction.activeFocus ? theme.dim : theme.line

                        Flickable {
                            id: instructionFlick
                            anchors.fill: parent
                            anchors.margins: 10
                            contentWidth: width
                            contentHeight: Math.max(height, detailInstruction.contentHeight)
                            clip: true
                            boundsBehavior: Flickable.StopAtBounds
                            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                            TextEdit {
                                id: detailInstruction
                                width: instructionFlick.width - 10
                                height: instructionFlick.contentHeight
                                textFormat: TextEdit.PlainText
                                wrapMode: TextEdit.Wrap
                                color: theme.foreground
                                font.pixelSize: 15
                                selectByMouse: true
                                selectionColor: theme.accent
                                selectedTextColor: theme.accentForeground
                                onActiveFocusChanged: if (!activeFocus) win.saveDetail()
                                // The line being typed stays in view.
                                onCursorRectangleChanged: {
                                    if (cursorRectangle.y < instructionFlick.contentY)
                                        instructionFlick.contentY = cursorRectangle.y
                                    else if (cursorRectangle.y + cursorRectangle.height > instructionFlick.contentY + instructionFlick.height)
                                        instructionFlick.contentY = cursorRectangle.y + cursorRectangle.height - instructionFlick.height
                                }
                            }
                        }

                        Label {
                            anchors.fill: parent
                            anchors.margins: 10
                            visible: detailInstruction.text === "" && !detailInstruction.activeFocus
                            text: qsTr("What should be done, and how. The agent gets this after the title.")
                            wrapMode: Text.WordWrap
                            font.pixelSize: 15
                            color: theme.dim
                        }
                    }

                    Label {
                        Layout.topMargin: 4
                        text: qsTr("Log")
                        font.pixelSize: 15
                        color: theme.dim
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        height: 36
                        radius: theme.radius
                        color: detailNote.activeFocus ? theme.surface : "transparent"
                        border.width: 1
                        border.color: detailNote.activeFocus ? theme.dim : theme.line

                        TextInput {
                            id: detailNote
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            verticalAlignment: TextInput.AlignVCenter
                            color: theme.foreground
                            font.pixelSize: 15
                            clip: true
                            selectByMouse: true
                            selectionColor: theme.accent
                            selectedTextColor: theme.accentForeground
                            onAccepted: win.addNote()
                        }

                        Label {
                            anchors.fill: detailNote
                            verticalAlignment: Text.AlignVCenter
                            visible: detailNote.text === ""
                            text: qsTr("Add a note and press Enter")
                            font.pixelSize: 15
                            color: theme.dim
                            elide: Text.ElideRight
                        }
                    }

                    // The newest line on top; the agent writes here with
                    // `makase log`.
                    ListView {
                        id: logList
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredHeight: 160
                        Layout.minimumHeight: 60
                        clip: true
                        spacing: 8
                        boundsBehavior: Flickable.StopAtBounds
                        model: win.detail ? win.detail.log : []
                        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                        delegate: Column {
                            id: logRow
                            required property var modelData
                            width: ListView.view.width - 14
                            spacing: 2

                            Label {
                                width: parent.width
                                text: win.logTime(logRow.modelData.at) + "  ·  " + win.logWho(logRow.modelData.by)
                                textFormat: Text.PlainText
                                font.pixelSize: 15
                                color: theme.dim
                                elide: Text.ElideRight
                            }
                            Label {
                                width: parent.width
                                text: logRow.modelData.text
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                font.pixelSize: 15
                            }
                        }

                        Label {
                            visible: logList.count === 0
                            text: qsTr("Nothing yet. An agent started from here writes what it did.")
                            width: logList.width
                            wrapMode: Text.WordWrap
                            font.pixelSize: 15
                            color: theme.dim
                        }
                    }
                }
            }
        }

        // The list a folder or an agent is picked from: type to narrow it,
        // arrows and Enter to pick.
        Rectangle {
            visible: win.picker !== ""
            anchors.fill: parent
            color: Qt.rgba(theme.background.r, theme.background.g, theme.background.b, 0.92)

            TapHandler { onTapped: win.closePicker() }

            Rectangle {
                anchors.centerIn: parent
                width: Math.min(parent.width - 48, 520)
                height: Math.min(parent.height - 48, 96 + pickerList.contentHeight)
                radius: theme.radius
                color: theme.background
                border.width: 1
                border.color: theme.dim

                // A click inside does not close the list.
                TapHandler {}

                Rectangle {
                    id: pickerBox
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 20
                    height: 36
                    radius: theme.radius
                    color: theme.surface
                    border.width: 1
                    border.color: theme.dim

                    TextInput {
                        id: pickerField
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        verticalAlignment: TextInput.AlignVCenter
                        color: theme.foreground
                        font.pixelSize: 15
                        clip: true
                        selectionColor: theme.accent
                        selectedTextColor: theme.accentForeground
                        onTextEdited: win.pickerIndex = 0
                        onAccepted: win.pick(win.pickerEntries[win.pickerIndex])
                        Keys.onDownPressed: win.pickerIndex = Math.min(win.pickerEntries.length - 1, win.pickerIndex + 1)
                        Keys.onUpPressed: win.pickerIndex = Math.max(0, win.pickerIndex - 1)
                        Keys.onEscapePressed: win.closePicker()
                    }

                    Label {
                        anchors.fill: pickerField
                        verticalAlignment: Text.AlignVCenter
                        visible: pickerField.text === ""
                        text: win.picker === "agent" ? qsTr("Agent") : qsTr("Folder")
                        font.pixelSize: 15
                        color: theme.dim
                    }
                }

                ListView {
                    id: pickerList
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: pickerBox.bottom
                    anchors.bottom: parent.bottom
                    anchors.margins: 20
                    anchors.topMargin: 10
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    model: win.pickerEntries
                    currentIndex: win.pickerIndex
                    highlightFollowsCurrentItem: true
                    highlightMoveDuration: 0
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    delegate: Rectangle {
                        id: pickerRow
                        required property var modelData
                        required property int index
                        width: ListView.view.width
                        height: 34
                        radius: Math.min(4, theme.radius)
                        color: index === win.pickerIndex || pickerHover.hovered ? theme.surface : "transparent"
                        border.width: index === win.pickerIndex ? 1 : 0
                        border.color: theme.dim

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            spacing: 12
                            Label {
                                text: pickerRow.modelData.label
                                textFormat: Text.PlainText
                                font.pixelSize: 15
                                font.bold: pickerRow.modelData.value !== "" && pickerRow.modelData.value !== "+"
                                elide: Text.ElideRight
                                Layout.maximumWidth: pickerRow.width * 0.5
                            }
                            Label {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignRight
                                text: pickerRow.modelData.detail
                                textFormat: Text.PlainText
                                font.pixelSize: 15
                                color: theme.dim
                                elide: Text.ElideMiddle
                            }
                        }
                        HoverHandler { id: pickerHover; cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: win.pick(pickerRow.modelData) }
                    }
                }
            }
        }

        // Settings: the parent folders, and every project with its remote.
        Rectangle {
            visible: win.settingsVisible
            anchors.fill: parent
            color: Qt.rgba(theme.background.r, theme.background.g, theme.background.b, 0.92)

            TapHandler { onTapped: win.settingsVisible = false }

            Rectangle {
                anchors.centerIn: parent
                width: Math.min(parent.width - 48, 620)
                height: parent.height - 48
                radius: theme.radius
                color: theme.background
                border.width: 1
                border.color: theme.dim

                TapHandler {}

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 20
                    spacing: 10

                    Label { text: qsTr("Settings"); font.pixelSize: 15; font.bold: true }

                    Label { text: qsTr("Parent folders"); font.pixelSize: 15; Layout.topMargin: 6 }
                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Every folder directly inside a parent folder is offered as a project.")
                        wrapMode: Text.WordWrap
                        font.pixelSize: 15
                        color: theme.dim
                    }

                    Repeater {
                        model: backend.parents
                        RowLayout {
                            id: parentRow
                            required property string modelData
                            Layout.fillWidth: true
                            spacing: 8
                            Label {
                                Layout.fillWidth: true
                                text: backend.shortPath(parentRow.modelData)
                                textFormat: Text.PlainText
                                font.pixelSize: 15
                                elide: Text.ElideMiddle
                            }
                            Chip { text: qsTr("Remove"); onClicked: backend.removeParent(parentRow.modelData) }
                        }
                    }
                    Chip { text: qsTr("+ Parent folder…"); selected: true; onClicked: win.askFolder("parent") }

                    Hairline { Layout.topMargin: 6 }

                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: qsTr("Projects"); font.pixelSize: 15; Layout.fillWidth: true }
                        Chip { text: qsTr("+ Folder…"); selected: true; onClicked: win.askFolder("project") }
                    }

                    Label {
                        visible: backend.notice !== ""
                        Layout.fillWidth: true
                        text: backend.notice
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        maximumLineCount: 4
                        elide: Text.ElideRight
                        font.pixelSize: 15
                        color: theme.urgent
                    }

                    Label {
                        visible: backend.projects.length === 0
                        Layout.fillWidth: true
                        text: qsTr("No projects yet. Add a parent folder, or one folder by itself.")
                        wrapMode: Text.WordWrap
                        font.pixelSize: 15
                        color: theme.dim
                    }

                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        model: backend.projects
                        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                        delegate: RowLayout {
                            id: projectRow
                            required property var modelData
                            width: ListView.view.width - 14
                            height: 36
                            spacing: 8

                            Label {
                                text: projectRow.modelData.name
                                textFormat: Text.PlainText
                                font.pixelSize: 15
                                font.bold: true
                                elide: Text.ElideRight
                                Layout.maximumWidth: projectRow.width * 0.45
                            }
                            Label {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignRight
                                text: projectRow.modelData.remote
                                textFormat: Text.PlainText
                                font.pixelSize: 15
                                color: theme.dim
                                elide: Text.ElideMiddle
                            }
                            Chip {
                                visible: projectRow.modelData.remote === ""
                                text: backend.creating === projectRow.modelData.path ? qsTr("Creating the remote…") : qsTr("Create remote")
                                selected: true
                                onClicked: backend.createRemote(projectRow.modelData.path)
                            }
                            // Only a folder added by itself can be taken off;
                            // the others come with their parent folder.
                            Chip {
                                visible: projectRow.modelData.parent === ""
                                text: qsTr("Remove")
                                onClicked: backend.removeFolder(projectRow.modelData.path)
                            }
                        }
                    }
                }
            }
        }

        // Every key, shown over the window.
        Rectangle {
            visible: win.helpVisible
            anchors.fill: parent
            color: Qt.rgba(theme.background.r, theme.background.g, theme.background.b, 0.92)

            TapHandler { onTapped: win.helpVisible = false }

            Rectangle {
                anchors.centerIn: parent
                width: Math.min(parent.width - 48, 460)
                height: helpColumn.implicitHeight + 40
                radius: theme.radius
                color: theme.background
                border.width: 1
                border.color: theme.dim

                Column {
                    id: helpColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 20
                    spacing: 8

                    Label { text: qsTr("Keys"); font.pixelSize: 15; font.bold: true }

                    Repeater {
                        model: [
                            ["N", qsTr("New task")],
                            ["Enter", qsTr("Add the task, or open the selected one")],
                            ["↑ ↓", qsTr("Move through the list")],
                            ["Space", qsTr("Mark done or not done")],
                            ["→ ←", qsTr("Show the whole title, or fold it")],
                            ["E", qsTr("Open the task: date, repeat, instruction, log")],
                            ["D", qsTr("Delete the task")],
                            ["F", qsTr("Give the task a folder")],
                            ["A", qsTr("Give the task an agent")],
                            ["S", qsTr("Start the task's agent")],
                            [",", qsTr("Settings")],
                            ["Ctrl + / −", qsTr("Larger or smaller; Ctrl + 0 for the usual size")],
                            ["Ctrl + Z", qsTr("Put the last deleted task back")],
                            ["Esc", qsTr("Leave the text field")],
                            ["?", qsTr("Show or hide this list")],
                            ["Q", qsTr("Quit")]
                        ]
                        Row {
                            required property var modelData
                            spacing: 12
                            Label { width: 96; text: modelData[0]; font.pixelSize: 15; font.bold: true }
                            Label { text: modelData[1]; font.pixelSize: 15; color: theme.dim }
                        }
                    }
                }
            }
        }
    }
}
