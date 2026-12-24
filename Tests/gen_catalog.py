import json
T=[]
def d(v): return {"type":"dword","value":v}
def s(v): return {"type":"sz","value":v}
def op(hive,key,name,val): 
    o={"hive":hive,"key":key,"name":name}; o.update(val); return o
def tw(id,cat,risk,title,desc,note,ops,reboot=False,ev="C",imp=(),needs=None,src=()):
    T.append(dict(id=id,category=cat,risk=risk,evidence=ev,impacts=list(imp),title=title,description=desc,note=note,reboot=reboot,needs=needs or {},sources=list(src),ops=ops))
U="HKCU";L="HKLM"
GCS=r"System\GameConfigStore"
GB=r"Software\Microsoft\GameBar"
SP=r"SOFTWARE\Microsoft\Windows NT\CurrentVersion\Multimedia\SystemProfile"
EXA=r"Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced"
CDM=r"Software\Microsoft\Windows\CurrentVersion\ContentDeliveryManager"

# ---------- Jogos
tw("game.dvr_off","Jogos","safe","Desligar gravação em segundo plano (Game DVR)",
 "Desativa a captura automática do Xbox Game Bar enquanto jogas.",
 "Menos trabalho em segundo plano. O ganho de FPS varia: costuma ser pequeno.",
 [op(U,GCS,"GameDVR_Enabled",d(0)),op(U,r"Software\Microsoft\Windows\CurrentVersion\GameDVR","AppCaptureEnabled",d(0))])
tw("game.mode_on","Jogos","safe","Modo de Jogo do Windows ligado",
 "Garante que o Windows prioriza o jogo e evita atualizações/drivers a meio da sessão.",
 "Recomendado pela Microsoft. Efeito pequeno mas sem risco.",
 [op(U,GB,"AutoGameModeEnabled",d(1)),op(U,GB,"AllowAutoGameMode",d(1))])
tw("game.gamebar_tips_off","Jogos","safe","Silenciar painel e dicas do Game Bar",
 "Tira o painel de arranque e as dicas do Game Bar.",
 "Só reduz distrações. Não muda FPS.",
 [op(U,GB,"ShowStartupPanel",d(0)),op(U,GB,"UseNexusForGameBarEnabled",d(0))])
tw("game.fso_off","Jogos","medium","Desligar otimizações de ecrã inteiro (FSO)",
 "Pede ao Windows para tratar os jogos como ecrã inteiro exclusivo clássico.",
 "Pode reduzir input lag e stutter em alguns jogos DX11/DX12; noutros não muda nada. Compara com o Benchmark antes de manter.",
 [op(U,GCS,"GameDVR_FSEBehaviorMode",d(2)),op(U,GCS,"GameDVR_HonorUserFSEBehaviorMode",d(1)),
  op(U,GCS,"GameDVR_DXGIHonorFSEWindowsCompatible",d(1)),op(U,GCS,"GameDVR_FSEBehavior",d(2))])
tw("game.hags_on","Jogos","medium","Agendamento de GPU acelerado por hardware (HAGS)",
 "Deixa a placa gráfica gerir a própria memória de vídeo/filas.",
 "Necessário para Frame Generation (DLSS 3 / FSR 3) em muitas placas. Em algumas combinações piora o stutter: testa. Requer driver recente.",
 [op(L,r"SYSTEM\CurrentControlSet\Control\GraphicsDrivers","HwSchMode",d(2))],reboot=True)
tw("game.mmcss_games","Jogos","medium","Prioridade de multimédia para jogos (MMCSS)",
 "Sobe a prioridade e a categoria de escalonamento da tarefa 'Games'.",
 "Ajuda a manter o jogo à frente de processos de fundo. Efeito subtil, mais visível com o PC ocupado.",
 [op(L,SP+r"\Tasks\Games","Priority",d(6)),op(L,SP+r"\Tasks\Games","Scheduling Category",s("High")),
  op(L,SP+r"\Tasks\Games","SFIO Priority",s("High")),op(L,SP+r"\Tasks\Games","GPU Priority",d(8))])
tw("game.responsiveness","Jogos","medium","Reservar menos CPU para tarefas de fundo",
 "Baixa a reserva de CPU do MMCSS para multimédia (de 20% para 10%).",
 "Pode dar mais fluidez em jogos que usam muito CPU. Pouco impacto no dia a dia.",
 [op(L,SP,"SystemResponsiveness",d(10))])
tw("game.prio_sep","Jogos","medium","Favorecer o programa em primeiro plano",
 "Ajusta o escalonador para dar fatias de CPU mais curtas e fixas à janela ativa.",
 "Valor 0x26 (38). O ganho é pequeno; se notares estranheza com apps em segundo plano, reverte.",
 [op(L,r"SYSTEM\CurrentControlSet\Control\PriorityControl","Win32PrioritySeparation",d(38))])
tw("game.mouse_accel_off","Jogos","safe","Desligar aceleração do rato",
 "Movimento do rato 1:1 (ponteiro 'sem aceleração'), importante em FPS competitivos.",
 "Aplica-se ao iniciar sessão outra vez. Não altera a sensibilidade escolhida.",
 [op(U,r"Control Panel\Mouse","MouseSpeed",s("0")),op(U,r"Control Panel\Mouse","MouseThreshold1",s("0")),
  op(U,r"Control Panel\Mouse","MouseThreshold2",s("0"))],reboot=True)
tw("game.sticky_off","Jogos","safe","Sem pop-up de Teclas de Aderência",
 "Impede que carregar 5x em Shift no jogo abra o aviso do Windows e minimize o jogo.",
 "Só tira o atalho/aviso; as funções de acessibilidade continuam disponíveis nas Definições.",
 [op(U,r"Control Panel\Accessibility\StickyKeys","Flags",s("506")),
  op(U,r"Control Panel\Accessibility\ToggleKeys","Flags",s("58")),
  op(U,r"Control Panel\Accessibility\Keyboard Response","Flags",s("122"))])
tw("game.timer_res","Jogos","medium","Resolução de temporizador global",
 "Permite que o temporizador de alta resolução de um programa beneficie todos (Windows 11).",
 "Pode melhorar a consistência de frame pacing, mas aumenta ligeiramente o consumo em portáteis.",
 [op(L,r"SYSTEM\CurrentControlSet\Control\Session Manager\kernel","GlobalTimerResolutionRequests",d(1))],reboot=True)
tw("game.power_throttle_off","Jogos","medium","Desligar 'Power Throttling'",
 "Impede o Windows de limitar processos em segundo plano para poupar energia.",
 "Mais consumo/calor em portáteis com bateria. Em desktop é seguro.",
 [op(L,r"SYSTEM\CurrentControlSet\Control\Power\PowerThrottling","PowerThrottlingOff",d(1))],reboot=True)
tw("game.mpo_off","Jogos","medium","Desligar Multiplane Overlay (MPO)",
 "Resolve em algumas placas NVIDIA/AMD stutter, ecrã preto ou flicker em jogos e vídeos.",
 "Só vale a pena se tens esses sintomas. Pode aumentar ligeiramente o consumo da GPU.",
 [op(L,r"SOFTWARE\Microsoft\Windows\Dwm","OverlayTestMode",d(5))],reboot=True)

# ---------- Rede
tw("net.throttle_off","Rede","medium","Desligar o 'Network Throttling Index'",
 "Retira o limite de pacotes por milissegundo aplicado ao tráfego multimédia.",
 "Efeito medido em ping é pequeno ou nulo na maioria dos casos. Mantém-se reversível: usa o Monitor de Rede para comparar.",
 [op(L,SP,"NetworkThrottlingIndex",d(0xFFFFFFFF))])
tw("net.timewait","Rede","medium","Libertar ligações TCP mais depressa",
 "Reduz o tempo de espera de ligações fechadas (TIME_WAIT) de 120 s para 30 s.",
 "Útil se abres/fechas muitas ligações. Não baixa o ping.",
 [op(L,r"SYSTEM\CurrentControlSet\Services\Tcpip\Parameters","TcpTimedWaitDelay",d(30))],reboot=True)
tw("net.delivery_opt_off","Rede","safe","Windows Update sem partilhar upload (P2P)",
 "Impede que o PC envie atualizações a outros PCs pela tua ligação.",
 "Menos tráfego de upload em segundo plano, útil durante jogos online.",
 [op(L,r"SOFTWARE\Policies\Microsoft\Windows\DeliveryOptimization","DODownloadMode",d(0))])

# ---------- Sistema
tw("sys.fast_startup_off","Sistema","safe","Desligar Arranque Rápido",
 "Faz o 'Encerrar' desligar de verdade (limpa drivers e memória).",
 "O arranque pode ficar uns segundos mais lento, mas evita problemas acumulados.",
 [op(L,r"SYSTEM\CurrentControlSet\Control\Session Manager\Power","HiberbootEnabled",d(0))],reboot=True)
tw("sys.ntfs_lastaccess","Sistema","safe","NTFS: não gravar 'último acesso'",
 "Pára de escrever a data de último acesso em cada ficheiro lido.",
 "Menos escritas em disco. Alguns programas de backup antigos usam esse campo.",
 [op(L,r"SYSTEM\CurrentControlSet\Control\FileSystem","NtfsDisableLastAccessUpdate",d(0x80000001))],reboot=True)
tw("sys.startup_delay_off","Sistema","safe","Sem atraso de arranque dos programas",
 "Remove o atraso artificial antes de arrancar os programas de início.",
 "O ambiente de trabalho fica utilizável mais cedo; tudo arranca ao mesmo tempo.",
 [op(U,r"Software\Microsoft\Windows\CurrentVersion\Explorer\Serialize","StartupDelayInMSec",d(0))],reboot=True)
tw("sys.fast_shutdown","Sistema","medium","Encerramento mais rápido",
 "Fecha programas e serviços bloqueados em 2 s em vez de 5 s a 20 s.",
 "Pode perder dados de programas que estejam a gravar ao desligar. Guarda sempre o trabalho antes.",
 [op(U,r"Control Panel\Desktop","AutoEndTasks",s("1")),op(U,r"Control Panel\Desktop","WaitToKillAppTimeout",s("2000")),
  op(U,r"Control Panel\Desktop","HungAppTimeout",s("2000")),
  op(L,r"SYSTEM\CurrentControlSet\Control","WaitToKillServiceTimeout",s("2000"))],reboot=True)
tw("sys.no_paging_exec","Sistema","medium","Manter o kernel sempre na RAM",
 "Impede o Windows de enviar partes do núcleo para o ficheiro de paginação.",
 "Recomendado só com 16 GB de RAM ou mais. Com pouca RAM piora.",
 [op(L,r"SYSTEM\CurrentControlSet\Control\Session Manager\Memory Management","DisablePagingExecutive",d(1))],reboot=True)

# ---------- Visual
tw("vis.animations_off","Visual","safe","Menos animações do Windows",
 "Desliga animações de minimizar/maximizar e da barra de tarefas.",
 "Interface mais rápida na perceção. Não afeta o FPS.",
 [op(U,r"Control Panel\Desktop\WindowMetrics","MinAnimate",s("0")),op(U,EXA,"TaskbarAnimations",d(0))],reboot=True)
tw("vis.menu_delay","Visual","safe","Menus sem atraso",
 "Os menus abrem imediatamente (atraso 0 ms).",
 "Aplica-se ao iniciar sessão outra vez.",
 [op(U,r"Control Panel\Desktop","MenuShowDelay",s("0"))],reboot=True)
tw("vis.transparency_off","Visual","safe","Desligar transparências do Windows",
 "Retira o efeito de vidro da barra de tarefas e do menu Iniciar.",
 "Poupa um pouco de GPU. Não afeta o VYTRIX.",
 [op(U,r"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize","EnableTransparency",d(0))])

# ---------- Privacidade
tw("priv.telemetry_min","Privacidade","safe","Telemetria no mínimo",
 "Pede ao Windows o nível mais baixo de dados de diagnóstico.",
 "No Windows Home/Pro o mínimo possível é 'Necessário'; só em Enterprise/Education fica em zero.",
 [op(L,r"SOFTWARE\Policies\Microsoft\Windows\DataCollection","AllowTelemetry",d(0))])
tw("priv.adid_off","Privacidade","safe","Desligar ID de publicidade",
 "Impede apps de usarem um identificador para anúncios personalizados.",
 "Sem impacto no desempenho.",
 [op(U,r"Software\Microsoft\Windows\CurrentVersion\AdvertisingInfo","Enabled",d(0))])
tw("priv.suggestions_off","Privacidade","safe","Sem sugestões e apps promovidas",
 "Tira as sugestões no menu Iniciar, ecrã de bloqueio e notificações.",
 "Menos ruído; não remove nada instalado.",
 [op(U,CDM,"SubscribedContent-338388Enabled",d(0)),op(U,CDM,"SubscribedContent-338389Enabled",d(0)),
  op(U,CDM,"SubscribedContent-353694Enabled",d(0)),op(U,CDM,"SubscribedContent-353696Enabled",d(0)),
  op(U,CDM,"SystemPaneSuggestionsEnabled",d(0)),op(U,CDM,"SoftLandingEnabled",d(0))])
tw("priv.bing_off","Privacidade","safe","Pesquisa do Iniciar só local",
 "A pesquisa do menu Iniciar deixa de enviar o que escreves ao Bing.",
 "Pesquisa mais rápida e privada.",
 [op(U,r"Software\Policies\Microsoft\Windows\Explorer","DisableSearchBoxSuggestions",d(1))])
tw("priv.bgapps_off","Privacidade","safe","Impedir apps em segundo plano (Windows 10)",
 "Impede apps da Microsoft Store de correr em segundo plano.",
 "No Windows 11 a definição passou para cada app, por isso o efeito pode ser menor.",
 [op(U,r"Software\Microsoft\Windows\CurrentVersion\BackgroundAccessApplications","GlobalUserDisabled",d(1))])
tw("priv.activity_off","Privacidade","safe","Desligar histórico de atividade",
 "O Windows deixa de guardar e enviar o histórico de atividades.",
 "Sem impacto no desempenho; desaparece a linha cronológica.",
 [op(L,r"SOFTWARE\Policies\Microsoft\Windows\System","PublishUserActivities",d(0)),
  op(L,r"SOFTWARE\Policies\Microsoft\Windows\System","UploadUserActivities",d(0)),
  op(L,r"SOFTWARE\Policies\Microsoft\Windows\System","EnableActivityFeed",d(0))])
tw("priv.copilot_off","Privacidade","safe","Desligar o Copilot do Windows",
 "Desativa o Copilot integrado no Windows.",
 "Em versões recentes a política pode ser ignorada; nesse caso o VYTRIX avisa na verificação do Windows.",
 [op(U,r"Software\Policies\Microsoft\Windows\WindowsCopilot","TurnOffWindowsCopilot",d(1))])

# ---------- Expert
tw("exp.mitigations_off","Expert","expert","Desligar mitigações Spectre/Meltdown",
 "Remove proteções do CPU contra ataques de canal lateral.",
 "RISCO DE SEGURANÇA: ganho de FPS em CPUs antigos (aprox. 1-5%), quase nulo em CPUs recentes. Só para PC de jogos sem dados sensíveis. Reverte-se desligando.",
 [op(L,r"SYSTEM\CurrentControlSet\Control\Session Manager\Memory Management","FeatureSettingsOverride",d(3)),
  op(L,r"SYSTEM\CurrentControlSet\Control\Session Manager\Memory Management","FeatureSettingsOverrideMask",d(3))],reboot=True)
tw("exp.vbs_off","Expert","expert","Desligar Isolamento do Núcleo (VBS/HVCI)",
 "Desativa a virtualização de segurança do Windows.",
 "RISCO DE SEGURANÇA: pode dar 5% a 10% de FPS em alguns jogos. Alguns jogos com anti-cheat exigem estas proteções ligadas (confirma antes). Pode estar bloqueado pela UEFI/política da empresa.",
 [op(L,r"SYSTEM\CurrentControlSet\Control\DeviceGuard","EnableVirtualizationBasedSecurity",d(0)),
  op(L,r"SYSTEM\CurrentControlSet\Control\DeviceGuard\Scenarios\HypervisorEnforcedCodeIntegrity","Enabled",d(0))],reboot=True)
tw("exp.smartscreen_off","Expert","expert","Desligar o SmartScreen",
 "Deixa de verificar programas e ficheiros descarregados.",
 "RISCO DE SEGURANÇA: perdes um aviso importante contra malware. Sem ganho de FPS: só evita atrasos ao abrir ficheiros.",
 [op(L,r"SOFTWARE\Policies\Microsoft\Windows\System","EnableSmartScreen",d(0))])


NV="NVDRS"
def nv(name,val): return {"hive":NV,"key":"base","name":name,"type":"dword","value":val}
NVN={"gpu":"nvidia"}

# ---------- V2: novos tweaks de Windows
tw("sys.tdr_delay","Sistema","medium","Mais tempo antes de reiniciar o driver gráfico (TDR)",
 "Dá 10 s (em vez de 2 s) ao driver da placa gráfica antes de o Windows o reiniciar.",
 "Evita alguns erros 'o driver deixou de responder' em cargas pesadas. NÃO aumenta FPS.",
 [op(L,r"SYSTEM\CurrentControlSet\Control\GraphicsDrivers","TdrDelay",d(10))],reboot=True,ev="B",imp=["frametime"],
 src=["https://learn.microsoft.com/windows-hardware/drivers/display/tdr-registry-keys"])
tw("game.windowed_opt","Jogos","medium","Otimizações para jogos em janela",
 "Ativa a otimização do Windows para jogos DX10/11 em janela ou sem bordas (SwapEffect moderno).",
 "Pode baixar a latência em janela sem bordas. Substitui a string global de preferências gráficas (a anterior é reposta ao desligar).",
 [op(U,r"Software\Microsoft\DirectX\UserGpuPreferences","DirectXUserGlobalSettings",s("SwapEffectUpgradeEnable=1;"))],
 ev="B",imp=["latency","frametime"],needs={"minBuild":19041},
 src=["https://devblogs.microsoft.com/directx/demystifying-full-screen-optimizations/"])
tw("game.dvr_policy","Jogos","safe","Desligar o Game DVR para todos os utilizadores",
 "Política do sistema que impede a gravação em segundo plano em qualquer conta.",
 "Complementa o 'Game DVR' por utilizador. Sem risco.",
 [op(L,r"SOFTWARE\Policies\Microsoft\Windows\GameDVR","AllowGameDVR",d(0))],ev="B",imp=["fps","frametime"])
tw("game.keyboard_repeat","Jogos","safe","Teclado: repetição mais rápida",
 "Atraso mínimo e velocidade máxima de repetição das teclas.",
 "Útil no Windows e em jogos que usam a repetição do sistema. Aplica-se no novo login.",
 [op(U,r"Control Panel\Keyboard","KeyboardDelay",s("0")),op(U,r"Control Panel\Keyboard","KeyboardSpeed",s("31"))],
 reboot=True,ev="C",imp=["input"])
tw("net.prefer_ipv4","Rede","medium","Preferir IPv4 sobre IPv6",
 "Mantém o IPv6 ligado, mas o Windows tenta primeiro o IPv4.",
 "Ajuda quando a rota IPv6 do teu operador é lenta ou falha. Não baixa o ping se o IPv6 já funciona bem. Testa com o Monitor de Rede.",
 [op(L,r"SYSTEM\CurrentControlSet\Services\Tcpip6\Parameters","DisabledComponents",d(0x20))],reboot=True,ev="B",imp=["latency"],
 src=["https://learn.microsoft.com/troubleshoot/windows-server/networking/configure-ipv6-in-windows"])
tw("net.llmnr_off","Rede","safe","Desligar LLMNR (resolução multicast)",
 "O Windows deixa de perguntar à rede local o nome de máquinas quando o DNS falha.",
 "Menos tráfego e menos exposição em redes públicas. Pode afetar nomes de PCs na rede local sem DNS.",
 [op(L,r"SOFTWARE\Policies\Microsoft\Windows NT\DNSClient","EnableMulticast",d(0))],ev="B",imp=["privacy"])
tw("sys.wpbt_off","Sistema","medium","Bloquear software injetado pelo firmware (WPBT)",
 "Impede que o fabricante do PC instale programas no arranque do Windows a partir da BIOS/UEFI.",
 "Reduz bloatware 'persistente' em alguns portáteis. Pode desativar ferramentas do fabricante que dependam disto.",
 [op(L,r"SYSTEM\CurrentControlSet\Control\Session Manager","DisableWpbtExecution",d(1))],reboot=True,ev="B",imp=["boot","privacy"])
tw("vis.file_ext","Visual","safe","Mostrar extensões dos ficheiros",
 "Mostra .exe, .pdf, .zip… no Explorador (mais seguro contra ficheiros disfarçados).",
 "Sem impacto no desempenho.",
 [op(U,EXA,"HideFileExt",d(0))],ev="B",imp=["visual"])
tw("vis.thispc","Visual","safe","Explorador abre em 'Este PC'",
 "Em vez de 'Acesso rápido'.",
 "Conveniência.",
 [op(U,EXA,"LaunchTo",d(1))],ev="C",imp=["visual"])
tw("priv.recall_off","Privacidade","safe","Desligar Recall / análise de dados de IA",
 "Política que impede o Windows de guardar capturas e análise de atividade (Windows 11 24H2+).",
 "Só existe em versões recentes do Windows 11.",
 [op(L,r"SOFTWARE\Policies\Microsoft\Windows\WindowsAI","DisableAIDataAnalysis",d(1))],ev="B",imp=["privacy"],needs={"minBuild":26100})
tw("priv.widgets_off","Privacidade","safe","Desligar Widgets e Notícias",
 "Remove o painel de Widgets (Windows 11) e o processo em segundo plano.",
 "Liberta um pouco de RAM e rede.",
 [op(L,r"SOFTWARE\Policies\Microsoft\Dsh","AllowNewsAndInterests",d(0))],ev="B",imp=["privacy","boot"],needs={"minBuild":22000})
tw("priv.tailored_off","Privacidade","safe","Sem experiências personalizadas com dados de diagnóstico",
 "O Windows deixa de usar os dados de diagnóstico para dicas e anúncios.",
 "Sem impacto no desempenho.",
 [op(U,r"Software\Microsoft\Windows\CurrentVersion\Privacy","TailoredExperiencesWithDiagnosticDataEnabled",d(0))],ev="B",imp=["privacy"])
tw("priv.inking_off","Privacidade","safe","Não recolher o que escreves para personalização",
 "Desliga a recolha implícita de escrita e tinta.",
 "Pode piorar um pouco as sugestões de texto.",
 [op(U,r"Software\Microsoft\InputPersonalization","RestrictImplicitInkCollection",d(1)),
  op(U,r"Software\Microsoft\InputPersonalization","RestrictImplicitTextCollection",d(1))],ev="C",imp=["privacy"])
tw("priv.wer_off","Privacidade","safe","Desligar relatórios de erros do Windows",
 "Deixa de enviar relatórios de falhas à Microsoft e de criar dumps ao fechar programas.",
 "Menos escrita em disco. Perdes o diagnóstico automático de crashes.",
 [op(L,r"SOFTWARE\Microsoft\Windows\Windows Error Reporting","Disabled",d(1))],ev="C",imp=["privacy","disk"])
tw("priv.feedback_off","Privacidade","safe","Sem pedidos de feedback do Windows",
 "O Windows deixa de pedir a tua opinião.",
 "Conveniência.",
 [op(U,r"Software\Microsoft\Siuf\Rules","NumberOfSIUFInPeriod",d(0))],ev="C",imp=["privacy"])
tw("priv.consumer_off","Privacidade","safe","Sem apps promovidas instaladas automaticamente",
 "Política que impede o Windows de instalar jogos e apps patrocinadas (Pro/Enterprise).",
 "Em Home pode ser ignorada.",
 [op(L,r"SOFTWARE\Policies\Microsoft\Windows\CloudContent","DisableWindowsConsumerFeatures",d(1))],ev="B",imp=["privacy"])

# ---------- V2: NVIDIA (perfil global do driver via NVAPI) e telemetria
NVSRC=["https://github.com/NVIDIA/nvapi"]
tw("nv.power_max","NVIDIA","medium","Gestão de energia: desempenho máximo",
 "A GPU mantém frequências altas em vez de baixar entre frames (perfil global do driver).",
 "Pode reduzir quebras de FPS em jogos com carga variável. Mais consumo, calor e ruído em repouso; em portáteis gasta bateria.",
 [nv("1057EB71",1)],ev="B",imp=["fps","frametime","latency","battery"],needs=NVN,src=NVSRC)
tw("nv.prerender_1","NVIDIA","medium","Latência baixa: 1 frame pré-renderizado",
 "Limita a fila de frames que a CPU prepara à frente da GPU (equivale a 'Low Latency Mode: On').",
 "Reduz latência quando a GPU está no limite. Jogos com NVIDIA Reflex já gerem isto sozinhos; pode baixar ligeiramente o FPS em jogos limitados pela CPU.",
 [nv("007BA09E",1)],ev="B",imp=["latency","input"],needs=NVN,src=NVSRC)
tw("nv.vsync_off","NVIDIA","medium","V-Sync desligado (global)",
 "Força V-Sync desligado em todos os jogos, ignorando a escolha do jogo.",
 "Menor latência e FPS sem limite, mas com tearing (cortes na imagem). Com G-SYNC/FreeSync costuma ser melhor deixar ligado.",
 [nv("00A879CF",0x08416747)],ev="B",imp=["latency","fps","input"],needs=NVN,src=NVSRC)
tw("nv.shader_cache","NVIDIA","safe","Cache de shaders sem limite",
 "Deixa o driver guardar todos os shaders compilados em vez de apagar os mais antigos.",
 "Menos stutter ao voltar a jogos já jogados. Usa mais espaço em disco (normalmente alguns GB).",
 [nv("00AC8497",0xFFFFFFFF)],ev="B",imp=["frametime"],needs=NVN,src=NVSRC)
tw("nv.ogl_threads","NVIDIA","safe","OpenGL: otimização por threads",
 "Ativa o uso de vários núcleos do CPU no driver OpenGL.",
 "Só afeta jogos/apps em OpenGL (ex.: Minecraft Java). Pode dar mais FPS ou nada.",
 [nv("20C1221E",1)],ev="C",imp=["fps"],needs=NVN,src=NVSRC)
tw("nv.texfilter_perf","NVIDIA","medium","Filtragem de texturas: alto desempenho",
 "Ativa as otimizações de filtragem anisotrópica e trilinear do driver.",
 "Pequeno ganho de FPS com perda mínima (por vezes visível) de qualidade de textura ao longe.",
 [nv("00E73211",1),nv("0084CD70",1),nv("002ECAF2",1)],ev="C",imp=["fps"],needs=NVN,src=NVSRC)
tw("nv.telemetry_off","NVIDIA","safe","Telemetria NVIDIA desligada",
 "Desliga a recolha de dados de utilização do driver e do Painel de Controlo NVIDIA.",
 "Chaves usadas pela comunidade (evidência C). Um novo driver pode recriá-las: nesse caso o VYTRIX mostra 'Alterado'.",
 [op(L,r"SOFTWARE\NVIDIA Corporation\NvControlPanel2\Client","OptInOrOutPreference",d(0)),
  op(L,r"SOFTWARE\NVIDIA Corporation\Global\FTS","EnableRID44231",d(0)),
  op(L,r"SOFTWARE\NVIDIA Corporation\Global\FTS","EnableRID64640",d(0)),
  op(L,r"SOFTWARE\NVIDIA Corporation\Global\FTS","EnableRID66610",d(0))],ev="C",imp=["privacy"],needs=NVN)

# ---------- metadados dos tweaks da Fase 03 (evidência e impacto)
META={
 "game.dvr_off":("B",["fps","frametime"]),"game.mode_on":("B",["fps"]),"game.gamebar_tips_off":("C",[]),
 "game.fso_off":("C",["latency","frametime"]),"game.hags_on":("B",["frametime","fps"]),
 "game.mmcss_games":("C",["fps","frametime"]),"game.responsiveness":("C",["fps"]),"game.prio_sep":("C",["fps"]),
 "game.mouse_accel_off":("B",["input"]),"game.sticky_off":("B",["input"]),"game.timer_res":("B",["frametime","latency"]),
 "game.power_throttle_off":("B",["fps","frametime","battery"]),"game.mpo_off":("C",["frametime"]),
 "net.throttle_off":("C",["latency"]),"net.timewait":("C",["latency"]),"net.delivery_opt_off":("B",["latency"]),
 "sys.fast_startup_off":("B",["boot"]),"sys.ntfs_lastaccess":("B",["disk"]),"sys.startup_delay_off":("B",["boot"]),
 "sys.fast_shutdown":("C",["boot"]),"sys.no_paging_exec":("C",["fps"]),
 "vis.animations_off":("B",["visual"]),"vis.menu_delay":("B",["visual"]),"vis.transparency_off":("B",["visual","fps"]),
 "priv.telemetry_min":("B",["privacy"]),"priv.adid_off":("B",["privacy"]),"priv.suggestions_off":("B",["privacy"]),
 "priv.bing_off":("B",["privacy"]),"priv.bgapps_off":("C",["privacy","boot"]),"priv.activity_off":("B",["privacy"]),
 "priv.copilot_off":("C",["privacy"]),"exp.mitigations_off":("B",["fps"]),"exp.vbs_off":("B",["fps"]),
 "exp.smartscreen_off":("B",[]),
}
SRC={"game.hags_on":["https://devblogs.microsoft.com/directx/hardware-accelerated-gpu-scheduling/"],
 "exp.mitigations_off":["https://support.microsoft.com/help/4072698"],
 "net.delivery_opt_off":["https://learn.microsoft.com/windows/deployment/do/waas-delivery-optimization-reference"],
 "priv.telemetry_min":["https://learn.microsoft.com/windows/privacy/configure-windows-diagnostic-data-in-your-organization"]}
HW={"game.power_throttle_off":{"laptop":"no"}}
for t in T:
    if t["id"] in META:
        t["evidence"],t["impacts"]=META[t["id"]][0],list(META[t["id"]][1])
    if t["id"] in SRC: t["sources"]=SRC[t["id"]]
    if t["id"] in HW: t["needs"]=HW[t["id"]]

# validação
ids=set()
for t in T:
    assert t["id"] not in ids,t["id"]; ids.add(t["id"])
    assert t["risk"] in("safe","medium","expert")
    assert t["evidence"] in("A","B","C"),t["id"]
    assert set(t["impacts"])<= {"fps","frametime","latency","input","boot","disk","privacy","battery","visual"},t["id"]
    keys=set()
    for o in t["ops"]:
        assert o["hive"] in("HKCU","HKLM","NVDRS")
        k=(o["hive"],o["key"].lower(),o["name"].lower()); assert k not in keys,k; keys.add(k)
        if o["type"]=="dword": assert 0<=o["value"]<=0xFFFFFFFF
        if o["hive"]=="NVDRS": assert o["type"]=="dword" and int(o["name"],16)>=0
    assert t["ops"]
    if t["category"]=="NVIDIA": assert t["needs"].get("gpu")=="nvidia",t["id"]
json.dump({"version":2,"tweaks":T},open("Catalog/tweaks.json","w",encoding="utf-8"),ensure_ascii=False,indent=1)
from collections import Counter
print(len(T),"tweaks",dict(Counter(t["category"] for t in T)),dict(Counter(t["risk"] for t in T)),dict(Counter(t["evidence"] for t in T)))
