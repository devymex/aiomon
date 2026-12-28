import QtQuick

Image {
    property int column: 18
    property int row: 18
    width: 22
    height: 22
    source: "qrc:/assets/weather/wind-atlas.png"
    // Fixed square cells keep the ring centre fixed, regardless of arrow angle.
    sourceClipRect: Qt.rect(Math.max(0, Math.min(18, column)) * 96,
                            Math.max(0, Math.min(18, row)) * 96, 96, 96)
    smooth: true
    mipmap: true
}
