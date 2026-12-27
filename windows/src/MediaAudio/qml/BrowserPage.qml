import QtQuick
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design
import Amvon.MediaAudio

/// Takes the place of the slides: address, the page, and what of it people see.
Item {
    id: root
    readonly property Browser page: Media.browser
    readonly property bool isOn: page.air === "on" || page.air === "starting"
    readonly property bool isRoomy: width > 640
    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // MARK: Bar
        RowLayout {
            Layout.fillWidth: true; Layout.preferredHeight: 44; Layout.maximumHeight: 44; Layout.leftMargin: DS.space.m; Layout.rightMargin: DS.space.m
            spacing: 2
            IconButton { symbol: "chevron.left"; label: "Back"; key: Fonts.main + "["; enabled: root.page.canGoBack && !root.page.isOnStage; onClicked: root.page.back() }
            IconButton { symbol: "chevron.right"; label: "Forward"; key: Fonts.main + "]"; enabled: root.page.canGoForward && !root.page.isOnStage; onClicked: root.page.forward() }
            IconButton { symbol: root.page.isLoading ? "xmark" : "arrow.clockwise"; label: root.page.isLoading ? "Stop loading" : "Reload the page"; key: root.page.isLoading ? "" : Fonts.main + "R"; enabled: root.page.isOpen && !root.page.isOnStage; onClicked: root.page.isLoading ? root.page.stopLoading() : root.page.reload() }
            AddressField { Layout.fillWidth: true; Layout.minimumWidth: 90; Layout.leftMargin: DS.space.s; Layout.rightMargin: DS.space.s; enabled: !root.page.isOnStage }
            IconButton {
                visible: !root.isOn; enabled: root.page.isOpen; active: root.page.listens
                symbol: active ? "speaker.wave.2" : "speaker.slash"; label: active ? "You hear the page. Click to silence it." : "The page is silent until it is on screen. Click to listen now."
                onClicked: root.page.listens = !root.page.listens
            }
            IconButton {
                id: more
                symbol: "ellipsis"; label: "More"; onClicked: menu.popup(more, 0, more.height + 4)
                DSMenu {
                    id: menu
                    DSMenuItem { text: "Start page"; onTriggered: root.page.close() }
                    DSMenuItem { text: "Open in your own browser"; enabled: root.page.address !== ""; onTriggered: root.page.openOutside() }
                    DSMenuItem { text: "Copy address"; enabled: root.page.address !== ""; onTriggered: root.page.copyAddress() }
                    DSMenuSeparator {}
                    DSMenuItem { text: "Larger"; key: Fonts.main + "+"; onTriggered: root.page.zoom(1) }
                    DSMenuItem { text: "Smaller"; key: Fonts.main + "−"; onTriggered: root.page.zoom(-1) }
                    DSMenuItem { text: "Actual size"; key: Fonts.main + "0"; onTriggered: root.page.zoom(0) }
                    DSMenuSeparator {}
                    DSMenuItem { text: "Remove cookies and sign-ins…"; onTriggered: ask.ask("Remove cookies and sign-ins?", "You will be signed out of every site in this browser. Your other browsers are not affected.", "Remove", () => root.page.forgetEverything()) }
                }
            }
            Segments {
                visible: root.page.hasVideo && root.page.problem === "" && root.isRoomy
                Layout.rightMargin: DS.space.s
                items: [{ value: false, title: "Video" }, { value: true, title: "Page" }]
                value: root.page.wantsPage
                onPicked: v => root.page.wantsPage = v
                HoverHandler { id: over }
                Tip { text: "What people see: the video alone, filling the screen, or the whole page"; shown: over.hovered }
            }
            DSButton {
                kind: root.isOn ? "live" : "primary"; dot: root.isOn ? "#ffffff" : "transparent"
                symbol: root.isOn || root.isRoomy ? "" : "play.rectangle"
                text: root.isOn ? "On screen" : root.isRoomy ? "Show on screen" : ""
                tip: root.isOn ? "Take it off the screen" : root.page.showsVideo ? "Show the video alone, filling the screen" : "Show the page"; key: Fonts.main + "Shift+W"
                enabled: root.page.isOpen && root.page.problem === "" && !root.page.isMissing && root.page.air !== "leaving"
                Accessible.name: root.isOn ? "On screen. Take it off." : "Show on screen"
                onClicked: root.page.toggle()
            }
        }
        Hairline {
            Rectangle { visible: root.page.isLoading; height: 1; width: parent.width * root.page.progress; color: "#ffffff"; Behavior on width { NumberAnimation { duration: DS.quick } } }
        }

        // MARK: Page
        Item {
            Layout.fillWidth: true; Layout.fillHeight: true
            Loader {
                anchors.fill: parent
                sourceComponent: root.page.isMissing ? missing : root.page.problem !== "" ? broken : !root.page.isOpen ? start : root.page.isOnStage ? onAir : under
            }
            NoticeBar { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: implicitHeight; Rectangle { z: -1; anchors.fill: parent; color: DS.popup; Hairline { width: parent.width } } }
        }
        Component { id: missing; EmptyState { symbol: "globe"; title: "The browser needs WebView2"; hint: "Pages are shown with a free part of Windows from Microsoft, the WebView2 Runtime, and this computer does not have it. Install it, then try again."; DSButton { text: "Get it from Microsoft"; kind: "primary"; onClicked: root.page.getEngine() } DSButton { text: "Try again"; kind: "outline"; onClicked: root.page.address !== "" ? root.page.reload() : root.page.openHome(Media.settings.webSearch) } } }
        Component { id: broken; EmptyState { symbol: "wifi.exclamationmark"; title: "The page did not open"; hint: root.page.problem; DSButton { text: "Try again"; kind: "primary"; onClicked: root.page.reload() } DSButton { text: "Start page"; kind: "outline"; onClicked: root.page.close() } } }
        Component { id: start; EmptyState { symbol: "globe"; title: "Browser"; hint: "Search or type an address above. People see and hear nothing of it until you press “Show on screen”."; DSButton { text: "YouTube"; kind: "primary"; onClicked: root.page.openHome("youtube") } DSButton { text: "Google"; kind: "outline"; onClicked: root.page.openHome("google") } } }
        Component { id: onAir; Rectangle { color: "#000000"; FeedView { anchors.fill: parent; input: Media.browserInput; Accessible.role: Accessible.Graphic; Accessible.name: "The video as people see it" } } }
        Component { id: under; Rectangle { color: "#000000"; PagePanel { objectName: "page"; anchors.fill: parent; clip: true; browser: root.page; Accessible.role: Accessible.WebDocument; Accessible.name: "Web page" } } }

        // MARK: What people see
        Hairline { visible: strip.visible }
        RowLayout {
            id: strip
            readonly property bool isUnseen: root.page.air === "on" && !App.live.audienceEnabled
            visible: root.page.air !== "off"
            Layout.fillWidth: true; Layout.preferredHeight: 36; Layout.maximumHeight: 36; Layout.leftMargin: DS.space.xl; Layout.rightMargin: DS.space.xl
            spacing: DS.space.m
            Rectangle { Layout.preferredWidth: 7; Layout.preferredHeight: 7; radius: 3.5; color: strip.isUnseen ? DS.warn : root.page.air === "on" ? DS.live : DS.ink4 }
            Text {
                text: root.page.air === "starting" ? "Getting ready…" : root.page.air === "leaving" ? "Leaving the screen…" : strip.isUnseen ? "Audience is off. Only the preview shows it." : root.page.isOnStage ? "People see the video alone" : "People see the page as it is here"
                font: DS.small; color: DS.ink2; elide: Text.ElideRight; Layout.fillWidth: !turnOn.visible; Layout.maximumWidth: implicitWidth + 1
            }
            LinkButton { id: turnOn; visible: strip.isUnseen; text: "Turn on Audience"; onClicked: App.live.audienceEnabled = true }
            Item { Layout.fillWidth: true }
            Symbol { visible: loudness.visible; name: "speaker.wave.1"; size: 14; color: DS.ink3 }
            SlimSlider { id: loudness; visible: root.page.isOnStage && root.page.air === "on"; Layout.preferredWidth: 96; value: root.page.volume; onMoved: root.page.volume = value; label: "Volume of the video" }
        }
    }

    Ask { id: ask }
    // What the page itself wants to know.
    Modal {
        id: question
        readonly property var now: root.page.question
        property bool isAnswered: false
        function reply(ok) { isAnswered = true; root.page.answer(ok, typed.text) }
        width: 380
        title: now.title || ""
        Connections { target: root.page; function onQuestionChanged() { if (root.page.question.title !== undefined) { question.isAnswered = false; typed.text = root.page.question.preset; question.open(); if (typed.visible) typed.forceActiveFocus() } else question.close() } }
        onClosed: if (!isAnswered) root.page.answer(false)
        ColumnLayout {
            width: parent.width
            spacing: DS.space.m
            Text { Layout.fillWidth: true; Layout.leftMargin: DS.space.xxl; Layout.rightMargin: DS.space.xxl; text: question.now.words || ""; font: DS.body; color: DS.ink2; wrapMode: Text.Wrap; textFormat: Text.PlainText; maximumLineCount: 12; elide: Text.ElideRight }
            TextBox { id: typed; visible: question.now.types === true; Layout.fillWidth: true; Layout.leftMargin: DS.space.xxl; Layout.rightMargin: DS.space.xxl; onAccepted: question.reply(true) }
        }
        footer: [
            DSButton { text: "OK"; kind: "primary"; onClicked: question.reply(true) },
            DSButton { visible: question.now.cancels === true; text: "Cancel"; kind: "outline"; onClicked: question.reply(false) }
        ]
    }
}
