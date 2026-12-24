# VYTRIX — Plano Geral (v1)

Este é o documento-mestre. Cada fase abaixo tem entregáveis e **critério de aceitação**: só passamos à seguinte quando o critério for cumprido no PC real.

---

## 1. Princípios (não negociáveis)

1. **Tudo é reversível.** Desligar um toggle = restaurar o valor ORIGINAL guardado (ou apagar a chave, se não existia).
2. **Tudo é verificado.** Depois de aplicar, o VYTRIX lê o estado real. Se não bateu certo, faz rollback e mostra o motivo.
3. **Nada escondido.** Cada tweak mostra exatamente o que altera (chave/serviço/valor antes → depois).
4. **Sem CMD/PowerShell visíveis.** APIs nativas do Windows. Último recurso: processo com `CREATE_NO_WINDOW`.
5. **Sem promessas falsas.** Ganhos só são anunciados com medição (Benchmark A/B).
6. **Opções arriscadas existem**, mas no separador **Expert**, com aviso, pré-visualização e reversão garantida (incluindo reversão automática no arranque).
7. **Sem injeção em jogos** (nada de hooks/DLLs nos processos). Compatível com EAC, BattlEye e Vanguard.
8. Defender, UAC e Windows Update **nunca** são desligados por completo.

---

## 2. Arquitetura final

### 2.1 Processos
| Processo | Permissões | Função |
|---|---|---|
| `VYTRIX.exe` | utilizador | Interface (Qt/QML), bandeja, notificações |
| `VytrixService.exe` | SYSTEM (serviço Windows) | Executa tweaks que precisam de admin (HKLM, serviços, BCD, drivers de rede, energia) |
| `VytrixAgent.exe` (opcional) | utilizador, arranca com o Windows | Deteção de jogos, perfis temporários, tweaks de HKCU |
| `VytrixRecovery.exe` | admin / Modo de Segurança | `--restore-all`: repõe tudo a partir da base de dados, mesmo com a UI avariada |

### 2.2 IPC UI ↔ Serviço
- Named pipe com ACL (só Administrators + utilizador interativo), mensagens assinadas por sessão.
- O serviço **só aceita IDs de tweaks do catálogo** (nunca comandos ou caminhos livres) → impede escalada de privilégios.
- Parâmetros validados por esquema (tipos, intervalos, GUIDs de adaptador existentes).

### 2.3 Pastas do código (evolução da estrutura atual)
```
Core/
  Engine/        TweakEngine, TweakDefinition, StateStore, Snapshot, Verifier, Watchdog
  Backends/      RegistryBackend, ServiceBackend, PowerBackend, AdapterBackend,
                 BcdBackend, TaskBackend, ProcessBackend, DnsBackend, WlanBackend,
                 DefenderBackend, GpuNvidiaBackend, GpuAmdBackend, PciBackend
  Ipc/           PipeServer, PipeClient, Protocol
  System/        WindowEffects, TrayController, SingleInstance (já existem)
  Monitor/       Cpu, Gpu, Ram, Disk, Network, Temperatures, Dpc, FrameTime
  Gaming/        GameDetector, GameProfile, GameLibrary
Service/         VytrixService (main do serviço)
Recovery/        VytrixRecovery
Catalog/         *.json  (definições dos tweaks, data-driven)
Modules/         um por secção da UI (Network, Optimizations, DNS, Tools, ...)
Database/        schema.sql + migrações
Tests/           unit + integração
```

### 2.4 Cada tweak é DADOS (JSON) + um backend
```json
{
  "id": "net.tcp.nodelay",
  "title": "TCP NoDelay / Ack imediato",
  "category": "network",
  "risk": "medium",            // safe | medium | expert
  "requires": { "minBuild": 19041, "needsAdmin": true },
  "reboot": false,
  "ops": [
    { "kind": "registry", "scope": "perInterface",
      "path": "HKLM\\SYSTEM\\CurrentControlSet\\Services\\Tcpip\\Parameters\\Interfaces\\{GUID}",
      "name": "TcpAckFrequency", "type": "dword", "on": 1 }
  ],
  "explain": "Envia ACKs de imediato. Só afeta ligações TCP.",
  "conflicts": [],
  "tags": ["ping", "tcp"]
}
```
Isto permite acrescentar 100 tweaks sem escrever C++ novo, exceto quando surge um backend novo.

### 2.5 Máquina de estados e REVERSÃO
Estados: `Unknown → Off ⇄ Processing ⇄ On` (+ `Drifted`).
- **Primeira ativação**: guarda *snapshot* (valor antes, tipo, "não existia?") em SQLite e num ficheiro de backup `.reg`/JSON fora da BD.
- **Desligar**: restaura o snapshot. Se o valor não existia → apaga. Se era REG_DWORD com outro valor → repõe esse.
- **Drift**: se o valor atual ≠ o que o VYTRIX aplicou (outro programa ou o Windows alterou), o tweak passa a `Drifted` e o utilizador escolhe: manter, reaplicar ou restaurar.
- **Reverter tudo / por sessão / por categoria** no Restore Center.
- **Desinstalar o VYTRIX** pergunta: "Reverter todas as alterações?"
- **Watchdog de arranque**: tweaks `expert` ficam "em prova". Se o Windows falhar 2 arranques seguidos (ou não chegar ao desktop em X min), o serviço/Recovery reverte-os. Só passam a "estáveis" após um arranque limpo.
- **Ponto de restauro** do Windows antes do primeiro tweak `medium/expert` de cada sessão.

### 2.6 Base de dados (SQLite)
`tweaks_state(id, state, applied_at, applied_value_json)` ·
`snapshots(id, tweak_id, scope_key, before_json, existed, created_at)` ·
`history(id, ts, tweak_id, action, ok, error, before, after)` ·
`profiles(id, name, game_exe, tweak_ids_json, temporary)` ·
`presets(id, name, game, json, builtin)` ·
`benchmarks(id, ts, label, game, avg_fps, p1_low, p01_low, frametime_json)` ·
`settings(key, value)`

---

## 3. Catálogo de tweaks

Legenda: 🟢 safe · 🟡 medium · 🔴 expert · ♻️ reinício necessário · [HKLM]/[HKCU]

### 3.1 Rede / Ping
| ID | O que faz | Mecanismo | Risco |
|---|---|---|---|
| net.adapter.eee | Desliga EEE / Green Ethernet | chaves do adaptador (`*EEE`, `EnableGreenEthernet`, `AdvancedEEE`) + restart do adaptador | 🟢 |
| net.adapter.pm | "Permitir desligar o dispositivo" off | `PnPCapabilities=24` + restart adaptador | 🟢 |
| net.adapter.intmod | Interrupt Moderation off/low | `*InterruptModeration` | 🟡 |
| net.adapter.lso | Large Send Offload off | `*LsoV2IPv4/IPv6`, `*LsoV1IPv4` | 🟡 |
| net.adapter.rss | RSS ligado + nº de filas | `*RSS`, `*NumRssQueues` | 🟡 |
| net.adapter.buffers | Receive/Transmit buffers | `*ReceiveBuffers`, `*TransmitBuffers` (dentro do min/max da placa) | 🟡 |
| net.adapter.flow | Flow Control off | `*FlowControl` | 🟡 |
| net.tcp.nodelay | Nagle off + ACK imediato | `TcpAckFrequency=1`, `TCPNoDelay=1`, `TcpDelAckTicks=0` por interface | 🟡 |
| net.tcp.autotune | Autotuning (normal/restricted/disabled) | WMI `MSFT_NetTCPSetting` | 🟡 |
| net.tcp.ecn_rsc_ts | ECN, RSC, timestamps | WMI `MSFT_NetTCPSetting` | 🟡 |
| net.tcp.congestion | CTCP / (BBRv2 se existir) | WMI `MSFT_NetTCPSetting` | 🟡 |
| net.tcp.timewait | `TcpTimedWaitDelay`, `MaxUserPort` | [HKLM] Tcpip\Parameters | 🟡 |
| net.mmcss.throttle | NetworkThrottlingIndex=0xFFFFFFFF | [HKLM] Multimedia\SystemProfile | 🟢 |
| net.mmcss.resp | SystemResponsiveness baixo | idem | 🟢 |
| net.mmcss.games | Tarefa "Games": GPU Priority 8, Priority 6, Scheduling High, SFIO High | [HKLM] ...\Tasks\Games | 🟢 |
| net.wifi.bgscan | Scan Wi-Fi em segundo plano off (picos de ping) | WLAN API `background_scan_enabled` | 🟢 |
| net.wifi.power | Poupança de energia Wi-Fi off, roaming mínimo | chaves do adaptador Wi-Fi | 🟢 |
| net.dns.apply | DNS (Cloudflare/Google/Quad9/custom) + DoH | IP Helper `SetInterfaceDnsSettings` | 🟢 |
| net.dns.noise | LLMNR, mDNS, NetBIOS off | políticas + chave NetBT por interface | 🟢 |
| net.ipv6.prefer4 | Preferir IPv4 sem remover IPv6 | `DisabledComponents=0x20` ♻️ | 🟡 |
| net.do.off | Delivery Optimization (upload P2P) off | política `DODownloadMode=0` | 🟢 |
| net.teredo.off | Teredo/ISATAP/6to4 off | WMI/serviço | 🟢 |
| net.qos.dscp | Política QoS/DSCP por jogo | `NetQosPolicy` (WMI) | 🟡 |
| net.mtu | MTU ótimo (descoberto sem fragmentação) | IP Helper `SetIpInterfaceEntry` | 🟡 |
| net.nic.msi | MSI mode na placa de rede | [HKLM] Enum\PCI\...\MessageSignaledInterruptProperties ♻️ | 🔴 |
| net.nic.affinity | Afinidade das interrupções da NIC fora do core 0 | `Affinity Policy` ♻️ | 🔴 |

### 3.2 CPU / Agendador / Energia
| ID | O que faz | Mecanismo | Risco |
|---|---|---|---|
| cpu.prisep | Win32PrioritySeparation (boost foreground) | [HKLM] PriorityControl | 🟡 |
| cpu.timer | Timer resolution 0,5 ms durante o jogo + `GlobalTimerResolutionRequests` | `NtSetTimerResolution` + [HKLM] kernel | 🟡 |
| cpu.game.prio | Prioridade/IO/Page priority persistentes por jogo | IFEO `PerfOptions` (`CpuPriorityClass`, `IoPriority`, `PagePriority`) | 🟢 |
| cpu.hybrid | Jogo nos P-cores, fora do EcoQoS | `SetProcessDefaultCpuSets`, `PROCESS_POWER_THROTTLING` | 🟡 |
| cpu.powerthrottle | Power Throttling off | [HKLM] Power\PowerThrottling `PowerThrottlingOff=1` | 🟡 |
| pwr.ultimate | Plano Ultimate Performance | `PowerDuplicateScheme` + `PowerSetActiveScheme` | 🟢 |
| pwr.minproc | Min. CPU 100%, EPP 0, boost agressivo | `PowerWriteACValueIndex` | 🟡 |
| pwr.parking | Core parking off | `CPMINCORES=100` | 🟡 |
| pwr.idle | Idle states off em AC (alto consumo/calor) | `IDLEDISABLE` | 🔴 |
| pwr.usb_pcie | USB selective suspend off, PCIe ASPM off | `PowerWriteACValueIndex` | 🟢 |
| pwr.sleep | Disco/ecrã sem suspensão durante o jogo | PowrProf | 🟢 |
| boot.dyntick | `disabledynamictick` | BCD WMI ♻️ | 🔴 |
| boot.platformtick | `useplatformtick` | BCD WMI ♻️ | 🔴 |
| boot.clearclock | Remover `useplatformclock` forçado | BCD WMI ♻️ | 🟡 |
| boot.hypervisor | `hypervisorlaunchtype off` (quebra WSL2/Docker) | BCD WMI ♻️ | 🔴 |
| sec.vbs | VBS/HVCI off | [HKLM] DeviceGuard ♻️ | 🔴 |
| sec.mitigations | Mitigações Spectre/Meltdown off | [HKLM] Memory Management `FeatureSettingsOverride(Mask)` ♻️ | 🔴 |
| cpu.fth | Fault Tolerant Heap off | [HKLM] FTH | 🟡 |

### 3.3 GPU / Gráficos
| ID | O que faz | Mecanismo | Risco |
|---|---|---|---|
| gpu.hags | HAGS on/off | [HKLM] GraphicsDrivers `HwSchMode` ♻️ | 🟡 |
| gpu.gamemode | Game Mode | [HKCU] GameBar | 🟢 |
| gpu.gamedvr | Game Bar / DVR / captura off | [HKCU] GameConfigStore + política `AllowGameDVR=0` | 🟢 |
| gpu.fso | Otimizações de ecrã inteiro off por jogo | [HKCU] AppCompatFlags\Layers + `GameDVR_FSEBehaviorMode` | 🟡 |
| gpu.pref | Preferência de GPU por jogo (portáteis) | [HKCU] DirectX\UserGpuPreferences | 🟢 |
| gpu.vrr | Otimizações para jogos em janela / VRR | [HKCU] DirectXUserGlobalSettings | 🟢 |
| gpu.mpo | MPO off | [HKLM] Dwm `OverlayTestMode=5` ♻️ | 🔴 |
| gpu.nv.profile | NVIDIA: baixa latência, max performance, threaded opt., texture quality | NVAPI DRS (perfil por jogo) | 🟡 |
| gpu.nv.shadercache | Tamanho da shader cache | NVAPI DRS | 🟢 |
| gpu.amd.profile | AMD: Anti-Lag, Chill off, etc. | ADLX | 🟡 |
| gpu.msi | MSI mode na GPU | [HKLM] Enum\PCI ♻️ | 🔴 |
| gpu.affinity | Afinidade das interrupções da GPU | `Affinity Policy` ♻️ | 🔴 |
| gpu.shaders | Limpar/reconstruir shader caches (DX, NVIDIA, AMD) | ficheiros | 🟢 |

### 3.4 Input
| ID | O que faz | Mecanismo | Risco |
|---|---|---|---|
| in.accel | Aceleração do rato off (curva 1:1 por escala DPI) | [HKCU] Mouse (`MouseSpeed`, `Threshold1/2`, `SmoothMouseX/YCurve`) | 🟢 |
| in.sticky | Atalhos de Sticky/Filter/Toggle Keys off | [HKCU] Accessibility | 🟢 |
| in.queues | `MouseDataQueueSize`, `KeyboardDataQueueSize` | [HKLM] mouclass/kbdclass | 🟡 |
| in.menudelay | `MenuShowDelay=0` | [HKCU] Desktop | 🟢 |

### 3.5 Serviços, tarefas e processos
Lista segura, com **deteção inteligente** ("só oferece desligar o Spooler se não houver impressoras").
| ID | O que faz | Risco |
|---|---|---|
| svc.diagtrack | DiagTrack / dmwappushservice (telemetria) | 🟢 |
| svc.sysmain | SysMain (só em SSD) | 🟡 |
| svc.wsearch | Windows Search (perde pesquisa rápida) | 🟡 |
| svc.spooler | Print Spooler (se sem impressoras) | 🟢 |
| svc.xbox | XblAuthManager, XblGameSave, XboxNetApiSvc (aviso para quem usa Game Pass/Store) | 🟡 |
| svc.misc | MapsBroker, Fax, RetailDemo, WerSvc, PcaSvc | 🟢 |
| svc.gameprofile | Suspender temporariamente serviços escolhidos enquanto o jogo corre; repor ao sair | 🟡 |
| task.telemetry | Tarefas de telemetria/CEIP/Appraiser | 🟢 |
| bg.apps | Apps em segundo plano, Widgets, Copilot, Edge Startup Boost, OneDrive start | 🟢 |
| bg.overlays | Gestão de overlays (Discord, GeForce, Steam) por perfil | 🟡 |
| bg.update | Adiar Windows Update / sem reinício automático durante o jogo | 🟡 |
| bg.notify | Não incomodar enquanto joga | 🟢 |
| startup.manager | Run/RunOnce/StartupApproved/tarefas/serviços com medição de impacto | 🟢 |

**Nunca tocar:** Defender (real-time), Windows Update (só adiar), RPC/DCOM, áudio, rede base, Event Log, Crypto, Plug and Play.

### 3.6 Visual do Windows, disco e memória
| ID | O que faz | Mecanismo | Risco |
|---|---|---|---|
| vfx.best | Efeitos visuais em desempenho (texto nítido) | [HKCU] VisualEffects + `SystemParametersInfo` | 🟢 |
| vfx.transp | Transparência do Windows off | [HKCU] Personalize | 🟢 |
| fs.lastaccess | NTFS last access off | [HKLM] FileSystem | 🟢 |
| fs.8dot3 | Nomes 8.3 off | [HKLM] FileSystem | 🟡 |
| pwr.hiber | Hibernação / Fast Startup off | `CallNtPowerInformation` | 🟢 |
| mem.pagefile | Pagefile fixo recomendado | WMI | 🟡 |
| mem.compress | Compressão de memória off | MMAgent API | 🟡 |
| mem.pagingexec | `DisablePagingExecutive` (≥16 GB RAM) | [HKLM] Memory Management | 🔴 |
| sec.defender.excl | Exclusões do Defender só para pasta/processo do jogo | WMI `MSFT_MpPreference` (falha se Tamper Protection) | 🟡 |
| clean.* | Temp, caches, shader caches, logs, WinSxS seguro | ficheiros | 🟢 |

---

## 4. Módulos que não são tweaks

- **Benchmark Engine**: PresentMon (ETW) → FPS médio, 1% e 0,1% lows, frametime; A/B automático "antes/depois" com relatório.
- **Network Monitor**: download/upload, latência, jitter, perda, bufferbloat (A–F), rota por salto (MTR), consumo por processo (ETW).
- **Hardware Monitor**: CPU/GPU/RAM/disco, temperaturas, clocks, power limit, **deteção de throttling**.
- **DPC/ISR Analyzer** (ETW): identifica o driver que causa microstutter.
- **PC Analysis / Smart Optimization**: lê hardware e Windows, recomenda tweaks (nunca aplica sozinho). Inclui verificação de drivers, RAM dual-channel, XMP/EXPO e checklist de BIOS (ReBAR, Above 4G, C-states).
- **Game Detection + Perfis**: observa arranque/fecho de processos; aplica o perfil do jogo (tweaks **temporários**) e restaura ao fechar. Crash do VYTRIX → o Agent/Service restaura na próxima vez.
- **Game Library/Launcher**: Steam, Epic, Riot, Battle.net, EA, Ubisoft, Xbox (leitura de manifests), capas, lançamento.
- **Uninstaller + System Cleaner**: lista de apps, resíduos (registo/ficheiros) com **pré-visualização** e ponto de restauro; nunca apaga saves, configs de jogos nem ficheiros pessoais.
- **Preset Center**: Competitive / Performance / Low Latency / Balanced / Custom por jogo; import/export `.vytrix`.
- **Restore Center**: histórico, estado anterior/atual, restaurar individual/tudo/por sessão, deteção de drift.

---

## 5. UI / Visual v2

- Acento **roxo neon** (#8a3dff) igual ao logótipo; temas: Roxo Neon (padrão), Azul Gelo, Verde Matrix, Claro.
- Luz que segue o cursor nos cartões, blur real, bordas luminosas, animações com física (spring).
- Ícones **SVG próprios** (em vez da fonte do Windows), fonte incluída no `.exe`.
- Gráficos ao vivo (ping, jitter, CPU, GPU, temperaturas, frametime).
- Cada tweak: cartão com título, **chip de risco** (🟢🟡🔴), "o que altera", botão **Ver detalhes** (antes → depois), toggle padrão, indicador de reinício.
- Separador **Expert** com aviso inicial e confirmação por tweak.
- Paleta de comandos (`Ctrl+K`), onboarding com análise do PC, modo desempenho (sem blur/animações), pausa de animações quando está na bandeja.
- Notificações com ação ("Desfazer").

---

## 6. Segurança, anti-cheat e legal

- Serviço assinado, pipe com ACL, catálogo fechado, sem execução de comandos arbitrários.
- Código e instalador **assinados** (evita SmartScreen); atualizações assinadas.
- Sem driver de kernel (evita conflitos com anti-cheat e BSODs). Se um dia for necessário, será uma fase própria.
- Telemetria: **desligada por defeito**, opcional e transparente.
- **Compat. anti-cheat**: Vanguard exige TPM/Secure Boot e alguns serviços; o VYTRIX avisa quando um tweak pode afetar um jogo instalado e não toca no que o anti-cheat exige.
- Lista de **mitos recusados** na app (reservar 20% de banda, "RAM cleaners", etc.).

---

## 7. Testes

- **Backends com interface** (`IRegistry`, `IServiceControl`, ...) → testes unitários com implementações falsas, sem tocar no Windows.
- Testes de integração em **VM (Hyper-V) com snapshots**: Windows 10 22H2, Windows 11 23H2/24H2/25H2.
- Matriz de hardware: NVIDIA/AMD/Intel iGPU, Realtek/Intel/Killer NIC, Wi-Fi, CPU híbrido.
- Teste obrigatório por tweak: **aplicar → verificar → desligar → estado idêntico ao inicial**.
- Teste de crash: matar o VYTRIX a meio de um perfil de jogo → restauro correto.
- Teste de arranque: tweaks `expert` com falha simulada → watchdog reverte.

---

## 8. Roadmap (fases e critérios de aceitação)

> **Nota de versão:** este roadmap é a planificação original/histórica. A sequência de desenvolvimento atual foi reorganizada no `PLANO-V2.md`, que passa a ser a referência principal e define 14 fases. Não usar a numeração antiga desta secção para decidir a próxima entrega.

| Fase | Entregável | Está pronta quando… |
|---|---|---|
| **01** ✅ | Estrutura, UI Liquid Glass, toggle, bandeja, intro | O `.exe` abre, navega, X vai para a bandeja |
| **02** | SQLite, Settings reais, notificações com ação, Logger, **IPC + VytrixService** (instalação/desinstalação do serviço) | A UI fala com o serviço e este executa uma operação de teste elevada |
| **03** | **Tweak Engine** + snapshots + verificação + Restore Center (v1) + **primeiro lote 🟢 (~20)** | Ligar/desligar 20 tweaks restaura o estado original byte a byte; histórico visível |
| **04** | Rede: adaptador, TCP, MMCSS, Wi-Fi, DNS/DoH, MTU | Cada tweak de rede só aparece se o adaptador suporta; DNS restaura o estado anterior |
| **05** | Benchmark Engine + Network Monitor + bufferbloat | Relatório A/B de FPS e de latência exportável |
| **06** | CPU/Energia/Serviços/Input/Visual/Disco 🟢🟡 | Perfil "Competitive" aplicado e revertido sem resíduos |
| **07** | GPU: HAGS/FSO/GPU pref, NVAPI, ADLX | Perfil por jogo funciona em NVIDIA e AMD |
| **08** | Game Detection + Perfis + Game Library/Launcher | Abrir/fechar o jogo aplica/restaura o perfil |
| **09** | **Expert**: BCD, MSI, afinidade, VBS, mitigações + **Watchdog de arranque** + VytrixRecovery | Falha de arranque simulada reverte sozinha |
| **10** | Hardware Monitor, DPC Analyzer, Smart Optimization, Cleaner/Uninstaller | Recomendações corretas numa VM e num PC real |
| **11** | Preset Center, import/export, Visual v2 | Presets partilháveis entre PCs |
| **12** | Testes finais, assinatura, instalador, auto-update | Instalação limpa em Windows 10 e 11 |

---

## 9. Decisões em aberto
1. O serviço arranca sempre com o Windows ou só a pedido? (recomendado: sempre, ocioso)
2. `VytrixAgent` separado da UI ou dentro do serviço? (recomendado: separado, por causa do HKCU)
3. Versão mínima do Windows: 10 22H2 (recomendado) ou só 11?
4. Idiomas: PT-PT agora, EN depois?
5. Nome final do separador de risco: "Expert" ou "Avançado"?
