// Testes do motor de rotas (Smart Gaming Routing). C++ puro, sem rede, sem Windows.
#include <cstdio>
#include <map>

#include "GameCatalog.h"
#include "RouteOwnership.h"
#include "RouteScoring.h"
#include "RouteSettings.h"
#include "RouteSwitch.h"
#include "SessionState.h"

using namespace vx::route;
static int g_checks = 0, g_fail = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_fail; std::printf("FALHOU %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

static PathMetrics mk(const char *id, double p95, double jit, double loss, int samples = 12, int recv = 12)
{
    PathMetrics m;
    m.id = id; m.label = id; m.samples = samples; m.received = recv;
    m.medianMs = p95 * 0.8; m.p95Ms = p95; m.jitterMs = jit; m.lossPct = loss; m.stabilityPct = 100;
    return m;
}

static void test_scoring()
{
    Limits lim;
    CHECK(checkEligibility(mk("a", 20, 2, 0), lim) == Eligibility::Eligible);
    CHECK(checkEligibility(mk("a", 20, 2, 0, 3, 3), lim) == Eligibility::InsufficientSamples);
    CHECK(checkEligibility(mk("a", -1, -1, 100, 12, 0), lim) == Eligibility::Unavailable);
    CHECK(checkEligibility(mk("a", 20, 2, 9), lim) == Eligibility::LossTooHigh);
    CHECK(checkEligibility(mk("a", 20, 80, 0), lim) == Eligibility::JitterTooHigh);
    PathMetrics np = mk("a", 20, 2, 0); np.measuredOnRealPath = false;
    CHECK(checkEligibility(np, lim) == Eligibility::NotMeasuredOnRealPath);
    PathMetrics rel = mk("r", 10, 1, 0); rel.mode = PathMode::Relay; rel.tunnelHealthy = false;
    CHECK(checkEligibility(rel, lim) == Eligibility::TunnelDown);
    rel.tunnelHealthy = true; rel.manifestValid = false;
    CHECK(checkEligibility(rel, lim) == Eligibility::ManifestInvalid);
    rel.manifestValid = true; rel.inMaintenance = true;
    CHECK(checkEligibility(rel, lim) == Eligibility::Maintenance);
    PathMetrics dis = mk("d", 10, 1, 0); dis.switchRisk = 1; dis.disruptiveForbidden = true;
    CHECK(checkEligibility(dis, lim) == Eligibility::DisruptiveBlocked);

    // score monotónico
    CHECK(score(mk("a", 20, 2, 0)) > score(mk("b", 60, 2, 0)));
    CHECK(score(mk("a", 20, 2, 0)) > score(mk("b", 20, 20, 0)));
    CHECK(score(mk("a", 20, 2, 0)) > score(mk("b", 20, 2, 3)));
    CHECK(score(mk("a", 20, 2, 0)) >= 0 && score(mk("a", 20, 2, 0)) <= 100);
    PathMetrics risky = mk("a", 20, 2, 0); risky.switchRisk = 2;
    CHECK(score(risky) < score(mk("a", 20, 2, 0)));
    PathMetrics loaded = mk("a", 20, 2, 0); loaded.relayLoadPct = 95;
    CHECK(score(loaded) < score(mk("a", 20, 2, 0)));

    // escolha: elegível melhor vence; sem dados nunca vence
    std::vector<PathMetrics> c = {mk("direct", 40, 3, 0), mk("alt", 20, 3, 0), mk("nodata", 5, 1, 0, 2, 2)};
    auto ch = chooseBest(c, lim, "direct");
    CHECK(ch.bestId == "alt");
    CHECK(ch.ranking.size() == 3);
    CHECK(ch.ranking.back().eligibility == Eligibility::InsufficientSamples);
    // empate: mantém a atual
    std::vector<PathMetrics> tie = {mk("direct", 30, 3, 0), mk("alt", 30, 3, 0)};
    CHECK(chooseBest(tie, lim, "direct").bestId == "direct");
    // nenhuma elegível
    std::vector<PathMetrics> none = {mk("x", 20, 2, 0, 1, 1)};
    CHECK(chooseBest(none, lim, "x").bestId.empty());
    // determinismo
    CHECK(score(c[0]) == score(c[0]));
}

static SwitchConfig autoCfg()
{
    SwitchConfig c;
    c.mode = SwitchMode::BestLocalInterface;
    c.autoSwitch = true;
    c.deferDisruptive = true;
    return c;
}

static WindowObservation obs(int64_t t, double cur, double best, bool degraded, bool session = false, bool disruptive = false)
{
    WindowObservation o;
    o.nowMs = t; o.currentId = "direct"; o.currentP95 = cur; o.bestId = "alt"; o.bestP95 = best;
    o.currentDegraded = degraded; o.sessionActive = session; o.bestDisruptive = disruptive;
    return o;
}

static void test_switch()
{
    // histerese: 3 janelas consecutivas
    {
        SwitchController sc(autoCfg());
        CHECK(sc.observe(obs(0, 60, 30, false)).action == Action::Stay);
        CHECK(sc.observe(obs(5000, 60, 30, false)).action == Action::Stay);
        CHECK(sc.observe(obs(10000, 60, 30, false)).action == Action::Switch);
    }
    // melhoria pequena (< ms ou %) nunca troca
    {
        SwitchController sc(autoCfg());
        for (int i = 0; i < 10; ++i) CHECK(sc.observe(obs(i * 5000, 20, 15, false)).action == Action::Stay);   // 5 ms < 8 ms
        SwitchController sc2(autoCfg());
        for (int i = 0; i < 10; ++i) CHECK(sc2.observe(obs(i * 5000, 200, 185, false)).action == Action::Stay); // 7,5%
    }
    // melhoria interrompida reinicia a contagem
    {
        SwitchController sc(autoCfg());
        sc.observe(obs(0, 60, 30, false)); sc.observe(obs(5000, 60, 30, false));
        sc.observe(obs(10000, 60, 58, false));
        CHECK(sc.improveWindows() == 0);
        CHECK(sc.observe(obs(15000, 60, 30, false)).action == Action::Stay);
    }
    // Monitor Only e troca automática desligada: só recomendam
    {
        SwitchConfig c = autoCfg(); c.mode = SwitchMode::MonitorOnly;
        SwitchController sc(c);
        sc.observe(obs(0, 60, 30, false)); sc.observe(obs(5000, 60, 30, false));
        CHECK(sc.observe(obs(10000, 60, 30, false)).action == Action::Recommend);
        SwitchConfig d = autoCfg(); d.autoSwitch = false;
        SwitchController sd(d);
        sd.observe(obs(0, 60, 30, false)); sd.observe(obs(5000, 60, 30, false));
        CHECK(sd.observe(obs(10000, 60, 30, false)).action == Action::Recommend);
    }
    // manual lock bloqueia
    {
        SwitchConfig c = autoCfg(); c.manualLock = true;
        SwitchController sc(c);
        sc.observe(obs(0, 60, 30, false)); sc.observe(obs(5000, 60, 30, false));
        CHECK(sc.observe(obs(10000, 60, 30, false)).action == Action::Blocked);
        SwitchConfig l = autoCfg(); l.mode = SwitchMode::ManualLock;
        SwitchController sl(l);
        sl.observe(obs(0, 60, 30, false)); sl.observe(obs(5000, 60, 30, false));
        CHECK(sl.observe(obs(10000, 60, 30, false)).action == Action::Blocked);
    }
    // falha crítica bloqueia
    {
        SwitchController sc(autoCfg());
        sc.observe(obs(0, 60, 30, false)); sc.observe(obs(5000, 60, 30, false));
        auto o = obs(10000, 60, 30, false); o.criticalFault = true;
        CHECK(sc.observe(o).action == Action::Blocked);
    }
    // cooldown entre trocas e sem ping-pong
    {
        SwitchController sc(autoCfg());
        sc.observe(obs(0, 60, 30, false)); sc.observe(obs(5000, 60, 30, false));
        CHECK(sc.observe(obs(10000, 60, 30, false)).action == Action::Switch);
        sc.recordSwitch(10000, true);
        sc.observe(obs(15000, 60, 30, false)); sc.observe(obs(20000, 60, 30, false));
        auto d = sc.observe(obs(25000, 60, 30, false));
        CHECK(d.action == Action::Stay);                    // < 60 s desde a troca
        sc.observe(obs(80000, 60, 30, false)); sc.observe(obs(85000, 60, 30, false));
        CHECK(sc.observe(obs(90000, 60, 30, false)).action == Action::Switch);
    }
    // falha dá cooldown longo
    {
        SwitchController sc(autoCfg());
        sc.recordSwitch(0, false);
        sc.observe(obs(1000, 60, 30, false)); sc.observe(obs(2000, 60, 30, false));
        CHECK(sc.observe(obs(3000, 60, 30, false)).action == Action::Stay);
    }
    // limite por hora
    {
        SwitchConfig c = autoCfg(); c.maxSwitchesPerHour = 2; c.minStableSec = 1;
        SwitchController sc(c);
        sc.recordSwitch(0, true); sc.recordSwitch(60000, true);
        sc.observe(obs(120000, 60, 30, false)); sc.observe(obs(125000, 60, 30, false));
        CHECK(sc.observe(obs(130000, 60, 30, false)).action == Action::Blocked);
    }
    // durante a sessão: só com degradação sustentada; disruptiva é adiada
    {
        SwitchController sc(autoCfg());
        sc.observe(obs(0, 60, 30, false, true)); sc.observe(obs(5000, 60, 30, false, true));
        CHECK(sc.observe(obs(10000, 60, 30, false, true)).action == Action::Stay);        // rota atual saudável
        SwitchController s2(autoCfg());
        s2.observe(obs(0, 60, 30, true, true, true)); s2.observe(obs(5000, 60, 30, true, true, true));
        CHECK(s2.observe(obs(10000, 60, 30, true, true, true)).action == Action::Stay);   // degradada há 10 s < 12 s
        CHECK(s2.observe(obs(15000, 60, 30, true, true, true)).action == Action::Defer);  // sustentada, mas disruptiva
        SwitchController s3(autoCfg());
        s3.observe(obs(0, 60, 30, true, true, false)); s3.observe(obs(5000, 60, 30, true, true, false));
        s3.observe(obs(10000, 60, 30, true, true, false));
        CHECK(s3.observe(obs(15000, 60, 30, true, true, false)).action == Action::Switch);
        SwitchConfig nd = autoCfg(); nd.deferDisruptive = false;
        SwitchController s4(nd);
        s4.observe(obs(0, 60, 30, true, true, true)); s4.observe(obs(5000, 60, 30, true, true, true));
        s4.observe(obs(10000, 60, 30, true, true, true));
        CHECK(s4.observe(obs(15000, 60, 30, true, true, true)).action == Action::Switch);
    }
    // sem melhor / melhor == atual
    {
        SwitchController sc(autoCfg());
        WindowObservation o = obs(0, 60, 30, false); o.bestId.clear();
        CHECK(sc.observe(o).action == Action::Stay);
        o.bestId = "direct";
        CHECK(sc.observe(o).action == Action::Stay);
    }
}

static void test_state()
{
    SessionMachine m;
    CHECK(m.state() == SessionState::Idle);
    CHECK(!m.go(SessionState::Monitoring, "salto ilegal", 1));      // Idle -> Monitoring proibido
    CHECK(m.state() == SessionState::Idle);
    CHECK(m.log().empty());
    CHECK(m.go(SessionState::LaunchingGame, "clicou Jogar", 1));
    CHECK(m.go(SessionState::DetectingGameProcess, "a procurar", 2));
    CHECK(!m.go(SessionState::Monitoring, "sem probes", 3));         // nunca Monitoring sem medir
    CHECK(m.go(SessionState::DiscoveringEndpoints, "pid ok", 3));
    CHECK(m.go(SessionState::MeasuringDirectRoute, "destinos", 4));
    CHECK(m.go(SessionState::SelectingRoute, "medido", 5));
    CHECK(m.go(SessionState::DirectOnly, "sem alternativa", 6));
    CHECK(m.go(SessionState::RestoringRoute, "jogo terminou", 8));
    CHECK(!m.go(SessionState::RestoringRoute, "duplicado", 9));
    CHECK(m.go(SessionState::Idle, "restaurado", 10));
    CHECK(m.log().size() == 8);
    CHECK(m.log().front().reason == "clicou Jogar");
    CHECK(!m.go(SessionState::RestoringRoute, "nada a restaurar", 11));   // de Idle não
    CHECK(m.go(SessionState::Error, "falha", 12));
    CHECK(m.go(SessionState::Idle, "reset", 13));
    // aplicar → verificar → monitorizar
    SessionMachine a;
    a.go(SessionState::DetectingGameProcess, "", 1); a.go(SessionState::DiscoveringEndpoints, "", 2);
    a.go(SessionState::MeasuringDirectRoute, "", 3); a.go(SessionState::SelectingRoute, "", 4);
    CHECK(a.go(SessionState::ApplyingRoute, "", 5));
    CHECK(!a.go(SessionState::Monitoring, "sem verificar", 6));
    CHECK(a.go(SessionState::VerifyingRoute, "", 6));
    CHECK(a.go(SessionState::Monitoring, "", 7));
    // log limitado
    SessionMachine b;
    for (int i = 0; i < 700; ++i) { b.go(SessionState::DetectingGameProcess, "", i); b.go(SessionState::Idle, "", i); }
    CHECK(b.log().size() == SessionMachine::kMaxLog);
}

static void test_catalog()
{
    const GameProfile *f = findGame("fortnite");
    CHECK(f != nullptr);
    CHECK(f && f->endpoints.size() == 3);
    CHECK(f && f->endpoints[0].host == "ping-gb.ds.on.epicgames.com");
    CHECK(f && f->endpoints[1].host == "ping-fr.ds.on.epicgames.com");
    CHECK(f && f->endpoints[2].host == "ping-de.ds.on.epicgames.com");
    CHECK(findGame("valorant") == nullptr);          // nada inventado
    CHECK(f && isAllowedLaunchUri(f->launchUri));
    for (const auto &g : builtinGames()) {
        CHECK(isValidGameId(g.id));
        for (const auto &p : g.processNames) CHECK(isValidProcessName(p));
        for (const auto &e : g.endpoints) CHECK(isValidHostname(e.host));
    }
    CHECK(f && processBelongsToGame(*f, "fortniteclient-win64-shipping.exe"));
    CHECK(f && !processBelongsToGame(*f, "EpicGamesLauncher.exe"));
    CHECK(f && !processBelongsToGame(*f, "notepad.exe"));
    CHECK(f && pathMatchesGame(*f, "C:\\Program Files\\Epic Games\\Fortnite\\FortniteGame\\Binaries\\Win64\\FortniteClient-Win64-Shipping.exe"));
    CHECK(f && pathMatchesGame(*f, "d:/games/fortnite/FortniteGame/Binaries/Win64/FortniteClient-Win64-Shipping.exe"));
    CHECK(f && !pathMatchesGame(*f, "C:\\Users\\x\\Downloads\\FortniteClient-Win64-Shipping.exe"));  // mesmo nome, caminho errado
    CHECK(isValidGameId("fortnite")); CHECK(!isValidGameId("../x")); CHECK(!isValidGameId("Fort")); CHECK(!isValidGameId(""));
    CHECK(!isValidProcessName(".exe"));     // sem nome
    CHECK(isValidProcessName("game.exe")); CHECK(!isValidProcessName("C:\\x\\game.exe")); CHECK(!isValidProcessName("game.dll"));
    CHECK(!isValidProcessName("a b.exe")); CHECK(!isValidProcessName("..\\game.exe"));
    CHECK(isValidHostname("ping-gb.ds.on.epicgames.com")); CHECK(!isValidHostname("bad host")); CHECK(!isValidHostname("a..b"));
    CHECK(!isValidHostname(".x.com")); CHECK(!isValidHostname("x.com.")); CHECK(!isValidHostname("a;b.com"));
    CHECK(!isAllowedLaunchUri("cmd.exe /c calc")); CHECK(!isAllowedLaunchUri("http://x.com"));
    CHECK(!isAllowedLaunchUri("com.epicgames.launcher://apps/x y"));
    CHECK(!isAllowedLaunchUri("file:///C:/Windows/system32/calc.exe"));
}

static ManagedRoute goodRoute()
{
    ManagedRoute r;
    r.destination = "51.89.1.2"; r.prefixLen = 32; r.ifLuid = 0x1234ULL << 24; r.ifIndex = 7;
    r.nextHop = "192.168.1.1"; r.metric = 5; r.createdAtMs = 123456; r.reason = "teste";
    return r;
}

static void test_ownership()
{
    std::string err;
    ManagedRoute r = goodRoute();
    CHECK(validateManagedRoute(r, err));
    ManagedRoute bad = r; bad.prefixLen = 24; CHECK(!validateManagedRoute(bad, err));
    bad = r; bad.prefixLen = 0; CHECK(!validateManagedRoute(bad, err));                 // nunca default
    bad = r; bad.destination = "10.0.0.5"; CHECK(!validateManagedRoute(bad, err));      // privado
    bad = r; bad.destination = "127.0.0.1"; CHECK(!validateManagedRoute(bad, err));
    bad = r; bad.destination = "224.0.0.1"; CHECK(!validateManagedRoute(bad, err));
    bad = r; bad.destination = "169.254.1.1"; CHECK(!validateManagedRoute(bad, err));
    bad = r; bad.destination = "100.64.0.1"; CHECK(!validateManagedRoute(bad, err));
    bad = r; bad.destination = "999.1.1.1"; CHECK(!validateManagedRoute(bad, err));
    bad = r; bad.destination = "1.1.1.1; route delete"; CHECK(!validateManagedRoute(bad, err));
    bad = r; bad.ifLuid = 0; CHECK(!validateManagedRoute(bad, err));
    bad = r; bad.nextHop = "0.0.0.0"; CHECK(!validateManagedRoute(bad, err));
    bad = r; bad.nextHop = ""; CHECK(!validateManagedRoute(bad, err));
    bad = r; bad.metric = 0; CHECK(!validateManagedRoute(bad, err));
    bad = r; bad.metric = 100000; CHECK(!validateManagedRoute(bad, err));

    RouteLedger l;
    CHECK(l.add(r, err));
    CHECK(!l.add(r, err));                                   // duplicado
    CHECK(l.owns(r));
    ManagedRoute other = r; other.nextHop = "192.168.1.254";
    CHECK(!l.owns(other));                                   // chave diferente: não é do VYTRIX
    CHECK(!l.remove(other));
    ManagedRoute foreign = r; foreign.destination = "8.8.8.8";
    CHECK(!l.owns(foreign)); CHECK(!l.remove(foreign));      // nunca apagar rotas externas
    CHECK(l.routes().size() == 1);
    // ida e volta
    const std::string text = l.toText();
    RouteLedger l2;
    CHECK(l2.fromText(text, err));
    CHECK(l2.routes().size() == 1 && l2.owns(r));
    // versão desconhecida, linha corrompida, rota inválida: nada é carregado
    RouteLedger l3;
    CHECK(!l3.fromText("VYTRIX-ROUTES 99\n", err));
    CHECK(!l3.fromText("VYTRIX-ROUTES 1\nlixo\n", err));
    CHECK(!l3.fromText("VYTRIX-ROUTES 1\n8.8.8.8\t24\t5\t192.168.1.1\t5\t1\n", err));
    CHECK(!l3.fromText("VYTRIX-ROUTES 1\n8.8.8.8\t32\tabc\t192.168.1.1\t5\t1\n", err));
    CHECK(l3.empty());
    CHECK(l.remove(r)); CHECK(l.empty());
    // limite
    RouteLedger big;
    int added = 0;
    for (int i = 1; i <= 40; ++i) {
        ManagedRoute x = goodRoute(); x.destination = "51.89.1." + std::to_string(i);
        if (big.add(x, err)) ++added;
    }
    CHECK(added == static_cast<int>(RouteLedger::kMaxRoutes));
}

static void test_settings()
{
    RouteSettings d;
    CHECK(!d.autoOptimize && !d.autoSwitching && !d.relayNetwork && !d.perGameRouting && !d.manualLock);
    CHECK(d.notifications && d.restoreOnGameExit && d.fallbackToDirect && d.deferDisruptive);
    CHECK(d.mode == "monitor");                               // instalação nova: Monitor Only
    // migração: valores existentes mantêm-se, em falta ficam no default, inválidos são limitados
    std::map<std::string, std::string> old = {{"autoOptimize", "true"}, {"intervalSec", "9999"}, {"minSamples", "lixo"}, {"mode", "hack"}, {"notifications", "false"}};
    RouteSettings m = settingsFromMap(old);
    CHECK(m.autoOptimize);
    CHECK(m.intervalSec == 60);
    CHECK(m.minSamples == 8);
    CHECK(m.mode == "monitor");
    CHECK(!m.notifications);
    CHECK(m.restoreOnGameExit);
    CHECK(m.schemaVersion == kSettingsSchema);
    // ida e volta
    m.autoSwitching = true; m.mode = "local"; m.region = "EU-FR"; m.minImprovePct = 20.5;
    RouteSettings back = settingsFromMap(settingsToMap(m));
    CHECK(back.autoSwitching && back.mode == "local" && back.region == "EU-FR" && back.autoOptimize);
    CHECK(back.minImprovePct > 20.4 && back.minImprovePct < 20.6);
    CHECK(settingsFromMap({{"region", "xx"}}).region == "auto");
    // SwitchConfig
    SwitchConfig c = toSwitchConfig(m);
    CHECK(c.mode == SwitchMode::BestLocalInterface && c.autoSwitch);
    // estado efetivo honesto
    Env env; env.isAdmin = false;
    RouteSettings s;
    CHECK(controlStatus("relayNetwork", s, env) == "Needs relay configuration");
    s.relayNetwork = true;
    CHECK(controlStatus("relayNetwork", s, env) == "Needs relay configuration");          // ligado mas sem infraestrutura
    CHECK(controlStatus("perGameRouting", s, env) == "Unavailable");
    CHECK(controlStatus("startMonitoringWithWindows", s, env) == "Unavailable");
    s.autoSwitching = true;
    CHECK(controlStatus("autoSwitching", s, env) == "Needs administrator");
    env.isAdmin = true;
    CHECK(controlStatus("autoSwitching", s, env) == "Enabled");
    s.autoSwitching = false;
    CHECK(controlStatus("autoSwitching", s, env) == "Disabled");
    env.engineAvailable = false;
    CHECK(controlStatus("liveMonitoring", s, env) == "Unavailable");
    CHECK(controlStatus("naoExiste", s, env) == "Error");
}

int main()
{
    test_scoring();
    test_switch();
    test_state();
    test_catalog();
    test_ownership();
    test_settings();
    std::printf("%d verificações, %d falhas\n", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}
