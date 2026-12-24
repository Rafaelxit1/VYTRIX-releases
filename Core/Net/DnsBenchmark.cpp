#include "DnsBenchmark.h"

#include <algorithm>
#include <random>

namespace vx::net {

namespace {
uint16_t randomId()
{
    static thread_local std::mt19937 rng{std::random_device{}()};
    return static_cast<uint16_t>(rng() & 0xFFFF);
}
}

std::optional<size_t> pickBestResolver(const std::vector<ResolverResult> &results)
{
    std::vector<size_t> ok;
    for (size_t i = 0; i < results.size(); ++i)
        if (results[i].summary.hasRtt && results[i].successPct >= 90.0) ok.push_back(i);
    if (ok.empty()) return std::nullopt;
    std::sort(ok.begin(), ok.end(), [&](size_t a, size_t b) { return results[a].summary.medianMs < results[b].summary.medianMs; });
    if (ok.size() == 1) return ok[0];
    const double best = results[ok[0]].summary.medianMs, second = results[ok[1]].summary.medianMs;
    const double need = std::max(2.0, second * 0.15);
    if (second - best >= need) return ok[0];
    return std::nullopt;
}

std::vector<ResolverResult> runDnsBenchmark(const std::vector<Resolver> &resolvers, const BenchConfig &cfg,
                                            IDnsTransport &transport, const std::atomic<bool> &cancel,
                                            const BenchProgress &progress)
{
    std::vector<ResolverResult> res(resolvers.size());
    for (size_t i = 0; i < resolvers.size(); ++i) res[i].resolver = resolvers[i];
    if (resolvers.empty() || cfg.domains.empty()) return res;

    std::vector<QType> types = {QType::A};
    if (cfg.includeAAAA) types.push_back(QType::AAAA);
    const size_t perRound = cfg.domains.size() * types.size();
    const double total = static_cast<double>(resolvers.size() * (cfg.warmupPerResolver + cfg.rounds * perRound));
    double done = 0;

    auto once = [&](size_t ri, const std::string &domain, QType t, bool measured) {
        const Resolver &r = resolvers[ri];
        const uint16_t id = randomId();
        const auto q = buildDnsQuery(id, domain, t);
        ++done;
        if (q.empty()) return;
        std::vector<uint8_t> resp; double ms = 0; std::string err;
        const bool got = transport.exchange(r.server, cfg.port, q, cfg.timeoutMs, resp, ms, err);
        if (progress && static_cast<int>(done) % 3 == 0) progress(done / total, r.label);
        if (!measured) return;
        ResolverResult &out = res[ri];
        if (!got) {
            if (err == "timeout") ++out.timeouts; else ++out.sendErrors;
            out.samples.push_back(std::nullopt);
            return;
        }
        const DnsParsed p = parseDnsResponse(resp.data(), resp.size(), id, domain, t);
        switch (p.outcome) {
        case DnsOutcome::Answer:      ++out.answers; out.samples.push_back(ms); break;
        case DnsOutcome::NxDomain:    ++out.nxdomain; out.samples.push_back(std::nullopt); break;
        case DnsOutcome::ServerError: ++out.serverErrors; out.samples.push_back(std::nullopt); break;
        default:                      ++out.malformed; out.samples.push_back(std::nullopt); break;
        }
    };

    // Aquecimento: não conta para as estatísticas.
    for (int w = 0; w < cfg.warmupPerResolver && !cancel; ++w)
        for (size_t ri = 0; ri < resolvers.size() && !cancel; ++ri)
            once(ri, cfg.domains[0], QType::A, false);

    // Rondas: a ordem dos resolvers roda a cada ronda para não favorecer o primeiro.
    for (int round = 0; round < cfg.rounds && !cancel; ++round) {
        std::vector<size_t> order(resolvers.size());
        for (size_t i = 0; i < order.size(); ++i) order[i] = (i + static_cast<size_t>(round)) % order.size();
        for (const auto &domain : cfg.domains)
            for (QType t : types)
                for (size_t ri : order) {
                    if (cancel) break;
                    once(ri, domain, t, true);
                }
    }

    for (auto &r : res) {
        r.summary = summarize(r.samples);
        const size_t measured = r.samples.size();
        r.successPct = measured ? 100.0 * r.answers / static_cast<double>(measured) : 0;
    }
    if (progress) progress(1.0, "");
    return res;
}

} // namespace vx::net
