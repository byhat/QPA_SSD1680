import QtQuick

// Демонстрация QPA-плагина qpassd1680 на e-paper 2.13": часы, кнопка со
// счётчиком, поле ввода, инверсия экрана и второе окно.
//
// Палитра только чёрная и белая, шрифт жирный: панели достаётся ч/б по
// порогу яркости, и тонкие серые штрихи антиалиасинга на ней теряются.
// Только базовый QtQuick: модуля QtQuick.Controls в образе платы нет.
// Раскладка зависит от ориентации экрана, которую задаёт поворот в конфиге.

Window {
    id: root
    visible: true
    width: 250
    height: 122
    color: paper

    // инверсия меняет весь экран - это полный refresh
    property bool inverted: false
    property int clickCount: 0
    property string clockText: qsTr("--:--:--")
    property string typedText: qsTr("type here")
    // поворот 90 и 270 дают альбомный экран 250x122, 0 и 180 - портретный 122x250
    property bool landscape: width >= height
    readonly property color ink: inverted ? "#ffffff" : "#000000"
    readonly property color paper: inverted ? "#000000" : "#ffffff"

    // кнопка в два цвета: рамка и текст цветом «чернил», при нажатии цвета меняются местами
    component MonoButton: Rectangle {
        id: control
        property string text: ""
        readonly property alias pressed: area.pressed
        signal clicked()
        implicitWidth: label.implicitWidth + 16
        implicitHeight: 28
        border.width: 1
        border.color: root.ink
        color: pressed ? root.ink : root.paper
        Text {
            id: label
            anchors.centerIn: parent
            text: control.text
            font.pixelSize: 12
            font.bold: true
            color: control.pressed ? root.paper : root.ink
        }
        MouseArea {
            id: area
            anchors.fill: parent
            onClicked: control.clicked()
        }
    }

    // поле ввода с рамкой; при получении фокуса текст выделяется целиком
    component MonoInput: Rectangle {
        id: field
        implicitHeight: 28
        implicitWidth: root.landscape ? 150 : 110
        border.width: input.activeFocus ? 2 : 1
        border.color: root.ink
        color: root.paper
        TextInput {
            id: input
            anchors.fill: parent
            anchors.leftMargin: 4
            anchors.rightMargin: 4
            text: root.typedText
            onTextChanged: root.typedText = text
            color: root.ink
            font.pixelSize: 12
            font.bold: true
            clip: true
            activeFocusOnPress: true
            onActiveFocusChanged: if (activeFocus) selectAll()
        }
    }

    component ClockText: Text {
        color: root.ink
        font.pixelSize: root.landscape ? 28 : 22
        font.bold: true
    }

    component CaptionText: Text {
        color: root.ink
        font.pixelSize: 11
        font.bold: true
    }

    // альбомная раскладка: три строки
    Column {
        visible: root.landscape
        anchors.fill: parent
        anchors.margins: 6
        spacing: 5

        Row {
            spacing: 10
            ClockText { text: root.clockText }
            CaptionText { text: qsTr("QPA SSD1680") }
        }

        Row {
            spacing: 8
            MonoButton {
                text: qsTr("Click me")
                onClicked: root.clickCount += 1
            }
            Text {
                text: qsTr("count: ") + root.clickCount
                color: root.ink
                font.pixelSize: 14
                font.bold: true
            }
            MonoButton {
                text: qsTr("Invert")
                onClicked: root.inverted = !root.inverted
            }
        }

        Row {
            spacing: 8
            MonoInput {}
            MonoButton {
                text: qsTr("Win 2")
                onClicked: secondWindow.visible = true
            }
        }
    }

    // портретная раскладка: один столбец
    Column {
        visible: !root.landscape
        anchors.fill: parent
        anchors.margins: 6
        spacing: 8

        ClockText { text: root.clockText }
        CaptionText { text: qsTr("QPA SSD1680") }
        MonoButton {
            text: qsTr("Click me")
            onClicked: root.clickCount += 1
        }
        Text {
            text: qsTr("count: ") + root.clickCount
            color: root.ink
            font.pixelSize: 14
            font.bold: true
        }
        MonoButton {
            text: qsTr("Invert")
            onClicked: root.inverted = !root.inverted
        }
        MonoInput {}
        MonoButton {
            text: qsTr("Win 2")
            onClicked: secondWindow.visible = true
        }
    }

    // часы тикают раз в секунду, пока второе окно не открыто: иначе их
    // кадр сразу закроет содержимое второго окна
    Timer {
        interval: 1000
        running: !secondWindow.visible
        repeat: true
        triggeredOnStart: true
        onTriggered: root.clockText = Qt.formatDateTime(new Date(), "HH:mm:ss")
    }

    // второе окно верхнего уровня: своя растровая поверхность
    Window {
        id: secondWindow
        visible: false
        width: 250
        height: 122
        color: "#ffffff"
        // после закрытия сразу вернуть кадр первого окна
        onVisibleChanged: if (!visible) root.clockText = Qt.formatDateTime(new Date(), "HH:mm:ss")

        Rectangle {
            anchors.fill: parent
            anchors.margins: 6
            border.width: 2
            border.color: "#000000"
            color: "transparent"
        }

        Column {
            anchors.centerIn: parent
            spacing: 8
            Text {
                text: qsTr("Second window")
                color: "#000000"
                font.pixelSize: 18
                font.bold: true
                anchors.horizontalCenter: parent.horizontalCenter
            }
            Text {
                text: qsTr("click to close")
                color: "#000000"
                font.pixelSize: 12
                font.bold: true
                anchors.horizontalCenter: parent.horizontalCenter
            }
        }

        MouseArea {
            anchors.fill: parent
            onClicked: secondWindow.visible = false
        }
    }
}
