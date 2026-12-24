#include "DnsPacket.h"

#include <algorithm>
#include <cctype>

namespace vx::net {

namespace {
uint16_t rd16(const uint8_t *p) { return static_cast<uint16_t>(p[0] << 8 | p[1]); }

bool encodeName(const std::string &name, std::vector<uint8_t> &out)
{
    std::string n = name;
    if (!n.empty() && n.back() == '.') n.pop_back();
    if (n.empty() || n.size() > 253) return false;
    size_t start = 0;
    while (start <= n.size()) {
        size_t dot = n.find('.', start);
        if (dot == std::string::npos) dot = n.size();
        size_t len = dot - start;
        if (len == 0 || len > 63) return false;
        for (size_t i = start; i < dot; ++i) {
            unsigned char c = static_cast<unsigned char>(n[i]);
            if (!(std::isalnum(c) || c == '-' || c == '_')) return false;
        }
        out.push_back(static_cast<uint8_t>(len));
        out.insert(out.end(), n.begin() + static_cast<long>(start), n.begin() + static_cast<long>(dot));
        start = dot + 1;
        if (dot == n.size()) break;
    }
    out.push_back(0);
    return true;
}

// Lê um nome (com compressão) a partir de pos; devolve o nome em minúsculas e avança pos
// para depois do nome no ponto de origem. Falha se sair do pacote ou houver ciclos.
bool readName(const uint8_t *d, size_t len, size_t &pos, std::string &name)
{
    name.clear();
    size_t p = pos;
    bool jumped = false;
    int hops = 0;
    while (true) {
        if (p >= len) return false;
        uint8_t l = d[p];
        if ((l & 0xC0) == 0xC0) {
            if (p + 1 >= len) return false;
            size_t target = static_cast<size_t>((l & 0x3F) << 8 | d[p + 1]);
            if (!jumped) pos = p + 2;
            jumped = true;
            if (++hops > 16 || target >= len) return false;
            p = target;
            continue;
        }
        if (l & 0xC0) return false;
        if (l == 0) { if (!jumped) pos = p + 1; break; }
        if (p + 1 + l > len || name.size() + l + 1 > 255) return false;
        if (!name.empty()) name.push_back('.');
        for (size_t i = 0; i < l; ++i) name.push_back(static_cast<char>(std::tolower(d[p + 1 + i])));
        p += 1 + l;
    }
    return true;
}
} // namespace

std::vector<uint8_t> buildDnsQuery(uint16_t id, const std::string &name, QType type)
{
    std::vector<uint8_t> q = {static_cast<uint8_t>(id >> 8), static_cast<uint8_t>(id & 0xff),
                              0x01, 0x00,   // RD
                              0, 1, 0, 0, 0, 0, 0, 0};
    if (!encodeName(name, q)) return {};
    q.push_back(0); q.push_back(static_cast<uint8_t>(static_cast<uint16_t>(type)));
    q.push_back(0); q.push_back(1);          // classe IN
    return q;
}

DnsParsed parseDnsResponse(const uint8_t *d, size_t len, uint16_t expectId, const std::string &qname, QType qtype)
{
    DnsParsed r;
    auto bad = [&](const char *why) { r.outcome = DnsOutcome::Malformed; r.detail = why; return r; };
    if (!d || len < 12) return bad("pacote demasiado curto");
    if (rd16(d) != expectId) return bad("ID de transação diferente");
    const uint8_t flags1 = d[2], flags2 = d[3];
    if (!(flags1 & 0x80)) return bad("não é uma resposta");
    if (((flags1 >> 3) & 0x0F) != 0) return bad("opcode inesperado");
    r.truncated = (flags1 & 0x02) != 0;
    r.rcode = flags2 & 0x0F;
    const uint16_t qd = rd16(d + 4), an = rd16(d + 6);
    if (qd != 1) return bad("número de perguntas inesperado");

    size_t pos = 12;
    std::string qn;
    if (!readName(d, len, pos, qn)) return bad("nome da pergunta inválido");
    if (pos + 4 > len) return bad("pergunta truncada");
    std::string want = qname;
    if (!want.empty() && want.back() == '.') want.pop_back();
    std::transform(want.begin(), want.end(), want.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (qn != want) return bad("pergunta diferente da enviada");
    if (rd16(d + pos) != static_cast<uint16_t>(qtype) || rd16(d + pos + 2) != 1) return bad("tipo/classe diferentes");
    pos += 4;

    // Percorre os registos de resposta para garantir que cabem no pacote.
    if (!r.truncated || an > 0) {
        for (uint16_t i = 0; i < an; ++i) {
            std::string tmp;
            if (!readName(d, len, pos, tmp)) return bad("registo inválido");
            if (pos + 10 > len) return bad("registo truncado");
            uint16_t rdlen = rd16(d + pos + 8);
            pos += 10;
            if (pos + rdlen > len) return bad("dados do registo fora do pacote");
            pos += rdlen;
        }
    }
    r.answers = an;
    if (r.rcode == 0) r.outcome = DnsOutcome::Answer;
    else if (r.rcode == 3) r.outcome = DnsOutcome::NxDomain;
    else r.outcome = DnsOutcome::ServerError;
    return r;
}

} // namespace vx::net
