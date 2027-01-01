import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kquickcontrols as KQuickControls

ColumnLayout {
    id: root

    property string cfg_VideoPath
    property int cfg_FillMode
    property double cfg_PlaybackRate
    property int cfg_PauseMode
    property color cfg_BackgroundColor

    spacing: Kirigami.Units.largeSpacing

    Kirigami.FormLayout {
        Layout.fillWidth: true

        RowLayout {
            Kirigami.FormData.label: i18n("Video:")
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing

            QQC2.TextField {
                id: pathField
                Layout.fillWidth: true
                text: root.cfg_VideoPath
                placeholderText: i18n("Select a local video file (.mp4, .mkv, .webm)...")
                onTextEdited: root.cfg_VideoPath = text
            }

            QQC2.Button {
                text: i18n("Browse...")
                icon.name: "document-open"
                onClicked: fileDialog.open()
            }

            QQC2.Button {
                text: i18n("Remove")
                icon.name: "edit-clear"
                enabled: root.cfg_VideoPath.length > 0
                onClicked: root.cfg_VideoPath = ""
            }
        }

        QQC2.ComboBox {
            Kirigami.FormData.label: i18n("Positioning:")
            model: [
                i18n("Scaled and Cropped (Fill)"),
                i18n("Scaled, Keep Proportions (Fit)"),
                i18n("Scaled (Stretch)")
            ]
            currentIndex: root.cfg_FillMode
            onActivated: index => root.cfg_FillMode = index
        }

        RowLayout {
            Kirigami.FormData.label: i18n("Playback speed:")
            spacing: Kirigami.Units.smallSpacing

            QQC2.Slider {
                id: speedSlider
                from: 0.25
                to: 2.0
                stepSize: 0.05
                value: root.cfg_PlaybackRate > 0 ? root.cfg_PlaybackRate : 1.0
                onMoved: root.cfg_PlaybackRate = Math.round(value * 100) / 100
            }

            QQC2.Label {
                text: (root.cfg_PlaybackRate > 0 ? root.cfg_PlaybackRate : 1.0).toFixed(2) + "x"
                Layout.minimumWidth: Kirigami.Units.gridUnit * 3
            }

            QQC2.ToolButton {
                icon.name: "edit-undo"
                enabled: Math.abs(root.cfg_PlaybackRate - 1.0) > 0.001
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.text: i18n("Reset to 1.00x")
                onClicked: root.cfg_PlaybackRate = 1.0
            }
        }

        QQC2.ComboBox {
            Kirigami.FormData.label: i18n("Pause playback:")
            model: [
                i18n("When a window covers this monitor (maximized or fullscreen)"),
                i18n("Only when a fullscreen window is on this monitor"),
                i18n("Never pause")
            ]
            currentIndex: root.cfg_PauseMode
            onActivated: index => root.cfg_PauseMode = index
        }

        KQuickControls.ColorButton {
            Kirigami.FormData.label: i18n("Background color:")
            color: root.cfg_BackgroundColor
            showAlphaChannel: false
            onColorChanged: root.cfg_BackgroundColor = color
        }
    }

    FileDialog {
        id: fileDialog
        title: i18n("Select Video Wallpaper")
        nameFilters: [
            i18n("Video files (*.mp4 *.mkv *.webm *.mov *.avi *.m4v)"),
            i18n("All files (*)")
        ]
        onAccepted: {
            const url = selectedFile.toString();
            root.cfg_VideoPath = url.startsWith("file://") ? decodeURIComponent(url.slice(7)) : url;
        }
    }

    Item {
        Layout.fillHeight: true
    }
}
