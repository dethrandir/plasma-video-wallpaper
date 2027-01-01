import QtQuick
import org.kde.plasma.plasmoid
import org.kde.taskmanager 0.1 as TaskManager
import "native"

WallpaperItem {
    id: root
    anchors.fill: parent

    readonly property string videoPath: root.configuration.VideoPath ?? ""
    readonly property int fillMode: root.configuration.FillMode ?? 0
    readonly property double playbackRate: root.configuration.PlaybackRate ?? 1.0
    // 0 = Pause when maximized or fullscreen window covers this monitor
    // 1 = Pause only when a fullscreen window covers this monitor
    // 2 = Never pause
    readonly property int pauseMode: root.configuration.PauseMode ?? 0
    readonly property color backgroundColor: root.configuration.BackgroundColor ?? "#000000"

    property bool hasCoveringWindow: false
    property bool hasFullscreenWindow: false

    readonly property bool shouldPause: {
        if (videoPath.trim() === "") {
            return true;
        }
        if (player.screenLocked) {
            return true;
        }
        if (player.showingDesktop) {
            return false;
        }
        if (pauseMode === 2) {
            return false;
        }
        if (pauseMode === 1) {
            return hasFullscreenWindow;
        }
        return hasCoveringWindow;
    }

    TaskManager.VirtualDesktopInfo {
        id: virtualDesktopInfo
    }

    TaskManager.ActivityInfo {
        id: activityInfo
    }

    TaskManager.TasksModel {
        id: tasksModel
        sortMode: TaskManager.TasksModel.SortVirtualDesktop
        groupMode: TaskManager.TasksModel.GroupDisabled
        virtualDesktop: virtualDesktopInfo.currentDesktop
        activity: activityInfo.currentActivity
        screenGeometry: root.parent ? Qt.rect(root.parent.x, root.parent.y, root.parent.width, root.parent.height) : Qt.rect(0, 0, width, height)
        filterByVirtualDesktop: true
        filterByScreen: true
        filterByActivity: true
        filterMinimized: true

        onCountChanged: Qt.callLater(root.refreshWindowState)
        onDataChanged: Qt.callLater(root.refreshWindowState)
        onRowsInserted: Qt.callLater(root.refreshWindowState)
        onRowsRemoved: Qt.callLater(root.refreshWindowState)
        onModelReset: Qt.callLater(root.refreshWindowState)
    }

    function updateScreenGeometry() {
        const win = root.Window.window;
        if (win && win.screen) {
            tasksModel.screenGeometry = Qt.rect(
                win.screen.virtualX,
                win.screen.virtualY,
                win.screen.width,
                win.screen.height
            );
        } else if (root.width > 0 && root.height > 0) {
            const pt = root.mapToGlobal(0, 0);
            tasksModel.screenGeometry = Qt.rect(pt.x, pt.y, root.width, root.height);
        }
        refreshWindowState();
    }

    function refreshWindowState() {
        let covered = false;
        let fullscreen = false;
        const isWindowRole = TaskManager.AbstractTasksModel.IsWindow;
        const isMinimizedRole = TaskManager.AbstractTasksModel.IsMinimized;
        const isHiddenRole = TaskManager.AbstractTasksModel.IsHidden;
        const isMaximizedRole = TaskManager.AbstractTasksModel.IsMaximized;
        const isFullScreenRole = TaskManager.AbstractTasksModel.IsFullScreen;

        for (let i = 0; i < tasksModel.count; ++i) {
            const idx = tasksModel.index(i, 0);
            if (idx === undefined) {
                continue;
            }
            if (!tasksModel.data(idx, isWindowRole) ||
                tasksModel.data(idx, isMinimizedRole) ||
                tasksModel.data(idx, isHiddenRole)) {
                continue;
            }
            const isFs = Boolean(tasksModel.data(idx, isFullScreenRole));
            const isMax = Boolean(tasksModel.data(idx, isMaximizedRole));
            if (isFs) {
                fullscreen = true;
                covered = true;
                break;
            }
            if (isMax) {
                covered = true;
            }
        }
        hasFullscreenWindow = fullscreen;
        hasCoveringWindow = covered;
    }

    Component.onCompleted: updateScreenGeometry()
    onWidthChanged: updateScreenGeometry()
    onHeightChanged: updateScreenGeometry()

    Connections {
        target: root.Window.window
        function onScreenChanged() { root.updateScreenGeometry(); }
        function onXChanged() { root.updateScreenGeometry(); }
        function onYChanged() { root.updateScreenGeometry(); }
    }

    VideoWallpaperItem {
        id: player
        anchors.fill: parent
        source: root.videoPath
        paused: root.shouldPause
        playbackRate: root.playbackRate
        fillMode: root.fillMode
        backgroundColor: root.backgroundColor
    }
}
