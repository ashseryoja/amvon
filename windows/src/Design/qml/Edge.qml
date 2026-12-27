import QtQuick
import QtQuick.Shapes

/// The bright hairline around glass, strongest at the top.
Shape {
    id: root
    property real radius: DS.radius.l
    preferredRendererType: Shape.CurveRenderer
    ShapePath {
        strokeWidth: -1
        fillRule: ShapePath.OddEvenFill
        fillGradient: LinearGradient {
            x1: 0; y1: 0; x2: 0; y2: root.height
            GradientStop { position: 0; color: DS.white(0.18) }
            GradientStop { position: 0.35; color: DS.white(0.06) }
            GradientStop { position: 0.7; color: DS.white(0.03) }
            GradientStop { position: 1; color: DS.white(0.08) }
        }
        PathRectangle { x: 0; y: 0; width: root.width; height: root.height; radius: root.radius }
        PathRectangle { x: 1; y: 1; width: Math.max(0, root.width - 2); height: Math.max(0, root.height - 2); radius: Math.max(0, root.radius - 1) }
    }
}
