#pragma once
// Pacotes DNS (RFC 1035) — construção da pergunta e validação estrita da resposta.
#include <cstdint>
#include <string>
#include <vector>

namespace vx::net {

enum class QType : uint16_t { A = 1, AAAA = 28 };

// Constrói uma pergunta com RD=1. Devolve vazio se o nome for inválido.
std::vector<uint8_t> buildDnsQuery(uint16_t id, const std::string &name, QType type);

enum class DnsOutcome {
    Answer,      // resposta válida (inclui NODATA: rcode 0 sem registos)
    NxDomain,    // resposta válida, domínio inexistente
    ServerError, // resposta válida com outro rcode (SERVFAIL, REFUSED, ...)
    Malformed,   // não é uma resposta aceitável (id/pergunta errados, truncada, lixo)
    Timeout,
    SendError
};

struct DnsParsed {
    DnsOutcome outcome = DnsOutcome::Malformed;
    uint8_t rcode = 0;
    uint16_t answers = 0;
    bool truncated = false;
    std::string detail;
};

// Valida: tamanho, QR=1, opcode=0, ID igual, 1 pergunta igual à enviada, registos dentro do pacote.
DnsParsed parseDnsResponse(const uint8_t *data, size_t len, uint16_t expectId, const std::string &qname, QType qtype);

} // namespace vx::net
