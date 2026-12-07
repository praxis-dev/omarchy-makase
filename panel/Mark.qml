import QtQuick
import QtQuick.Shapes

// The mark of Makase: a caret, drawn as a triangle with no bottom side. The
// bar, the panel and the window all draw this file, and the app icon
// (pkgbuild/makase.svg) repeats its lines.
Item {
  id: mark

  property real size: 24
  property color color: "white"

  width: size
  height: size

  // What the strokes cover, which is more than the path between their
  // middles: the point at the top reaches above it and the feet reach out
  // sideways. The bar centers and sizes its icon by this box.
  readonly property real stroke: Math.max(1.5, size * 0.1)
  readonly property real slant: Math.atan2(0.36, 0.62)
  readonly property rect ink: Qt.rect(
    size * 0.14 - stroke / 2 * Math.cos(slant),
    size * 0.2 - stroke / 2 / Math.sin(slant),
    size * 0.72 + stroke * Math.cos(slant),
    size * 0.62 + stroke / 2 / Math.sin(slant) + stroke / 2 * Math.sin(slant))

  Shape {
    anchors.fill: parent
    preferredRendererType: Shape.CurveRenderer

    ShapePath {
      strokeColor: mark.color
      strokeWidth: mark.stroke
      fillColor: "transparent"
      joinStyle: ShapePath.MiterJoin
      capStyle: ShapePath.FlatCap
      // The two upper sides of an equilateral triangle.
      startX: mark.size * 0.14
      startY: mark.size * 0.82
      PathLine { x: mark.size * 0.5; y: mark.size * 0.2 }
      PathLine { x: mark.size * 0.86; y: mark.size * 0.82 }
    }
  }
}
