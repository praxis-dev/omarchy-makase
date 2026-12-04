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

  Shape {
    anchors.fill: parent
    preferredRendererType: Shape.CurveRenderer

    ShapePath {
      strokeColor: mark.color
      strokeWidth: Math.max(1.5, mark.size * 0.1)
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
