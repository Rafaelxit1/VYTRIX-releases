# VYTRIX Fase 15 — Especificação 01 (DNS · RAM · Connections · Monitor)

Estado: integrado sobre a Fase 14. **O código Windows/Qt desta fase não foi compilado** (o ambiente de desenvolvimento não tem Qt nem MSVC). O motor puro está testado (140 verificações, 0 falhas, incluindo UDP real em loopback e fuzz).

## Novo
- **DNS Optimizer**: benchmark multi-resolver (Cloudflare, Google, Quad9) com consultas UDP reais, mediana, P95, sucesso, timeouts, ordem rotativa por ronda, IPv6 opcional (só medição). Só declara vencedor com diferença consistente. Catálogo em `Catalog/dns_providers.json`.
- **Network Monitor**: alvo escolhido pela utilizadora, gateway + destino, RTT mediano, P95, jitter VYTRIX, perda observada, diagnóstico prudente. Timeouts nunca aparecem como 0 ms. Exportação CSV/JSON só a pedido, com opção de ocultar IPs privados.
- **Connections (Lite)**: perfis locais (`connections.json`), análise de rota (GetBestRoute2), comparação entre interfaces com 3 rondas, tracert/pathping só a pedido.
- **RAM Cleaner**: memória física/commit, pressão, aplicações por Working Set; fecha só via WM_CLOSE com confirmação; limpa apenas temporários do próprio VYTRIX.

## Não implementado, de propósito
- Sem `EmptyWorkingSet`, sem `TerminateProcess`, sem alterar rotas, sem troca automática de interface, sem Multipath (mostrado como «Indisponível»).
- DNS IPv6 não é aplicado (IPv6 fica intacto); a aplicação/restauro continua no `NetworkManager` (snapshot + rollback).
- Elevação mantém o modelo existente (não há helper UAC por operação).
- A comparação entre interfaces usa o IP de origem de cada adaptador; é indicativa.

## Ficheiros
`Core/Net/*`, `Core/Memory/*`, `Catalog/dns_providers.json`, `Tests/net_tests.cpp`, `UI/Windows/{Monitor,Ram,Connections}Page.qml`, `UI/Components/{InputBox,HelpTip,StatTile,RttChart}.qml`. Alterados: `DnsPage`, `Sidebar`, `Main`, `CommandPalette`, `App/main.cpp`, CMake.

## Próximo passo
Correr `build.bat` e enviar os erros de compilação (se houver). A especificação 02 ainda não foi iniciada.

## Fase 15b — Smart Gaming Routing (Etapas 1+2)
Ver `Docs/SMART-GAMING-ROUTING.md`. Novo: página «Gaming Route», secção «Network Routing» nas Definições, `Core/Route/*`, testes `route_tests`.
