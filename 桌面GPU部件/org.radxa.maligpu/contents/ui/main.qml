/*
    Mali GPU monitor for Radxa Orion O6.

    Deliberately mirrors the KDE System Monitor "barchart" face used by the
    neighbouring Total CPU Use / Memory Usage widgets: same heading, same
    five Y-axis labels, same hairline grid, same blue bar, same two-line
    legend with a small colour indicator.

    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick 2.15
import QtQuick.Layouts 1.15

import org.kde.plasma.plasmoid 2.0
import org.kde.plasma.core 2.0 as PlasmaCore
import org.kde.kirigami 2.12 as Kirigami

Item {
    id: root

    // ---- data ---------------------------------------------------------
    property int usage: 0        // 0..100, estimated by mali-gpu-stat
    property int freqMHz: 0
    property int maxMHz: 1000
    property int minMHz: 72
    property string gpuStatus: ""

    // Same blue the CPU widget stores as cpu/all/usage=61,174,233.
    readonly property color accentColor: "#3daee9"

    // Same recipe as the barchart face: Kirigami.Separator tone, a 20%
    // mix of text into the card background.
    readonly property color gridColor: Kirigami.ColorUtils.linearInterpolation(
                                           PlasmaCore.Theme.backgroundColor,
                                           PlasmaCore.Theme.textColor, 0.2)

    Plasmoid.preferredRepresentation: Plasmoid.fullRepresentation

    Plasmoid.toolTipMainText: "Mali-G720-Immortalis"
    Plasmoid.toolTipSubText: "GPU 负载 ≈ " + root.usage + "%（按 devfreq 调频时间加权估算）\n"
                             + "频率 " + root.freqMHz + " MHz（驱动上限 " + root.maxMHz + " MHz）"

    // One JSON line per second from the devfreq helper.  A failed parse
    // deliberately leaves the previous sample on screen.
    PlasmaCore.DataSource {
        id: gpuSource
        engine: "executable"
        connectedSources: ["/home/radxa/.local/bin/mali-gpu-stat"]
        interval: 1000

        onNewData: function(sourceName, data) {
            if (!data || data.stdout === undefined) {
                return;
            }
            var txt = String(data.stdout).trim();
            if (txt.length === 0) {
                return;
            }

            var parsed;
            try {
                parsed = JSON.parse(txt);
            } catch (e) {
                return; // keep last known values
            }
            if (parsed === null || typeof parsed !== "object") {
                return;
            }

            if (isFinite(parsed.usage)) {
                root.usage = Math.max(0, Math.min(100, Math.round(Number(parsed.usage))));
            }
            if (isFinite(parsed.freq)) {
                root.freqMHz = Math.max(0, Math.round(Number(parsed.freq)));
            }
            if (isFinite(parsed.max)) {
                root.maxMHz = Math.max(1, Math.round(Number(parsed.max)));
            }
            if (isFinite(parsed.min)) {
                root.minMHz = Math.max(0, Math.round(Number(parsed.min)));
            }
            root.gpuStatus = parsed.status !== undefined ? String(parsed.status) : "";
        }
    }

    Plasmoid.fullRepresentation: Item {
        id: content

        // Designed for a 180x260 card (CPU/Memory next door are a little
        // wider).  These are hints only; the layout stretches with whatever
        // geometry Plasma gives the applet.
        implicitWidth: 180
        implicitHeight: 260

        FontMetrics {
            id: axisMetrics
            font: Kirigami.Theme.smallFont
        }

        ColumnLayout {
            anchors.fill: parent
            // Plasma already insets the full representation by the widget
            // frame's content margin (~6px); adding another 6px puts the text
            // and the plot exactly on the CPU card's edges.
            anchors.margins: 6
            spacing: Kirigami.Units.largeSpacing

            Kirigami.Heading {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                text: "Total GPU Use"
                level: 2
                color: PlasmaCore.Theme.textColor
            }

            // Y labels + plot.  The top/bottom margins reserve the half
            // label height that sticks out above 100% and below 0%.
            RowLayout {
                id: chartRow

                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.topMargin: axisMetrics.height / 2
                Layout.bottomMargin: axisMetrics.height / 2
                spacing: Kirigami.Units.smallSpacing

                Item {
                    id: axisArea

                    Layout.fillHeight: true
                    Layout.preferredWidth: Math.ceil(axisMetrics.advanceWidth("100%"))

                    Repeater {
                        model: 5

                        Text {
                            anchors.right: parent.right
                            y: Math.round((axisArea.height - 1) * index / 4 - implicitHeight / 2)
                            text: (100 - index * 25) + "%"
                            color: PlasmaCore.Theme.disabledTextColor
                            font: Kirigami.Theme.smallFont
                        }
                    }
                }

                Item {
                    id: chart

                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    // 100/75/50/25/0: the three major grid lines the CPU
                    // face draws, plus its two boundary lines.
                    Repeater {
                        model: 5

                        Rectangle {
                            width: chart.width
                            height: 1
                            y: Math.round((chart.height - 1) * index / 4)
                            color: root.gridColor
                        }
                    }

                    // Filled from the baseline up, square corners, 4px inset
                    // on both sides like the QuickCharts bar next door.
                    Rectangle {
                        id: fill

                        x: 4
                        width: Math.max(0, chart.width - 8)
                        height: Math.max(0, Math.round((chart.height - 2) * root.usage / 100))
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 2
                        color: root.accentColor

                        Behavior on height {
                            NumberAnimation {
                                duration: 250
                                easing.type: Easing.OutCubic
                            }
                        }
                    }
                }
            }

            // Two-row legend, same metrics as QQuickCharts' LegendDelegate.
            // Nested layouts default to fillHeight, so opt out explicitly or
            // the legend steals the plot's height.
            ColumnLayout {
                id: legend

                Layout.fillWidth: true
                Layout.fillHeight: false
                spacing: Kirigami.Units.smallSpacing

                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: false
                    spacing: Kirigami.Units.smallSpacing

                    Rectangle {
                        Layout.preferredWidth: Kirigami.Units.smallSpacing
                        Layout.fillHeight: true
                        color: root.accentColor
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "总使用率"
                        color: PlasmaCore.Theme.textColor
                        font: PlasmaCore.Theme.defaultFont
                        elide: Text.ElideRight
                    }
                    Text {
                        text: root.usage + "%"
                        color: PlasmaCore.Theme.textColor
                        font.family: PlasmaCore.Theme.defaultFont.family
                        font.pointSize: PlasmaCore.Theme.defaultFont.pointSize
                        font.bold: true
                        horizontalAlignment: Text.AlignRight
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: false
                    spacing: Kirigami.Units.smallSpacing

                    Rectangle {
                        Layout.preferredWidth: Kirigami.Units.smallSpacing
                        Layout.fillHeight: true
                        color: root.accentColor
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "频率"
                        color: PlasmaCore.Theme.textColor
                        font: PlasmaCore.Theme.defaultFont
                        elide: Text.ElideRight
                    }
                    Text {
                        text: root.freqMHz + " MHz"
                        color: PlasmaCore.Theme.textColor
                        font.family: PlasmaCore.Theme.defaultFont.family
                        font.pointSize: PlasmaCore.Theme.defaultFont.pointSize
                        font.bold: true
                        horizontalAlignment: Text.AlignRight
                    }
                }
            }
        }
    }
}
