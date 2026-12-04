import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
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
    // The task the form is changing; empty when the form adds a new one.
    property string editingId: ""
    property string formDue: ""
    property string formRepeat: ""
    property bool justDeleted: false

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
        editingId = ""
        input.text = ""
        formDue = ""
        formRepeat = ""
        calendarOpen = false
    }

    function submit() {
        const title = input.text.trim()
        if (title === "")
            return
        justDeleted = false
        if (editingId !== "") {
            backend.edit(editingId, title, formDue, formRepeat)
            selectedId = editingId
            clearForm()
            keys.forceActiveFocus()
        } else {
            // The field keeps the focus and the date, to add several in a row.
            const id = backend.add(title, formDue, formRepeat)
            if (id !== "")
                selectedId = id
            input.text = ""
        }
    }

    function startEdit(task) {
        if (!task)
            return
        editingId = task.id
        input.text = task.title
        formDue = task.due
        formRepeat = task.repeat
        calendarOpen = false
        input.forceActiveFocus()
        input.selectAll()
    }

    // Escape leaves the field; a change in progress is dropped.
    function leaveForm() {
        if (editingId !== "")
            clearForm()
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
        if (editingId === task.id)
            clearForm()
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

    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Escape"; context: Qt.ApplicationShortcut; enabled: win.helpVisible; onActivated: win.helpVisible = false }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: Qt.quit() }
    Shortcut { sequence: "N"; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: { win.clearForm(); input.forceActiveFocus() } }
    Shortcut { sequence: "Space"; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: win.toggleDone(win.current) }
    Shortcut { sequences: ["E", "Return", "Enter"]; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: win.startEdit(win.current) }
    Shortcut { sequences: ["D", "Delete"]; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: win.remove(win.current) }
    Shortcut { sequences: [StandardKey.Undo]; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: win.restore() }
    Shortcut { sequences: ["Down", "J"]; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: win.move(1) }
    Shortcut { sequences: ["Up", "K"]; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: win.move(-1) }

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
            font.pixelSize: 13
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

    component FormLabel: Label {
        Layout.preferredWidth: 72
        font.pixelSize: 13
        color: theme.dim
    }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        id: keys
        anchors.fill: parent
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

                Rectangle {
                    width: 34
                    height: 34
                    radius: 17
                    color: "transparent"
                    border.width: 2
                    border.color: theme.foreground
                    opacity: win.counts.open > 0 ? 1 : 0.5
                    Rectangle { x: 8.5; y: 18; width: 9; height: 2.5; rotation: 45; color: theme.foreground }
                    Rectangle { x: 13; y: 15.5; width: 15; height: 2.5; rotation: -50; color: theme.foreground }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Label { text: "Makase"; font.pixelSize: 16; font.bold: true }
                    Label {
                        text: win.metaText
                        font.pixelSize: 13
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
                        text: win.editingId !== "" ? qsTr("Task") : qsTr("New task")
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
                        text: win.editingId !== "" ? qsTr("Save") : qsTr("Add")
                        font.pixelSize: 14
                        font.bold: true
                        color: addButton.ready ? theme.foreground : theme.dim
                    }
                    HoverHandler { id: addHover; cursorShape: addButton.ready ? Qt.PointingHandCursor : Qt.ArrowCursor }
                    TapHandler { onTapped: win.submit() }
                }
            }

            RowLayout {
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

            RowLayout {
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

            Hairline {}

            Label {
                visible: backend.problem !== ""
                Layout.fillWidth: true
                text: backend.problem
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                font.pixelSize: 13
                color: theme.urgent
            }

            Label {
                visible: win.rows.length === 0 && backend.problem === ""
                Layout.fillWidth: true
                text: qsTr("Nothing here yet. Press N, type a task and press Enter.")
                wrapMode: Text.WordWrap
                font.pixelSize: 14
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
                            height: task ? 44 : (index === 0 ? 28 : 46)

                            Label {
                                visible: row.task === null
                                anchors.left: parent.left
                                anchors.bottom: parent.bottom
                                anchors.bottomMargin: 8
                                text: win.heading(row.entry.heading || "")
                                font.pixelSize: 14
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
                                font.pixelSize: 13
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
                                    onDoubleTapped: win.startEdit(row.task)
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 14
                                    anchors.rightMargin: 8
                                    spacing: 12

                                    Check {
                                        checked: row.task ? row.task.done : false
                                        onToggled: win.toggleDone(row.task)
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        text: row.task ? row.task.title : ""
                                        textFormat: Text.PlainText
                                        font.pixelSize: 15
                                        font.bold: row.task !== null && !row.task.done
                                        font.strikeout: row.task !== null && row.task.done
                                        color: row.task && row.task.done ? theme.dim : theme.foreground
                                        elide: Text.ElideRight
                                    }

                                    Label {
                                        visible: row.task !== null && row.task.repeat !== ""
                                        text: row.task ? win.repeatLabel(row.task.repeat) : ""
                                        font.pixelSize: 13
                                        color: theme.dim
                                    }

                                    Label {
                                        visible: text !== ""
                                        text: row.task ? win.dueLabel(row.task.due) : ""
                                        font.pixelSize: 14
                                        color: row.task && row.task.bucket === "overdue" ? theme.urgent
                                             : row.task && row.task.done ? theme.dim : theme.foreground
                                    }

                                    Rectangle {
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
                    font.pixelSize: 13
                    color: theme.dim
                    elide: Text.ElideRight
                }
                Label {
                    text: qsTr("? for the keys")
                    font.pixelSize: 13
                    color: theme.dim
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
                            ["Enter", qsTr("Add the task, or save the change")],
                            ["↑ ↓", qsTr("Move through the list")],
                            ["Space", qsTr("Mark done or not done")],
                            ["E", qsTr("Change the task")],
                            ["D", qsTr("Delete the task")],
                            ["Ctrl + Z", qsTr("Put the last deleted task back")],
                            ["Esc", qsTr("Leave the text field")],
                            ["?", qsTr("Show or hide this list")],
                            ["Q", qsTr("Quit")]
                        ]
                        Row {
                            required property var modelData
                            spacing: 12
                            Label { width: 96; text: modelData[0]; font.pixelSize: 14; font.bold: true }
                            Label { text: modelData[1]; font.pixelSize: 14; color: theme.dim }
                        }
                    }
                }
            }
        }
    }
}
