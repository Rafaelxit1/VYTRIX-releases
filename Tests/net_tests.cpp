// Testes do motor de rede da spec 01 (C++ puro; corre em qualquer sistema).
// Uso: vytrix_net_tests [porta-de-um-servidor-DNS-falso-em-127.0.0.1]
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <map>

#include "DnsBenchmark.h"
#include "IpAddr.h"
#include "NetStats.h"

using namespace vx::net;
static int g_checks = 0, g_fail = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_fail; std::printf("FALHOU %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

static std::vector<uint8_t> makeResponse(const std::vector<uint8_t> &q, uint8_t rcode, int answers)
{
    std::vector<uint8_t> r = q;
    r[2] = 0x81; r[3] = static_cast<uint8_t>(0x80 | rcode);
    r[7] = static_cast<uint8_t>(answers);
    for (int i = 0; i < answers; ++i) {
        const uint8_t rec[] = {0xC0, 0x0C, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4, 1, 2, 3, 4};
        r.insert(r.end(), rec, rec + sizeof rec);
    }
    return r;
}

static void test_ip()
{
    CHECK(parseIPv4("1.1.1.1")); CHECK(parseIPv4("255.255.255.255")); CHECK(parseIPv4("0.0.0.0"));
    CHECK(!parseIPv4("256.1.1.1")); CHECK(!parseIPv4("1.1.1")); CHECK(!parseIPv4("1.1.1.1.1"));
    CHECK(!parseIPv4("01.1.1.1")); CHECK(!parseIPv4("1.1.1.1 ")); CHECK(!parseIPv4("")); CHECK(!parseIPv4("a.b.c.d"));
    CHECK(!parseIPv4("1.1.1.1;calc")); CHECK(!parseIPv4("1..1.1"));
    CHECK(parseIPv6("2606:4700:4700::1111")); CHECK(parseIPv6("2001:4860:4860::8844"));
    CHECK(parseIPv6("2620:fe::fe")); CHECK(parseIPv6("::1")); CHECK(parseIPv6("::")); CHECK(parseIPv6("fe80::1"));
    CHECK(parseIPv6("1:2:3:4:5:6:7:8")); CHECK(parseIPv6("::ffff:1.2.3.4"));
    CHECK(!parseIPv6("1:2:3:4:5:6:7:8:9")); CHECK(!parseIPv6("1::2::3")); CHECK(!parseIPv6("12345::1"));
    CHECK(!parseIPv6("gggg::1")); CHECK(!parseIPv6(":1:2")); CHECK(!parseIPv6("1:2:3:4:5:6:7")); CHECK(!parseIPv6("fe80::1%eth0"));
    CHECK(!parseIPv6("1:")); CHECK(!parseIPv6("1.1.1.1"));
    std::array<uint8_t, 16> b{}; CHECK(parseIPv6("2620:fe::9", &b)); CHECK(b[0] == 0x26 && b[1] == 0x20 && b[3] == 0xfe && b[15] == 9);
    CHECK(classifyIp("8.8.8.8") == IpFamily::V4); CHECK(classifyIp("2001:db8::53") == IpFamily::V6); CHECK(!classifyIp("x"));
    CHECK(isPrivateV4("192.168.1.1")); CHECK(isPrivateV4("10.0.0.5")); CHECK(isPrivateV4("172.20.1.1")); CHECK(!isPrivateV4("172.32.0.1")); CHECK(!isPrivateV4("8.8.8.8"));
}

static void test_stats()
{
    CHECK(median({1, 3, 2}) == 2); CHECK(median({1, 2, 3, 4}) == 2.5); CHECK(median({}) == 0);
    std::vector<double> v; for (int i = 1; i <= 100; ++i) v.push_back(i);
    CHECK(percentile(v, 95) == 95); CHECK(percentile(v, 50) == 50); CHECK(percentile({7}, 95) == 7);
    CHECK(jitterMs({10, 12, 9}) == 2.5); CHECK(jitterMs({5}) == 0);
    std::vector<Sample> s = {10.0, std::nullopt, 12.0, std::nullopt, 9.0};
    Summary m = summarize(s);
    CHECK(m.sent == 5 && m.received == 3); CHECK(m.lossPct == 40.0); CHECK(m.medianMs == 10.0);
    CHECK(m.minMs == 9.0 && m.maxMs == 12.0);
    CHECK(m.jitterMs == 2.5);                       // timeouts ignorados no jitter: |12-10|, |9-12| -> 2.5
    Summary none = summarize({std::nullopt, std::nullopt});
    CHECK(!none.hasRtt); CHECK(none.lossPct == 100.0); CHECK(none.medianMs == 0 && !none.hasRtt);   // sem RTT: UI mostra "—"
    CHECK(!summarize({}).hasRtt);
}

static void test_diagnose()
{
    auto mk = [](size_t sent, size_t rec, double med, double jit) { Summary s; s.sent = sent; s.received = rec;
        s.hasRtt = rec > 0; s.medianMs = med; s.jitterMs = jit; s.lossPct = sent ? 100.0 * (sent - rec) / sent : 0; return s; };
    CHECK(diagnose(mk(5, 5, 1, 0), true, mk(5, 5, 20, 1)).level == "info");
    CHECK(diagnose(mk(20, 0, 0, 0), true, mk(20, 0, 0, 0)).level == "bad");
    CHECK(diagnose(mk(20, 20, 1, 0), true, mk(20, 0, 0, 0)).level == "warn");     // destino sem ICMP, gateway ok
    CHECK(diagnose(mk(20, 20, 1, 0), true, mk(20, 0, 0, 0)).text.find("Sem resposta ICMP") != std::string::npos);
    CHECK(diagnose(mk(20, 17, 1, 0), true, mk(20, 20, 20, 1)).level == "warn");   // perda no gateway
    CHECK(diagnose(mk(20, 20, 1, 0), true, mk(20, 18, 20, 1)).level == "warn");   // perda só no destino
    CHECK(diagnose(mk(20, 20, 1, 0), true, mk(20, 20, 20, 40)).level == "warn");  // jitter
    CHECK(diagnose(mk(20, 20, 1, 0), true, mk(20, 20, 20, 1)).level == "ok");
    CHECK(diagnose(mk(0, 0, 0, 0), false, mk(20, 20, 20, 1)).level == "ok");     // sem gateway conhecido
}

static void test_policy()
{
    CHECK(!sustainedBetter({{50, 30}, {50, 30}}));                       // poucas rondas
    CHECK(sustainedBetter({{50, 30}, {52, 31}, {49, 30}}));
    CHECK(!sustainedBetter({{50, 30}, {52, 51}, {49, 30}}));             // uma ronda sem melhoria
    CHECK(!sustainedBetter({{10, 8}, {10, 8}, {10, 8}}));                // melhoria < 5 ms
    CHECK(!sustainedBetter({{100, 90}, {100, 90}, {100, 90}}));          // < 20%
    CHECK(!sustainedBetter({{0, 5}, {50, 30}, {50, 30}}));               // dado inválido
    CHECK(memoryPressure(50, 40).level == 0); CHECK(memoryPressure(15, 40).level == 1);
    CHECK(memoryPressure(8, 40).level == 2);  CHECK(memoryPressure(50, 92).level == 2);
    CHECK(memoryPressure(3, 40).level == 3);  CHECK(memoryPressure(50, 97).level == 3);
    CHECK(isProtectedProcess("lsass.exe")); CHECK(isProtectedProcess("LSASS.EXE")); CHECK(isProtectedProcess("MsMpEng.exe"));
    CHECK(isProtectedProcess("explorer.exe")); CHECK(!isProtectedProcess("chrome.exe")); CHECK(!isProtectedProcess("notepad.exe"));
}

static void test_packet()
{
    auto q = buildDnsQuery(0xABCD, "www.example.com", QType::A);
    CHECK(q.size() == 12 + 17 + 4); CHECK(q[0] == 0xAB && q[1] == 0xCD); CHECK(q[2] == 1 && q[5] == 1);
    CHECK(q[12] == 3 && q[13] == 'w');
    CHECK(buildDnsQuery(1, "", QType::A).empty()); CHECK(buildDnsQuery(1, "a..b", QType::A).empty());
    CHECK(buildDnsQuery(1, std::string(64, 'a') + ".com", QType::A).empty()); CHECK(buildDnsQuery(1, "bad name.com", QType::A).empty());
    CHECK(!buildDnsQuery(1, "example.com.", QType::AAAA).empty());

    auto ok = makeResponse(q, 0, 1);
    auto p = parseDnsResponse(ok.data(), ok.size(), 0xABCD, "www.example.com", QType::A);
    CHECK(p.outcome == DnsOutcome::Answer && p.answers == 1);
    CHECK(parseDnsResponse(ok.data(), ok.size(), 0x1111, "www.example.com", QType::A).outcome == DnsOutcome::Malformed);   // ID errado
    CHECK(parseDnsResponse(ok.data(), ok.size(), 0xABCD, "www.other.com", QType::A).outcome == DnsOutcome::Malformed);     // pergunta errada
    CHECK(parseDnsResponse(ok.data(), ok.size(), 0xABCD, "WWW.EXAMPLE.COM", QType::A).outcome == DnsOutcome::Answer);      // case-insensitive
    CHECK(parseDnsResponse(ok.data(), ok.size(), 0xABCD, "www.example.com", QType::AAAA).outcome == DnsOutcome::Malformed);
    CHECK(parseDnsResponse(q.data(), q.size(), 0xABCD, "www.example.com", QType::A).outcome == DnsOutcome::Malformed);     // QR=0
    CHECK(parseDnsResponse(ok.data(), 5, 0xABCD, "www.example.com", QType::A).outcome == DnsOutcome::Malformed);
    auto cut = ok; cut.resize(cut.size() - 3);
    CHECK(parseDnsResponse(cut.data(), cut.size(), 0xABCD, "www.example.com", QType::A).outcome == DnsOutcome::Malformed); // registo truncado
    CHECK(parseDnsResponse(makeResponse(q, 3, 0).data(), makeResponse(q, 3, 0).size(), 0xABCD, "www.example.com", QType::A).outcome == DnsOutcome::NxDomain);
    auto sf = makeResponse(q, 2, 0);
    CHECK(parseDnsResponse(sf.data(), sf.size(), 0xABCD, "www.example.com", QType::A).outcome == DnsOutcome::ServerError);
    auto nodata = makeResponse(q, 0, 0);
    auto pn = parseDnsResponse(nodata.data(), nodata.size(), 0xABCD, "www.example.com", QType::A);
    CHECK(pn.outcome == DnsOutcome::Answer && pn.answers == 0);
    auto loop = ok; loop[q.size()] = 0xC0; loop[q.size() + 1] = static_cast<uint8_t>(q.size());   // ponteiro para si próprio
    CHECK(parseDnsResponse(loop.data(), loop.size(), 0xABCD, "www.example.com", QType::A).outcome == DnsOutcome::Malformed);
    auto lies = ok; lies[7] = 9;                                      // diz ter 9 respostas
    CHECK(parseDnsResponse(lies.data(), lies.size(), 0xABCD, "www.example.com", QType::A).outcome == DnsOutcome::Malformed);
    // lixo aleatório nunca crasha
    unsigned seed = 7;
    auto rnd = [&seed]() { seed = seed * 1103515245u + 12345u; return (seed >> 16) & 0x7fffu; };
    for (int n = 0; n < 2000; ++n) {
        std::vector<uint8_t> junk(static_cast<size_t>(rnd() % 80));
        for (auto &b : junk) b = static_cast<uint8_t>(rnd());
        if (junk.size() > 3) { junk[2] |= 0x80; }
        parseDnsResponse(junk.data(), junk.size(), 1, "a.com", QType::A);
    }
    CHECK(true);
}

// Transporte simulado: cada resolver tem uma latência fixa e uma taxa de timeout.
struct FakeTransport : IDnsTransport {
    std::map<std::string, double> latency;
    std::map<std::string, int> timeoutEvery;   // 0 = nunca
    std::map<std::string, int> calls;
    std::vector<std::string> order;
    bool corrupt = false;
    std::atomic<bool> *cancelAfter = nullptr; int cancelAt = -1; int total = 0;
    bool exchange(const std::string &server, uint16_t, const std::vector<uint8_t> &q, int, std::vector<uint8_t> &resp,
                  double &ms, std::string &err) override
    {
        ++total; if (cancelAfter && total == cancelAt) *cancelAfter = true;
        int n = ++calls[server]; order.push_back(server);
        if (timeoutEvery[server] && n % timeoutEvery[server] == 0) { err = "timeout"; return false; }
        resp = makeResponse(q, 0, 1);
        if (corrupt) resp[0] ^= 0xFF;
        ms = latency[server]; return true;
    }
};

static void test_benchmark()
{
    std::vector<Resolver> rs = {{"a", "A", "", "1.1.1.1"}, {"b", "B", "", "8.8.8.8"}, {"c", "C", "", "9.9.9.9"}};
    FakeTransport t; t.latency = {{"1.1.1.1", 10}, {"8.8.8.8", 30}, {"9.9.9.9", 31}}; t.timeoutEvery["9.9.9.9"] = 4;
    std::atomic<bool> cancel{false}; BenchConfig cfg; cfg.rounds = 4;
    auto res = runDnsBenchmark(rs, cfg, t, cancel);
    CHECK(res.size() == 3);
    const size_t perResolver = cfg.rounds * cfg.domains.size();
    CHECK(res[0].samples.size() == perResolver);
    CHECK(res[0].summary.medianMs == 10 && res[0].successPct == 100.0);
    CHECK(res[2].timeouts > 0 && res[2].summary.lossPct > 0);
    for (const auto &s : res[2].samples) if (s) CHECK(*s > 0);          // um timeout nunca é 0 ms
    CHECK(res[2].summary.received + static_cast<size_t>(res[2].timeouts) == res[2].summary.sent);
    // aquecimento não conta, mas é enviado
    CHECK(t.calls["1.1.1.1"] == static_cast<int>(perResolver) + cfg.warmupPerResolver);
    // a ordem roda entre rondas: o primeiro resolver da 1ª e da 2ª ronda não é sempre o mesmo
    const size_t roundLen = cfg.domains.size() * rs.size();
    const size_t base = cfg.warmupPerResolver * rs.size();
    CHECK(t.order[base] != t.order[base + roundLen]);
    auto best = pickBestResolver(res);
    CHECK(best && *best == 0);

    // medianas semelhantes -> sem vencedor
    FakeTransport t2; t2.latency = {{"1.1.1.1", 10}, {"8.8.8.8", 11}, {"9.9.9.9", 40}};
    auto r2 = runDnsBenchmark(rs, cfg, t2, cancel);
    CHECK(!pickBestResolver(r2));
    // resolver pouco fiável nunca é "o melhor"
    FakeTransport t3; t3.latency = {{"1.1.1.1", 5}, {"8.8.8.8", 30}, {"9.9.9.9", 60}}; t3.timeoutEvery["1.1.1.1"] = 2;
    auto r3 = runDnsBenchmark(rs, cfg, t3, cancel);
    auto b3 = pickBestResolver(r3); CHECK(b3 && *b3 == 1);
    // respostas corrompidas contam como malformadas, não como latência
    FakeTransport t4; t4.latency = {{"1.1.1.1", 10}, {"8.8.8.8", 10}, {"9.9.9.9", 10}}; t4.corrupt = true;
    auto r4 = runDnsBenchmark(rs, cfg, t4, cancel);
    CHECK(r4[0].malformed == static_cast<int>(perResolver) && !r4[0].summary.hasRtt && !pickBestResolver(r4));
    // cancelamento interrompe cedo
    FakeTransport t5; t5.latency = {{"1.1.1.1", 10}, {"8.8.8.8", 10}, {"9.9.9.9", 10}};
    std::atomic<bool> c5{false}; t5.cancelAfter = &c5; t5.cancelAt = 10;
    runDnsBenchmark(rs, cfg, t5, c5);
    CHECK(t5.total < 20);
    // sem resolvers / sem domínios
    CHECK(runDnsBenchmark({}, cfg, t, cancel).empty());
}

static void test_live(int port)
{
    UdpDnsTransport udp;
    std::vector<Resolver> rs = {{"fake", "Falso", "", "127.0.0.1"}};
    BenchConfig cfg; cfg.port = static_cast<uint16_t>(port); cfg.rounds = 2; cfg.timeoutMs = 800;
    std::atomic<bool> cancel{false};
    auto res = runDnsBenchmark(rs, cfg, udp, cancel);
    std::printf("live: respostas=%d nx=%d erro=%d malformadas=%d timeouts=%d mediana=%.3f ms\n", res[0].answers, res[0].nxdomain,
                res[0].serverErrors, res[0].malformed, res[0].timeouts, res[0].summary.medianMs);
    CHECK(res[0].answers == static_cast<int>(cfg.domains.size()) * cfg.rounds);
    CHECK(res[0].summary.hasRtt && res[0].summary.medianMs > 0 && res[0].summary.medianMs < 500);
    // porta onde ninguém responde -> timeouts, nunca 0 ms
    BenchConfig dead = cfg; dead.port = 9; dead.rounds = 1; dead.timeoutMs = 150;
    auto r2 = runDnsBenchmark(rs, dead, udp, cancel);
    CHECK(r2[0].answers == 0 && !r2[0].summary.hasRtt && r2[0].summary.lossPct == 100.0);
    // IP inválido nunca é "resolvido" como nome
    std::vector<uint8_t> resp; double ms = 0; std::string err;
    CHECK(!udp.exchange("localhost", 53, buildDnsQuery(1, "a.com", QType::A), 100, resp, ms, err));
    // origem inválida
    UdpDnsTransport badSrc("999.1.1.1");
    CHECK(!badSrc.exchange("127.0.0.1", static_cast<uint16_t>(port), buildDnsQuery(1, "a.com", QType::A), 200, resp, ms, err));
    // origem válida (loopback)
    UdpDnsTransport okSrc("127.0.0.1");
    CHECK(okSrc.exchange("127.0.0.1", static_cast<uint16_t>(port), buildDnsQuery(2, "a.com", QType::A), 800, resp, ms, err));
}

int main(int argc, char **argv)
{
    test_ip(); test_stats(); test_diagnose(); test_policy(); test_packet(); test_benchmark();
    if (argc > 1) test_live(std::atoi(argv[1]));
    std::printf("%d verificações, %d falhas\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
