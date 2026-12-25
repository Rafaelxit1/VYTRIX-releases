import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Vytrix.UI

PageBase {
    id: root

    title: "DNS"
    subtitle: "Classifica os servidores DNS com consultas reais e aplica o escolhido de forma reversível"

    property string selectedAdapterId: ""
    property string selectedProviderId: "cloudflare"
    property bool enableDoh: false
    property bool confirmApply: false
    property bool includeV6: false
    property string pendingProviderId: ""

    function selectedAdapterName() {
        var a = networkManager.adapters || [];
        for (var k = 0; k < a.length; ++k)
            if (a[k].id === selectedAdapterId)
                return a[k].name;
        return selectedAdapterId;
    }
    function selectedSourceIPv4() {
        for (var i = 0; i < networkManager.adapters.length; ++i) {
            var a = networkManager.adapters[i];
            if (a.id !== selectedAdapterId)
                continue;
            var parts = String(a.ipv4).split(", ");
            for (var j = 0; j < parts.length; ++j)
                if (/^\d+\.\d+\.\d+\.\d+$/.test(parts[j]) && parts[j].indexOf("169.254.") !== 0)
                    return parts[j];
        }
        return "";
    }
    readonly property var providers: [
        {
            id: "cloudflare",
            name: "Cloudflare",
            primary: "1.1.1.1",
            secondary: "1.0.0.1"
        },
        {
            id: "google",
            name: "Google",
            primary: "8.8.8.8",
            secondary: "8.8.4.4"
        },
        {
            id: "quad9",
            name: "Quad9",
            primary: "9.9.9.9",
            secondary: "149.112.112.112"
        }
    ]
    function providerById(id) {
        for (var i = 0; i < providers.length; ++i)
            if (providers[i].id === id)
                return providers[i];
        return providers[0];
    }
    readonly property var rankedResults: {
        var rows = [];
        var src = dnsLab.results || [];
        for (var i = 0; i < src.length; ++i) {
            var r = src[i];
            if (r.family === "IPv6")
                continue;
            rows.push(r);
        }
        rows.sort(function (a, b) {
            var am = a.hasRtt ? a.medianMs : 9999;
            var bm = b.hasRtt ? b.medianMs : 9999;
            return am - bm;
        });
        if (rows.length === 0) {
            for (var p = 0; p < providers.length; ++p)
                rows.push({
                    providerId: providers[p].id,
                    label: providers[p].name,
                    server: providers[p].primary + " / " + providers[p].secondary,
                    hasRtt: false,
                    medianMs: -1,
                    best: false,
                    state: "Por medir"
                });
        }
        return rows;
    }
    readonly property bool selectedSupportsDoh: {
        for (var i = 0; i < networkManager.adapters.length; ++i) {
            var item = networkManager.adapters[i];
            if (item.id === selectedAdapterId)
                return item.supportsDoh === true;
        }
        return false;
    }
    function selectFirstAdapter() {
        var selectedStillAvailable = false;
        for (var i = 0; i < networkManager.adapters.length; ++i) {
            var currentItem = networkManager.adapters[i];
            if (currentItem.id === selectedAdapterId && currentItem.up && currentItem.supportsDns) {
                selectedStillAvailable = true;
                break;
            }
        }
        if (selectedStillAvailable)
            return;
        selectedAdapterId = "";
        for (var j = 0; j < networkManager.adapters.length; ++j) {
            var item = networkManager.adapters[j];
            if (item.up && item.supportsDns) {
                selectedAdapterId = item.id;
                return;
            }
        }
    }
    function classify() {
        if (root.selectedAdapterId === "")
            return;
        dnsLab.run(root.selectedSourceIPv4(), root.includeV6);
    }

    Component.onCompleted: {
        networkManager.refresh();
        selectFirstAdapter();
    }
    onVisibleChanged: if (visible) {
        networkManager.refresh();
        selectFirstAdapter();
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.gap

        GlassCard {
            Layout.fillWidth: true
            Layout.preferredHeight: 64
            hoverable: false
            RowLayout {
                anchors.fill: parent
                spacing: 10
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text {
                        text: "Classificar servidores DNS"
                        color: Theme.text
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                    }
                    Text {
                        text: dnsLab.busy ? dnsLab.status : dnsLab.measuredAt !== "" ? "Atualizado " + dnsLab.measuredAt : "Ainda não classificado"
                        color: Theme.textDim
                        font.pixelSize: 12
                    }
                }
                GlassButton {
                    text: "↻"
                    enabled: !dnsLab.busy && root.selectedAdapterId !== ""
                    onClicked: root.classify()
                }
                GlassButton {
                    text: dnsLab.busy ? "A classificar…" : "Classificar servidores DNS"
                    primary: true
                    enabled: !dnsLab.busy && root.selectedAdapterId !== ""
                    onClicked: root.classify()
                }
                GlassButton {
                    text: "Restaurar padrão do Windows"
                    enabled: root.selectedAdapterId !== "" && networkManager.isAdmin && networkManager.stateReady && networkManager.hasDnsSnapshot(root.selectedAdapterId)
                    onClicked: networkManager.restoreDns(root.selectedAdapterId)
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Text {
                text: "Adaptador"
                color: Theme.textDim
                font.pixelSize: 12
            }
            Repeater {
                model: networkManager.adapters
                delegate: GlassButton {
                    required property var modelData
                    visible: modelData.up && modelData.supportsDns
                    text: modelData.name
                    primary: root.selectedAdapterId === modelData.id
                    onClicked: {
                        root.selectedAdapterId = modelData.id;
                        root.confirmApply = false;
                        if (!modelData.supportsDoh)
                            root.enableDoh = false;
                    }
                }
            }
            Item {
                Layout.fillWidth: true
            }
            Text {
                text: "IPv6"
                color: Theme.textDim
                font.pixelSize: 11
            }
            GlassToggle {
                status: root.includeV6 ? "on" : "off"
                onToggleRequested: w => root.includeV6 = w
            }
            Text {
                text: "DoH"
                color: Theme.textDim
                font.pixelSize: 11
            }
            GlassToggle {
                enabled: root.selectedSupportsDoh
                status: root.enableDoh ? "on" : "off"
                onToggleRequested: wanted => root.enableDoh = wanted
            }
        }

        Flickable {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: width
            contentHeight: rankCol.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            interactive: true
            flickableDirection: Flickable.VerticalFlick
            Controls.ScrollBar.vertical: GlassScrollBar {}

            ColumnLayout {
                id: rankCol
                width: parent.width
                spacing: 8

                Repeater {
                    model: root.rankedResults
                    delegate: GlassCard {
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        Layout.preferredHeight: 64
                        hoverable: false
                        padding: 12
                        RowLayout {
                            anchors.fill: parent
                            spacing: 12
                            Rectangle {
                                width: 28
                                height: 28
                                radius: 14
                                color: Theme.chip
                                border.width: 1
                                border.color: Theme.glassBorder
                                Text {
                                    anchors.centerIn: parent
                                    text: String(index + 1)
                                    color: Theme.text
                                    font.pixelSize: 12
                                    font.weight: Font.DemiBold
                                }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1
                                RowLayout {
                                    spacing: 8
                                    Text {
                                        text: modelData.label
                                        color: Theme.text
                                        font.pixelSize: 14
                                        font.weight: Font.DemiBold
                                    }
                                    Text {
                                        text: modelData.server
                                        color: Theme.textDim
                                        font.pixelSize: 12
                                    }
                                    Rectangle {
                                        visible: index === 0 && modelData.hasRtt
                                        height: 20
                                        width: fastest.implicitWidth + 12
                                        radius: 4
                                        color: Qt.rgba(Theme.success.r, Theme.success.g, Theme.success.b, 0.16)
                                        Text {
                                            id: fastest
                                            anchors.centerIn: parent
                                            text: "Mais rápido"
                                            color: Theme.success
                                            font.pixelSize: 11
                                            font.weight: Font.DemiBold
                                        }
                                    }
                                }
                                Text {
                                    text: modelData.hasRtt ? "Mediana " + modelData.medianMs.toFixed(1) + " ms · sucesso " + Number(modelData.successPct || 0).toFixed(0) + " %" : (modelData.state || "Por medir")
                                    color: Theme.textDim
                                    font.pixelSize: 11
                                }
                            }
                            Text {
                                text: "Resp. média"
                                color: Theme.textDim
                                font.pixelSize: 12
                            }
                            Rectangle {
                                width: 8
                                height: 8
                                radius: 4
                                color: !modelData.hasRtt ? Theme.textDim : modelData.medianMs < 40 ? Theme.success : modelData.medianMs < 80 ? Theme.warning : Theme.danger
                            }
                            Text {
                                text: modelData.hasRtt ? modelData.medianMs.toFixed(0) + " ms" : "—"
                                color: Theme.text
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                            }
                            GlassButton {
                                text: root.pendingProviderId === modelData.providerId ? "Confirmar" : "Escolher"
                                primary: root.selectedProviderId === modelData.providerId
                                enabled: root.selectedAdapterId !== "" && networkManager.isAdmin && networkManager.stateReady
                                onClicked: {
                                    root.selectedProviderId = modelData.providerId;
                                    if (root.pendingProviderId !== modelData.providerId) {
                                        root.pendingProviderId = modelData.providerId;
                                    } else {
                                        root.pendingProviderId = "";
                                        networkManager.applyDnsPreset(root.selectedAdapterId, modelData.providerId, root.enableDoh);
                                    }
                                }
                            }
                        }
                    }
                }

                Text {
                    Layout.fillWidth: true
                    visible: dnsLab.verdict !== ""
                    text: dnsLab.verdict
                    color: Theme.textDim
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }
                Text {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    color: Theme.textDim
                    font.pixelSize: 11
                    text: "Um DNS mais rápido pode reduzir o tempo de resolução de nomes. Não reduz automaticamente o ping de uma sessão já estabelecida. O restauro repõe o DNS IPv4 original do Windows."
                }
            }
        }
    }
}
