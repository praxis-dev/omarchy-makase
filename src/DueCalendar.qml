import QtQuick
import QtQuick.Controls
import "Model.js" as Model

// One month to pick a due date from. Stepping changes the month on screen
// and nothing else; a click on a day picks it.
Column {
    id: calendar

    property string selected: ""
    property string today: ""
    property int viewYear: 2026
    property int viewMonth: 0
    property int cell: 38
    signal picked(string key)

    // Opens on the month of the picked day, or of today.
    function show(key) {
        const date = Model.parseKey(key || today)
        viewYear = date.getFullYear()
        viewMonth = date.getMonth()
    }

    function step(by) {
        const next = Model.stepMonth(viewYear, viewMonth, by)
        viewYear = next.year
        viewMonth = next.month
    }

    // Read translator.language so the names follow a language switch.
    readonly property int weekStart: { translator.language; return Qt.locale().firstDayOfWeek % 7 }
    readonly property string monthTitle: {
        translator.language
        return Qt.locale().standaloneMonthName(viewMonth) + " " + viewYear
    }
    readonly property var weeks: Model.monthGrid(viewYear, viewMonth, weekStart)

    spacing: 4
    width: cell * 7

    component Step: Rectangle {
        id: stepButton
        property string text
        signal clicked()
        width: calendar.cell
        height: 30
        radius: Math.min(4, theme.radius)
        color: stepHover.hovered ? theme.surface : "transparent"
        Label { anchors.centerIn: parent; text: stepButton.text; font.pixelSize: 16; color: theme.foreground }
        HoverHandler { id: stepHover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: stepButton.clicked() }
    }

    Item {
        width: parent.width
        height: 30

        Step { anchors.left: parent.left; text: "‹"; onClicked: calendar.step(-1) }
        Label {
            anchors.centerIn: parent
            text: calendar.monthTitle
            font.pixelSize: 14
            font.bold: true
            font.capitalization: Font.Capitalize
        }
        Step { anchors.right: parent.right; text: "›"; onClicked: calendar.step(1) }
    }

    Row {
        Repeater {
            model: Model.weekdays(calendar.weekStart)
            Label {
                required property int modelData
                width: calendar.cell
                horizontalAlignment: Text.AlignHCenter
                text: { translator.language; return Qt.locale().standaloneDayName(modelData, Locale.ShortFormat) }
                font.pixelSize: 12
                color: theme.dim
                elide: Text.ElideRight
            }
        }
    }

    Repeater {
        model: calendar.weeks
        Row {
            id: weekRow
            required property var modelData
            Repeater {
                model: weekRow.modelData
                Rectangle {
                    id: dayCell
                    required property var modelData
                    readonly property bool isSelected: modelData.key === calendar.selected
                    readonly property bool isToday: modelData.key === calendar.today
                    width: calendar.cell
                    height: calendar.cell - 6
                    radius: Math.min(4, theme.radius)
                    color: isSelected ? theme.accent : dayHover.hovered ? theme.surface : "transparent"
                    border.width: isToday && !isSelected ? 1 : 0
                    border.color: theme.dim
                    opacity: modelData.inMonth ? 1 : 0.35

                    Label {
                        anchors.centerIn: parent
                        text: dayCell.modelData.day
                        font.pixelSize: 13
                        font.bold: dayCell.isToday || dayCell.isSelected
                        color: dayCell.isSelected ? theme.accentForeground : theme.foreground
                    }
                    HoverHandler { id: dayHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: calendar.picked(dayCell.modelData.key) }
                }
            }
        }
    }
}
