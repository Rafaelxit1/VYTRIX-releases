import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Vytrix.UI

PageBase {
    id: root

    title: "DNS"
    subtitle: "Benchmark de consultas reais, DNS por adaptador e DNS over HTTPS"

    property string selectedAdapterId: ""
    function selectedAdapterName() {
        var a = networkManager.adapters || []
        for (var k = 0; k < a.length; ++k)
            if (a[k].id === selectedAdapterId) return a[k].name
        return selectedAdapterId
    }
    property string selectedProviderId: "cloudflare"
    property bool enableDoh: false
    property bool confirmApply: false
    property bool includeV6: false

    // IPv4 unicast do adaptador escolhido (o benchmark IPv4 sai por ele).
    function selectedSourceIPv4() {
        for (var i = 0; i < networkManager.adapters.length; ++i) {
            var a = networkManager.adapters[i]
            if (a.id !== selectedAdapterId) continue
            var parts = String(a.ipv4).split(", ")
            for (var j = 0; j < parts.length; ++j)
                if (/^\d+\.\d+\.\d+\.\d+$/.test(parts[j]) && parts[j].indexOf("169.254.") !== 0) return parts[j]
        }
        return ""
    }

    readonly property var providers: [
        { id: "cloudflare", name: "Cloudflare", primary: "1.1.1.1", secondary: "1.0.0.1" },
        { id: "google", name: "Google", primary: "8.8.8.8", secondary: "8.8.4.4" },
        { id: "quad9", name: "Quad9", primary: "9.9.9.9", secondary: "149.112.112.112" }
    ]

    readonly property var selectedProvider: selectedProviderId === "google" ? providers[1]
        : selectedProviderId === "quad9" ? providers[2] : providers[0]
    readonly property bool selectedSupportsDoh: {
        for (var i = 0; i < networkManager.adapters.length; ++i) {
            var item = networkManager.adapters[i]
            if (item.id === selectedAdapterId)
                return item.supportsDoh === true
        }
        return false
    }

    function selectFirstAdapter() {
        var selectedStillAvailable = false
        for (var i = 0; i < networkManager.adapters.length; ++i) {
            var currentItem = networkManager.adapters[i]
            if (currentItem.id === selectedAdapterId && currentItem.up && currentItem.supportsDns) {
                selectedStillAvailable = true
                break
            }
        }
        if (selectedStillAvailable) return
        selectedAdapterId = ""
        for (var j = 0; j < networkManager.adapters.length; ++j) {
            var item = networkManager.adapters[j]
            if (item.up && item.supportsDns) {
                selectedAdapterId = item.id
                return
            }
        }
    }

    Component.onCompleted: {
        networkManager.refresh()
        selectFirstAdapter()
    }
    onVisibleChanged: if (visible) {
        networkManager.refresh()
        selectFirstAdapter()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 13

        RowLayout {
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                text: networkManager.status
                color: Theme.textDim
                font.pixelSize: 11
                elide: Text.ElideRight
            }
            GlassButton { text: "Atualizar"; onClicked: { networkManager.refresh(); root.selectFirstAdapter() } }
        }

        Flickable {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: width
            contentHeight: dnsColumn.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            Controls.ScrollBar.vertical: GlassScrollBar { }

            ColumnLayout {
                id: dnsColumn
                width: parent.width
                spacing: 12

                GlassCard {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 132
                    hoverable: false
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 8
                        RowLayout {
                            Layout.fillWidth: true
                            Text {
                                text: "1. Selecionar adaptador"
                                color: Theme.text
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }
                            Item { Layout.fillWidth: true }
                            RiskChip { risk: networkManager.isAdmin ? "safe" : "medium"; customText: networkManager.isAdmin ? "Administrador" : "UAC necessário" }
                        }
                        Flow {
                            Layout.fillWidth: true
                            spacing: 8
                            Repeater {
                                model: networkManager.adapters
                                delegate: GlassButton {
                                    required property var modelData
                                    visible: modelData.up && modelData.supportsDns
                                    text: modelData.name
                                    primary: root.selectedAdapterId === modelData.id
                                    enabled: modelData.up
                                    onClicked: {
                                        root.selectedAdapterId = modelData.id
                                        root.confirmApply = false
                                        if (!modelData.supportsDoh)
                                            root.enableDoh = false
                                    }
                                }
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            text: root.selectedAdapterId === "" ? "Não existe um adaptador ligado disponível." : "Selecionado: " + root.selectedAdapterName()
                            color: Theme.textDim
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                        }
                    }
                }

                GlassCard {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 206
                    hoverable: false
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 10
                        Text {
                            text: "2. Escolher fornecedor DNS IPv4"
                            color: Theme.text
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }
                        Segmented {
                            options: [
                                { v: "cloudflare", t: "Cloudflare" },
                                { v: "google", t: "Google" },
                                { v: "quad9", t: "Quad9" }
                            ]
                            current: root.selectedProviderId
                            onPicked: (value) => { root.selectedProviderId = value; root.confirmApply = false }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            Text {
                                Layout.fillWidth: true
                                text: root.selectedProvider.name + "  ·  IPv4: " + root.selectedProvider.primary + " / " + root.selectedProvider.secondary + "\nIPv6: não alterado nesta operação"
                                color: Theme.textDim
                                font.pixelSize: 11
                                wrapMode: Text.WordWrap
                            }
                            ColumnLayout {
                                spacing: 4
                                Text { text: "DNS over HTTPS"; color: Theme.text; font.pixelSize: 11; font.weight: Font.DemiBold }
                                GlassToggle {
                                    enabled: root.selectedSupportsDoh
                                    status: root.enableDoh ? "on" : "off"
                                    onToggleRequested: (wanted) => root.enableDoh = wanted
                                }
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            text: root.enableDoh && root.selectedSupportsDoh
                                ? "O DoH será aplicado aos servidores DNS IPv4. A configuração DNS IPv6 permanece completamente inalterada."
                                : !root.selectedSupportsDoh
                                    ? "Este adaptador/Windows não expõe a API DNS over HTTPS necessária. Podes continuar com DNS normal."
                                    : "DNS normal através de UDP/TCP. A ligação ao servidor DNS não fica cifrada pelo DoH."
                            color: root.enableDoh && root.selectedSupportsDoh ? Theme.success : Theme.warning
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                        }
                    }
                }

                GlassCard {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 190 + dnsLab.results.length * 38
                    hoverable: false
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 8
                        RowLayout {
                            Layout.fillWidth: true
                            Text { text: "3. Benchmark DNS (consultas reais a cada resolver)"; color: Theme.text; font.pixelSize: 14; font.weight: Font.DemiBold }
                            HelpTip { text: "Envia consultas DNS por UDP/53 diretamente a cada resolver (não é ping ICMP), com aquecimento e ordem rotativa entre rondas. Mede o tempo PC ↔ resolver agora, nesta rede; não é o ping do jogo e não mede DoH." }
                            Item { Layout.fillWidth: true }
                            Text { text: "IPv6"; color: Theme.textDim; font.pixelSize: 11 }
                            GlassToggle { status: root.includeV6 ? "on" : "off"; onToggleRequested: (w) => root.includeV6 = w }
                            GlassButton { text: "Cancelar"; visible: dnsLab.busy; onClicked: dnsLab.cancel() }
                            GlassButton {
                                text: dnsLab.busy ? "A testar…" : "Analisar DNS"
                                primary: true
                                enabled: !dnsLab.busy && root.selectedAdapterId !== ""
                                onClicked: dnsLab.run(root.selectedSourceIPv4(), root.includeV6)
                            }
                        }
                        Rectangle {
                            Layout.fillWidth: true; Layout.preferredHeight: 4; radius: 2; visible: dnsLab.busy; color: Theme.chip
                            Rectangle { width: parent.width * dnsLab.progress; height: parent.height; radius: 2; color: Theme.accent }
                        }
                        Text {
                            Layout.fillWidth: true
                            visible: dnsLab.measuredAt !== "" || dnsLab.busy
                            text: dnsLab.busy ? dnsLab.status : "Medido em " + dnsLab.measuredAt + " via " + dnsLab.measuredVia + " · catálogo " + dnsLab.catalogVersion
                            color: Theme.textDim; font.pixelSize: 11; wrapMode: Text.WordWrap
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            visible: dnsLab.results.length > 0
                            Text { Layout.preferredWidth: 150; text: "Fornecedor"; color: Theme.textDim; font.pixelSize: 11 }
                            Text { Layout.preferredWidth: 80; text: "Mediana"; color: Theme.textDim; font.pixelSize: 11 }
                            Text { Layout.preferredWidth: 80; text: "P95"; color: Theme.textDim; font.pixelSize: 11 }
                            Text { Layout.preferredWidth: 80; text: "Sucesso"; color: Theme.textDim; font.pixelSize: 11 }
                            Text { Layout.preferredWidth: 80; text: "Timeouts"; color: Theme.textDim; font.pixelSize: 11 }
                            Text { Layout.fillWidth: true; text: "Estado"; color: Theme.textDim; font.pixelSize: 11 }
                        }
                        Repeater {
                            model: dnsLab.results
                            delegate: RowLayout {
                                required property var modelData
                                Layout.fillWidth: true
                                Layout.preferredHeight: 30
                                ColumnLayout {
                                    Layout.preferredWidth: 150; spacing: 0
                                    Text { text: modelData.label; color: Theme.text; font.pixelSize: 12; font.weight: Font.DemiBold; elide: Text.ElideRight }
                                    Text { text: modelData.server; color: Theme.textDim; font.pixelSize: 11 }
                                }
                                Text { Layout.preferredWidth: 80; color: Theme.text; font.pixelSize: 12; text: modelData.hasRtt ? modelData.medianMs.toFixed(1) + " ms" : "—" }
                                Text { Layout.preferredWidth: 80; color: Theme.text; font.pixelSize: 12; text: modelData.hasRtt ? modelData.p95Ms.toFixed(1) + " ms" : "—" }
                                Text { Layout.preferredWidth: 80; color: Theme.text; font.pixelSize: 12; text: modelData.successPct.toFixed(0) + " %" }
                                Text { Layout.preferredWidth: 80; color: modelData.timeouts > 0 ? Theme.warning : Theme.textDim; font.pixelSize: 12; text: modelData.timeouts + " de " + modelData.measured }
                                RiskChip { customText: modelData.state; customColor: modelData.best ? Theme.success : modelData.hasRtt && modelData.successPct >= 90 ? Theme.accent : Theme.warning }
                                Item { Layout.fillWidth: true }
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            visible: dnsLab.verdict !== ""
                            text: dnsLab.verdict
                            color: dnsLab.bestProviderId !== "" ? Theme.success : Theme.textDim
                            font.pixelSize: 11; wrapMode: Text.WordWrap
                        }
                        Text {
                            Layout.fillWidth: true
                            visible: dnsLab.results.length === 0 && !dnsLab.busy
                            text: "Ainda não foi medido nada. Os valores aparecem depois de «Analisar DNS»; um IPv6 sem rota funcional aparece como indisponível e não invalida o IPv4."
                            color: Theme.textDim; font.pixelSize: 11; wrapMode: Text.WordWrap
                        }
                    }
                }

                GlassCard {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 154
                    hoverable: false
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 9
                        Text {
                            text: "4. Aplicar e restaurar"
                            color: Theme.text
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }
                        Text {
                            Layout.fillWidth: true
                            text: "O VYTRIX guarda o DNS IPv4 original e as propriedades DoH antes de escrever. A configuração DNS IPv6 permanece intacta. O restauro repõe os valores IPv4 originais, incluindo DNS automático quando aplicável."
                            color: Theme.textDim
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            GlassButton {
                                text: root.confirmApply ? "Confirmar aplicação" : "Aplicar DNS selecionado"
                                primary: true
                                enabled: root.selectedAdapterId !== "" && networkManager.isAdmin && networkManager.stateReady && (!root.enableDoh || root.selectedSupportsDoh)
                                onClicked: {
                                    if (!root.confirmApply) root.confirmApply = true
                                    else {
                                        root.confirmApply = false
                                        networkManager.applyDnsPreset(root.selectedAdapterId, root.selectedProviderId, root.enableDoh)
                                    }
                                }
                            }
                            GlassButton {
                                text: "Cancelar"
                                visible: root.confirmApply
                                onClicked: root.confirmApply = false
                            }
                            GlassButton {
                                text: "Restaurar DNS original"
                                danger: true
                                enabled: root.selectedAdapterId !== "" && networkManager.isAdmin && networkManager.stateReady && networkManager.hasDnsSnapshot(root.selectedAdapterId)
                                onClicked: networkManager.restoreDns(root.selectedAdapterId)
                            }
                        }
                    }
                }

                GlassCard {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 90
                    hoverable: false
                    Text {
                        anchors.fill: parent
                        text: "Importante: um DNS mais rápido pode reduzir o tempo de resolução de nomes, mas não reduz automaticamente o ping já estabelecido de uma sessão de jogo. O melhor servidor depende da localização, ISP e rota. Não existe um DNS universalmente mais rápido."
                        color: Theme.warning
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }
        }
    }
}
