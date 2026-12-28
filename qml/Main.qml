pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Window

// Fixed geometry accepted by the user; functional additions stay inside these slots.
Window {
    id: root
    objectName: "aiomon-panel"
    required property var dashboard
    required property bool desktopIsWindows
    width: Math.round(500 * root.dashboard.panelScale)
    height: Math.round(502 * root.dashboard.panelScale)
    flags: Qt.FramelessWindowHint | (root.desktopIsWindows ? Qt.Tool : Qt.Window)
    color: "transparent"
    visible: false
    title: root.dashboard.demoMode ? "Aiomon · 演示数据" : "Aiomon"
    onClosing: function(close) { root.dashboard.requestQuit() }

    FontLoader { id: weatherFont; source: "qrc:/assets/fonts/qweather-icons.ttf" }
    function openSettings() { settings.loadFields(); settings.show(); settings.requestActivate() }
    function diskDisplayLabel(target) {
        const match = String(target || "").match(/^([A-Za-z]):/)
        return match ? match[1].toUpperCase() + "盘" : (target || "磁盘")
    }

    Item {
        width: 500; height: 502
        scale: root.dashboard.panelScale
        transformOrigin: Item.TopLeft

        Rectangle {
            // Fill the complete window.  The previous half-pixel inset made
            // an edge-snapped panel still look 1–2px away from the desktop.
            x: 0; y: 0; width: 500; height: 502; radius: 15
            color: Qt.rgba(23/255, 29/255, 36/255, root.dashboard.backgroundOpacity); border.color: "#14FFFFFF"; border.width: 1
        }
        MouseArea {
            anchors.fill: parent
            onPressed: root.dashboard.startWindowMove()
        }
        Rectangle { x: 199.5; y: 12; width: 1; height: 478; color: "#14FFFFFF" }

        Canvas {
            objectName: "clock-face"
            x: 24; y: 12; width: 152; height: 152
            onPaint: {
                const ctx = getContext("2d")
                ctx.clearRect(0, 0, width, height)
                ctx.strokeStyle = "#14FFFFFF"; ctx.lineWidth = 1
                ctx.beginPath(); ctx.arc(76, 76, 75, 0, 2 * Math.PI); ctx.stroke()
                for (let i = 0; i < 60; ++i) {
                    const angle = i * Math.PI / 30 - Math.PI / 2
                    const inner = i % 5 === 0 ? 64 : 69
                    ctx.strokeStyle = i % 5 === 0 ? "#8592A0" : "#4A5664"
                    ctx.lineWidth = i % 5 === 0 ? 1.5 : 0.75
                    ctx.beginPath()
                    ctx.moveTo(76 + Math.cos(angle) * inner, 76 + Math.sin(angle) * inner)
                    ctx.lineTo(76 + Math.cos(angle) * 73, 76 + Math.sin(angle) * 73)
                    ctx.stroke()
                }
            }
        }
        ClockNumber { x: 85; y: 25; text: "12" }
        ClockNumber { x: 140; y: 80; text: "3" }
        ClockNumber { x: 85; y: 135; text: "6" }
        ClockNumber { x: 30; y: 80; text: "9" }
        Rectangle { x: 75; y: 56; width: 50; height: 64; radius: 7; color: "transparent"; border.color: "#14FFFFFF" }
        Rectangle { x: 85; y: 87.5; width: 30; height: 1; color: "#14FFFFFF" }
        PanelText {
            x: 76; y: 58.5; width: 48; height: 29
            text: root.dashboard.timeText.split("\n")[0]
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
            font.family: "Segoe UI Semibold"; font.pixelSize: 24
        }
        PanelText {
            x: 76; y: 88.5; width: 48; height: 29
            text: root.dashboard.timeText.split("\n")[1] || "--:--"
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
            font.family: "Segoe UI Semibold"; font.pixelSize: 52 / 3
        }
        Canvas {
            id: hands
            x: 24; y: 12; width: 152; height: 152
            function hand(ctx, fraction, length, back, lineWidth, color) {
                const angle = fraction * Math.PI * 2 - Math.PI / 2
                ctx.strokeStyle = color; ctx.lineWidth = lineWidth; ctx.lineCap = "round"
                ctx.beginPath()
                ctx.moveTo(76 - Math.cos(angle) * back, 76 - Math.sin(angle) * back)
                ctx.lineTo(76 + Math.cos(angle) * length, 76 + Math.sin(angle) * length)
                ctx.stroke()
            }
            onPaint: {
                const ctx = getContext("2d")
                ctx.clearRect(0, 0, width, height)
                hand(ctx, (root.dashboard.hour % 12 + root.dashboard.minute / 60 + root.dashboard.second / 3600) / 12, 43, 4, 4, "#38E8EDF2")
                hand(ctx, (root.dashboard.minute + root.dashboard.second / 60) / 60, 60, 6, 2.5, "#4CE8EDF2")
                hand(ctx, root.dashboard.second / 60, 70, 8, 1, "#BFD67068")
            }
            Connections { target: root.dashboard; function onChanged() { hands.requestPaint() } }
        }

        SystemRow { y: 180; label: "CPU"; value: root.dashboard.cpuText; series: root.dashboard.metrics.cpuHistory || []; percent: root.dashboard.metrics.cpuPercent ?? -1; hint: root.dashboard.metrics.cpuError || "CPU 总使用率" }
        SystemRow { y: 251; label: "内存"; value: root.dashboard.memoryText; series: root.dashboard.metrics.memoryHistory || []; percent: root.dashboard.metrics.memoryPercent ?? -1; hint: root.dashboard.metrics.memoryError || "物理内存（Linux: MemTotal - MemAvailable）" }
        SystemRow { y: 322; label: root.diskDisplayLabel(root.dashboard.metrics.diskLabel); value: root.dashboard.diskText; series: root.dashboard.metrics.diskReadHistory || []; secondSeries: root.dashboard.metrics.diskWriteHistory || []; percent: root.dashboard.metrics.diskPercent ?? -1; autoRange: true; clickLabelOnly: true; hint: (root.dashboard.metrics.diskLabel || "") + "\n" + (root.dashboard.metrics.diskError || "") + "\n可用盘符: " + (root.dashboard.metrics.diskTargets || []).join("、") + "\n点击盘符标签切换监控磁盘"; onClicked: root.dashboard.nextDisk() }
        SystemRow { y: 409; label: "网络"; value: root.dashboard.networkText; hasBar: false; series: root.dashboard.metrics.rxHistory || []; secondSeries: root.dashboard.metrics.txHistory || []; autoRange: true; hint: root.dashboard.metrics.networkError || "包含局域网流量" }
        Item {
            objectName: "disk-rate-row"
            x: 18; y: 386; width: 164; height: diskRateLabel.height
            PanelText {
                id: diskRateLabel
                objectName: "disk-rate-label"
                text: "读写"; color: "#8592A0"; font.pixelSize: 32 / 3
            }
            FontMetrics {
                id: diskRateMetrics
                font: diskWriteRate.font
            }
            PanelText {
                objectName: "disk-read-rate"
                anchors.left: diskRateLabel.right; anchors.leftMargin: 6
                anchors.right: diskRateSeparator.left; anchors.rightMargin: 4
                horizontalAlignment: Text.AlignRight
                text: root.dashboard.metrics.diskReadRate || "—"; font.family: "Segoe UI"; font.pixelSize: 10
            }
            PanelText {
                id: diskRateSeparator
                objectName: "disk-rate-separator"
                anchors.right: diskWriteRate.left; anchors.rightMargin: 4
                text: "|"; font.family: "Segoe UI"; font.pixelSize: 10
            }
            PanelText {
                id: diskWriteRate
                objectName: "disk-write-rate"
                anchors.right: parent.right
                width: Math.ceil(Math.max(diskRateMetrics.advanceWidth("XXX.X YiB/s"),
                                          diskRateMetrics.advanceWidth("1023.9 MiB/s")))
                horizontalAlignment: Text.AlignRight
                text: root.dashboard.metrics.diskWriteRate || "—"; font.family: "Segoe UI"; font.pixelSize: 10
            }
        }
        PanelText { x: 18; y: 473; text: "IP"; color: "#8592A0"; font.pixelSize: 32 / 3 }
        PanelText { x: 38; y: 473; width: 144; horizontalAlignment: Text.AlignRight; text: root.dashboard.metrics.ip || "—"; elide: Text.ElideMiddle; font.pixelSize: 10 }

        PanelText {
            x: 218; y: 21; text: root.dashboard.monthTitle
            font.family: "Segoe UI Semibold"; font.pixelSize: 24
            MouseArea { anchors.fill: parent; onClicked: root.dashboard.goToday() }
        }
        TextButton { x: 379; y: 22; text: "<"; fontPixels: 76 / 3; onClicked: root.dashboard.moveMonth(-1) }
        TextButton { x: 411; y: 22; text: ">"; fontPixels: 76 / 3; onClicked: root.dashboard.moveMonth(1) }
        TextButton { x: 455; y: 22; text: "今"; onClicked: root.dashboard.goToday() }
        Repeater {
            model: ["一", "二", "三", "四", "五", "六", "日"]
            PanelText {
                required property int index
                required property string modelData
                x: 217 + index * 38; y: 60; width: 38
                text: modelData; horizontalAlignment: Text.AlignHCenter
                font.pixelSize: 32 / 3; color: index > 4 ? "#99DEBF" : "#8592A0"
            }
        }
        Repeater {
            model: root.dashboard.days
            Item {
                id: dayCell
                required property int index
                required property var modelData
                objectName: "calendar-day-" + index
                x: 217 + (index % 7) * 38; y: 81 + Math.floor(index / 7) * 30
                width: 38; height: 30
                Rectangle {
                    x: 2; y: 1; width: 34; height: 28; radius: 7
                    color: dayCell.modelData.today ? "#99DEBF" : "transparent"
                    border.width: 1
                    border.color: dayCell.modelData.selected && !dayCell.modelData.today ? "#99DEBF" : "transparent"
                }
                PanelText {
                    anchors.fill: parent; text: dayCell.modelData.day
                    font.family: "Segoe UI"; font.pixelSize: 14
                    horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                    color: dayCell.modelData.today ? "#162B23" : !dayCell.modelData.current ? "#4A5664" : dayCell.modelData.weekend ? "#99DEBF" : "#E8EDF2"
                }
                MouseArea { id: dayMouse; anchors.fill: parent; hoverEnabled: true; onClicked: root.dashboard.pickDay(dayCell.index) }
                PanelText { x: 30; y: 1; text: dayCell.modelData.mark; font.pixelSize: 8; color: dayCell.modelData.today ? "#162B23" : text === "班" ? "#EBD3A0" : "#99DEBF" }
                PlainTip { visible: dayMouse.containsMouse; text: dayCell.modelData.tooltip }
            }
        }

        Item {
            objectName: "weather-header"
            x: 218; y: 266; width: 264; height: 23
            PanelText {
                id: weatherCity
                objectName: "weather-city"
                width: Math.min(implicitWidth, 96); height: 23
                text: root.dashboard.cityName; color: "#99DEBF"
                font.pixelSize: 16; font.weight: Font.DemiBold
                elide: Text.ElideRight; verticalAlignment: Text.AlignVCenter
            }
            PanelText {
                objectName: "weather-updated"
                x: weatherCity.width + 8; width: settingsButton.x - 8 - x
                anchors.baseline: weatherCity.baseline
                text: root.dashboard.weatherUpdatedText; color: "#8592A0"; font.pixelSize: 9
                elide: Text.ElideRight
            }
            TextButton {
                id: settingsButton
                objectName: "settings-open-button"
                anchors.right: parent.right; y: (parent.height - height) / 2
                text: "⚙"; onClicked: root.openSettings()
            }
            HoverHandler { id: weatherHeaderHover }
            PlainTip { visible: weatherHeaderHover.hovered; text: root.dashboard.cityName + "\n" + root.dashboard.weatherUpdatedText + "\n" + root.dashboard.weatherStatus }
        }
        Rectangle { x: 282.5; y: 297; width: 1; height: 59; color: "#14FFFFFF" }
        WeatherSlot {
            objectName: "weather-current"
            x: 217; y: 296
            caption: "当前"; weatherData: root.dashboard.currentWeather
        }
        Repeater {
            model: root.dashboard.forecasts
            WeatherSlot {
                required property int index
                required property var modelData
                objectName: "weather-forecast-" + index
                x: 292 + index * 65; y: 296
                caption: ["今天", "明天", "后天"][index]; weatherData: modelData
            }
        }
        Repeater {
            model: root.dashboard.hours
            Item {
                id: hourlySlot
                required property int index
                required property var modelData
                objectName: "weather-hourly-" + index
                x: 207 + index * 22; y: 370; width: 22; height: 113
                PanelText { width: 22; text: String(hourlySlot.index * 2).padStart(2, "0"); color: "#8592A0"; horizontalAlignment: Text.AlignHCenter; font.pixelSize: 28 / 3 }
                Rectangle { x: 21.5; y: 20; width: 1; height: 93; color: "#14FFFFFF" }
                PanelText { y: hourlySlot.modelData.valid ? hourlyCurve.pointY(hourlySlot.modelData.temp) - 370 + 8 : 45; width: 22; text: hourlySlot.modelData.valid ? Math.round(hourlySlot.modelData.temp) + "°" : "—"; horizontalAlignment: Text.AlignHCenter; font.pixelSize: 28 / 3 }
                PanelText { y: 73; width: 22; text: hourlySlot.modelData.glyph; font.family: weatherFont.name; horizontalAlignment: Text.AlignHCenter; font.pixelSize: 16 }
                WindIcon {
                    objectName: "wind-icon"
                    width: 22 * 0.7; height: width
                    x: (parent.width - width) / 2; y: 94 + (22 - height) / 2
                    column: hourlySlot.modelData.windColumn ?? 18
                    row: hourlySlot.modelData.windRow ?? 18
                }
                HoverHandler { id: hourlyHover }
                PlainTip { visible: hourlyHover.hovered; text: hourlySlot.modelData.tooltip }
            }
        }
        Canvas {
            id: hourlyCurve; x: 218; y: 391; width: 264; height: 93
            function pointY(temp) {
                const valid = root.dashboard.hours.filter(h => h.valid).map(h => h.temp)
                if (valid.length === 0) return 405.5
                const lo = Math.min(...valid), hi = Math.max(...valid)
                return hi === lo ? 405.5 : 415 - (temp - lo) / (hi - lo) * 19
            }
            onPaint: {
                const c = getContext("2d"); c.clearRect(0, 0, width, height)
                c.strokeStyle = "#99DEBF"; c.lineWidth = 2; c.beginPath()
                let connected = false
                root.dashboard.hours.forEach((h, i) => {
                    if (!h.valid) { connected = false; return }
                    if (connected) c.lineTo(i*22, pointY(h.temp)-391); else c.moveTo(i*22, pointY(h.temp)-391)
                    connected = true
                }); c.stroke()
            }
            Connections { target: root.dashboard; function onWeatherChanged() { hourlyCurve.requestPaint() } }
        }
        Rectangle { x: 218 + 264 * root.dashboard.cityHour / 24; y: 391; width: 1; height: 92; color: "#55D67068" }
        PanelText { x: 471; y: 370; width: 22; text: "24"; color: "#4A5664"; horizontalAlignment: Text.AlignHCenter; font.pixelSize: 28 / 3 }
    }

    Window {
        id: settings
        objectName: "aiomon-settings"
        transientParent: root
        // Keep the settings window a normal decorated top-level window.  On
        // Windows Qt.Tool removes the taskbar button, while the explicit
        // title/system-menu/close hints retain the native title bar and close
        // button.  Linux uses a regular window so desktop shells provide the
        // usual move and close affordances on every desktop.
        flags: Qt.Dialog
             | Qt.WindowTitleHint | Qt.WindowSystemMenuHint | Qt.WindowCloseButtonHint
             // Keep the visible modal dialog above the always-on-top panel.
             | Qt.WindowStaysOnTopHint
             | (root.desktopIsWindows ? Qt.MSWindowsFixedSizeDialogHint : 0)
        modality: Qt.WindowModal
        title: "Aiomon 设置 / 关于"
        // Keep a deterministic compact client area.  Column.implicitHeight is
        // not reliable for Controls created before the native window is shown
        // on Windows, and can collapse the dialog to its title bar.
        width: 500; height: 500; visible: false
        // No minimize/maximize buttons and no user resizing.
        minimumWidth: 500; maximumWidth: 500
        minimumHeight: 500; maximumHeight: 500
        function closeSettings() {
            applyTimer.stop()
            applyFields()
            settings.hide()
        }
        onClosing: function(close) { close.accepted = true; settings.closeSettings() }
        property bool fieldsReady: false
        function loadFields() {
            const s = root.dashboard.settings
            alwaysOnTopBox.checked = s.alwaysOnTop
            scaleSlider.value = s.scale
            city.text = s.cityName; latitude.text = String(s.latitude); longitude.text = String(s.longitude)
            zone.text = s.timeZone; host.text = s.qWeatherHost; network.editText = s.networkInterface
            opacitySlider.value = s.backgroundOpacity; apiKey.clear(); clearKey.checked = false
            fieldsReady = true
        }
        function applyFields() {
            if (!fieldsReady || root.dashboard.demoMode) return
            root.dashboard.applySettings({cityName: city.text, latitude: latitude.text, longitude: longitude.text,
                timeZone: zone.text, qWeatherHost: host.text,
                networkInterface: network.editText, backgroundOpacity: opacitySlider.value}, apiKey.text, clearKey.checked)
            apiKey.clear(); clearKey.checked = false
        }
        function scheduleApply() {
            if (fieldsReady) applyTimer.restart()
        }
        Timer { id: applyTimer; interval: 150; repeat: false; onTriggered: settings.applyFields() }
        Column {
            id: settingsColumn
            x: 20; y: 20; width: parent.width - 40; spacing: 8
            CheckBox { id: alwaysOnTopBox; objectName: "settings-always-on-top"; text: "请求置顶（Wayland 可能需要手动启用）"; checked: root.dashboard.alwaysOnTop; onToggled: { root.dashboard.alwaysOnTop = checked; settings.scheduleApply() } }
            Label { text: "面板缩放：" + root.dashboard.panelScale.toFixed(2) }
            Slider { id: scaleSlider; width: parent.width; from: 0.75; to: 2; stepSize: 0.25; value: root.dashboard.panelScale; onMoved: { root.dashboard.panelScale = value; settings.scheduleApply() } }
            Label { text: "背景透明度：" + Math.round(opacitySlider.value * 100) + "%" }
            Slider { id: opacitySlider; width: parent.width; from: 0; to: 1; stepSize: 0.01; onMoved: { root.dashboard.setBackgroundOpacity(value); settings.scheduleApply() } }
            Label { text: "城市显示名 / 纬度 / 经度" }
            Row { spacing: 8
                TextField { id: city; width: 176; placeholderText: "北京"; maximumLength: 128; onEditingFinished: settings.applyFields() }
                TextField { id: latitude; width: 132; placeholderText: "39.92"; onEditingFinished: settings.applyFields() }
                TextField { id: longitude; width: 132; placeholderText: "116.41"; onEditingFinished: settings.applyFields() }
            }
            Label { text: "IANA 城市时区（时钟/月历仍用系统本地时间）" }
            TextField { id: zone; width: parent.width; placeholderText: "Asia/Shanghai"; onEditingFinished: settings.applyFields() }
            Label { text: "和风 Host（仅域名，不带 https:// 或路径）" }
            TextField { id: host; width: parent.width; placeholderText: "你的专属 Host，如 xxx.re.qweatherapi.com"; onEditingFinished: settings.applyFields() }
            Label { text: root.dashboard.settings.keyConfigured ? "API Key 已保存；留空保留，输入新值替换" : "未配置 API Key" }
            TextField { id: apiKey; width: parent.width; echoMode: TextInput.Password; maximumLength: 4096; placeholderText: "仅保存在本机独立凭据文件"; onEditingFinished: settings.applyFields() }
            CheckBox { id: clearKey; text: "清除已保存的 Key（立即生效）"; onToggled: if (settings.fieldsReady && checked) settings.applyFields() }
            Label { text: "监控网卡（用于网络流量；留空使用默认路由）" }
            ComboBox { id: network; width: parent.width; editable: true; model: [""].concat(root.dashboard.settings.interfaces || []); onActivated: settings.applyFields(); onFocusChanged: if (!focus) settings.applyFields() }
        }
        Row {
            id: settingsActions
            anchors.left: parent.left; anchors.right: parent.right
            anchors.leftMargin: 20; anchors.rightMargin: 20
            anchors.bottom: parent.bottom; anchors.bottomMargin: 16
            spacing: 8
            Button { id: refreshButton; objectName: "settings-refresh-button"; width: 88; text: "刷新数据"; onClicked: root.dashboard.refreshData() }
            Item { width: settingsActions.width - refreshButton.width - closeButton.width - settingsActions.spacing * 2; height: 1 }
            Button { id: closeButton; objectName: "settings-close-button"; width: 72; text: "关闭"; onClicked: settings.closeSettings() }
        }
    }

    component PanelText: Text {
        color: "#E8EDF2"; font.family: "Microsoft YaHei UI"; font.pixelSize: 12
        textFormat: Text.PlainText; renderType: Text.NativeRendering
    }
    component PlainTip: ToolTip {
        id: tip
        delay: 500
        contentItem: Text { text: tip.text; textFormat: Text.PlainText; color: tip.palette.toolTipText; wrapMode: Text.Wrap }
    }
    component ClockNumber: PanelText {
        width: 30; height: 16; color: "#8592A0"; font.family: "Segoe UI"; font.pixelSize: 28 / 3
        horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
    }
    component TextButton: Item {
        property string text
        property real fontPixels: 32 / 3
        signal clicked()
        width: 28; height: 28
        PanelText { anchors.fill: parent; text: parent.text; font.pixelSize: parent.fontPixels; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; color: "#8592A0" }
        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: parent.clicked() }
    }
    component WeatherSlot: Item {
        id: weatherSlot
        required property string caption
        required property var weatherData
        width: 64; height: 63
        PanelText { text: weatherSlot.caption; font.pixelSize: 32 / 3 }
        WindIcon {
            objectName: "wind-icon"
            x: 30; y: -3
            column: weatherSlot.weatherData.windColumn ?? 18
            row: weatherSlot.weatherData.windRow ?? 18
        }
        PanelText { y: 22; width: 54; text: weatherSlot.weatherData.glyph || "—"; font.family: weatherFont.name; horizontalAlignment: Text.AlignHCenter; font.pixelSize: 20 }
        PanelText { x: -5; y: 45; width: 64; text: weatherSlot.weatherData.temperature || "—"; horizontalAlignment: Text.AlignHCenter; color: "#99DEBF"; font.pixelSize: 38 / 3 }
        HoverHandler { id: weatherHover }
        PlainTip { visible: weatherHover.hovered; text: weatherSlot.weatherData.tooltip || "" }
    }
    component SystemRow: Item {
        id: row
        property string label
        property string value
        property bool hasBar: true
        property var series: []
        property var secondSeries: []
        property real percent: -1
        property bool autoRange: false
        property bool clickLabelOnly: false
        property string hint: ""
        signal clicked()
        x: 18; width: 164; height: 65
        Rectangle { width: 164; height: 40; color: "#01000000"; border.color: "#14FFFFFF"; radius: 4 }
        Canvas {
            id: chart; x: 1; y: 1; width: 162; height: 38
            onPaint: {
                const c = getContext("2d"); c.clearRect(0, 0, width, height)
                const valid = row.series.concat(row.secondSeries).filter(v => v !== null && v !== undefined && Number.isFinite(v))
                const max = row.autoRange ? Math.max(1, ...valid) : 100
                function draw(values, color) {
                    c.strokeStyle = color; c.lineWidth = 1; c.beginPath(); let joined = false
                    values.forEach((v, i) => {
                        if (v === null || v === undefined || !Number.isFinite(v)) { joined = false; return }
                        const x = (120 - values.length + i) * width / 119, y = height - Math.min(1, Math.max(0, v/max)) * height
                        if (joined) c.lineTo(x, y); else c.moveTo(x, y)
                        joined = true
                    }); c.stroke()
                }
                draw(row.series, "#99DEBF"); draw(row.secondSeries, "#8592A0")
            }
        }
        onSeriesChanged: chart.requestPaint()
        onSecondSeriesChanged: chart.requestPaint()
        Rectangle { y: 42; width: 164; height: 2; radius: 1; color: "#14FFFFFF"; visible: parent.hasBar }
        Rectangle { y: 42; width: 164 * Math.max(0, Math.min(100, row.percent)) / 100; height: 2; radius: 1; color: "#99DEBF"; visible: row.hasBar && row.percent >= 0 }
        PanelText {
            id: metricLabel
            y: 48; width: row.clickLabelOnly ? 72 : implicitWidth; height: row.clickLabelOnly ? 23 : implicitHeight
            text: row.label; color: "#8592A0"; font.pixelSize: 32 / 3
            MouseArea {
                id: metricLabelMouse
                anchors.fill: parent
                enabled: row.clickLabelOnly
                hoverEnabled: true
                preventStealing: true
                cursorShape: Qt.PointingHandCursor
                onPressed: mouse.accepted = true
                onClicked: row.clicked()
            }
        }
        PanelText { y: 48; width: 164; horizontalAlignment: Text.AlignRight; text: parent.value; font.family: "Segoe UI"; font.pixelSize: 10; elide: Text.ElideRight }
        MouseArea {
            id: metricMouse
            x: 0; y: row.clickLabelOnly ? 42 : 0
            width: row.clickLabelOnly ? 72 : row.width
            height: row.clickLabelOnly ? 23 : row.height
            enabled: !row.clickLabelOnly
            hoverEnabled: true
            preventStealing: true
            onPressed: mouse.accepted = true
            onClicked: row.clicked()
        }
        PlainTip { visible: metricMouse.containsMouse || metricLabelMouse.containsMouse; text: row.hint }
    }
}
