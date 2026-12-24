> Atualização Fase 16: os separadores Rotas e Route Explorer, o Relay e a rota por aplicação foram removidos da interface. O motor mantém-se.

# Smart Gaming Routing — Etapas 1 + 2 (Fase 15b)

Âmbito aprovado: **Smart Route Engine direto + Best Local Interface + modo automático ao clicar em «Jogar»**.
Relay Network e roteamento por aplicação **não** estão implementados (ver estados).

## Estados por funcionalidade

| Funcionalidade | Estado |
|---|---|
| Motor de pontuação, elegibilidade, histerese, máquina de estados (lógica pura) | Implemented — testada em Linux (182 verificações, ASan/UBSan) |
| Deteção do jogo (nome + caminho + PID + hora de criação) | Implemented — Not tested on Windows |
| Medição do caminho direto (ICMP) e Route Explorer (traceroute ICMP) | Implemented — Not tested on Windows |
| Best Local Interface (medição por interface, rota /32 gerida, verificação, rollback) | Implemented — Not tested on Windows |
| Botão «Jogar» (exe configurado ou URI oficial do Epic Launcher) | Implemented — Not tested on Windows; URI não verificado |
| Definições «Network Routing» + estado honesto de cada controlo | Implemented — UI validada em harness, não em Windows |
| Relay Network (WireGuard, servidores, carga) | Requires relay infrastructure — não implementado |
| Per-app routing / separar jogo do resto do tráfego | Requires signed driver — não implementado |
| Iniciar monitorização com o Windows | Unavailable — não implementado (nada corre no arranque) |

## Arquitetura
- `Core/Route/*.h` — lógica pura sem Qt (pontuação, histerese, estados, catálogo de jogos, ledger de rotas, definições). Testada em `Tests/route_tests.cpp`.
- `Core/Route/RouteSystem.*` — IP Helper (interfaces, `GetBestRoute2`, `CreateIpForwardEntry2`, traceroute ICMP, TCP table, processos).
- `Core/Route/RouteEngine.*` — QObject exposto ao QML como `routeEngine` (workers com QtConcurrent).
- UI: `GamingRoutePage`, `RouteSettingControl`, `NetworkRoutingRows`; secção «Network Routing» nas Definições.

## Regras cumpridas
- Predefinição: **Monitor Only**; nada muda após instalar sem ativares.
- Uma rota só é anunciada como ativa depois de aplicada, relida da tabela, confirmada (nexthop/interface, contadores, sondas sem origem fixa) e re-medida (melhoria p95 e perda). Falhou → rollback automático.
- Só rotas **/32** para IP público; nunca rota por defeito; nunca `route flush`. Remove-se apenas o que o VYTRIX criou (ledger `managed-routes.txt`). Rotas não persistentes (desaparecem no reboot).
- A rota aplicada vale para o **IP de diagnóstico/endpoint TCP observado** — **não** afeta o servidor da partida. O servidor UDP da sessão não é observável pela tabela TCP: «Servidor da sessão não identificado».
- Os hostnames `ping-gb/fr/de.ds.on.epicgames.com` são só diagnóstico.
- Trocar de interface muda IP de origem: sempre «disruptiva»; por defeito só recomendação durante a sessão (`deferDisruptive`).
- Sem injeção, leitura de memória ou contorno de anti-cheat. Compatibilidade com anti-cheat: **não testada**.
- Pontuação: elegibilidade primeiro; depois 40 % p95, 25 % jitter, 25 % perda, 10 % estabilidade. Troca: ≥3 janelas, ≥8 ms e ≥12 %, cooldown 60 s, máx. 4/h, cooldown de falha 300 s.

## Limitações conhecidas (honestas)
1. As operações de rota correm **no próprio processo** com a app elevada (não via serviço privilegiado: o protocolo do serviço tem structs fixas). Sem administrador → «Needs administrator».
2. Nenhum código Windows/Qt desta etapa foi compilado com MSVC — só `-fsyntax-only` com Qt 6.4 em Linux e mingw para o código não-Qt. Pode haver erros de compilação para corrigir.
3. Nada foi executado em Windows real; comportamento de `CreateIpForwardEntry2` com VPN/Wi-Fi+Ethernet por testar.
4. Sem Relay, o ganho só existe quando outra interface local for realmente melhor. Se não for, o VYTRIX diz «Direct».
5. Medições de interfaces alternativas são indicativas (ICMP com origem fixa).

## Testes
`vytrix_route_tests` (CTest `route_engine`): 182 verificações, 0 falhas. `vytrix_net_tests`: sem alterações.
