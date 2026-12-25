#pragma once

// Ledger persistente das alterações a Windows Services (C++ puro, testável).
//
// Princípios:
//   - o ledger guarda o estado ORIGINAL do serviço antes da primeira alteração e nunca o
//     substitui por um estado já modificado (record() recusa duplicados);
//   - uma entrada só sai do ledger depois de a reposição ter sido verificada (isso é
//     feito pelo chamador; o ledger apenas expõe remove());
//   - formato versionado, com tamanho limitado e soma de verificação. Qualquer ficheiro
//     inválido é rejeitado inteiro (nunca interpretado parcialmente) para não se repor
//     valores corrompidos.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace vytrix::service {

inline constexpr std::uint32_t kLedgerMagic = 0x47444C56; // "VLDG"
inline constexpr std::uint32_t kLedgerVersion = 1;
inline constexpr std::size_t kLedgerMaxName = 256;        // limite do SCM
inline constexpr std::size_t kLedgerMaxEntries = 1024;
inline constexpr std::size_t kLedgerEntryBytes = (kLedgerMaxName + 1) * 2 + 8 * 4 + 8 * 2;
inline constexpr std::size_t kLedgerHeaderBytes = 4 * 5 + 8;
inline constexpr std::size_t kLedgerMaxBytes = kLedgerHeaderBytes + kLedgerMaxEntries * kLedgerEntryBytes;

enum class LedgerSource : std::uint32_t { Dynamic = 0, MigratedFromV2 = 1 };

struct LedgerEntry {
    std::u16string name;               // nome interno canónico do SCM
    std::uint32_t startType = 3;       // original EXATO (0..4)
    std::uint32_t delayed = 0;         // Delayed Auto Start original (só com startType == auto)
    std::uint32_t wasRunning = 0;      // estava em execução antes da alteração
    std::uint32_t appliedStartType = 4;
    std::uint32_t mode = 0;            // DisableMode usado (0 = migrado/desconhecido)
    std::uint32_t stoppedByVytrix = 0; // o VYTRIX parou o serviço
    std::uint32_t source = 0;          // LedgerSource
    std::uint32_t verified = 1;        // 1 = alteração verificada, 0 = resultado incerto
    std::uint64_t changedAt = 0;       // FILETIME (100 ns desde 1601)
    std::uint64_t operationId = 0;
};

namespace ledger_detail {

inline bool nameValid(const std::u16string &name)
{
    if (name.empty() || name.size() > kLedgerMaxName) return false;
    for (char16_t c : name)
        if (c < 0x20 || c == u'\\' || c == u'/' || c == 0xFFFF) return false;
    return true;
}

inline char16_t fold(char16_t c) { return (c >= u'A' && c <= u'Z') ? static_cast<char16_t>(c + 32) : c; }

inline bool sameName(const std::u16string &a, const std::u16string &b)
{
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (fold(a[i]) != fold(b[i])) return false;
    return true;
}

inline bool entryValid(const LedgerEntry &e)
{
    return nameValid(e.name) && e.startType <= 4 && e.delayed <= 1 &&
           (e.delayed == 0 || e.startType == 2) && e.wasRunning <= 1 &&
           e.appliedStartType <= 4 && e.mode <= 2 && e.stoppedByVytrix <= 1 &&
           (e.stoppedByVytrix == 0 || e.wasRunning == 1) &&
           e.source <= 1 && e.verified <= 1;
}

inline void put32(std::vector<std::uint8_t> &out, std::uint32_t v)
{
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}
inline void put64(std::vector<std::uint8_t> &out, std::uint64_t v)
{
    for (int i = 0; i < 8; ++i) out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}
inline std::uint32_t get32(const std::uint8_t *p)
{
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}
inline std::uint64_t get64(const std::uint8_t *p)
{
    return static_cast<std::uint64_t>(get32(p)) | (static_cast<std::uint64_t>(get32(p + 4)) << 32);
}

inline std::uint64_t checksum(const std::uint8_t *data, std::size_t bytes)
{
    std::uint64_t hash = 1469598103934665603ull; // FNV-1a 64
    for (std::size_t i = 0; i < bytes; ++i) {
        hash ^= data[i];
        hash *= 1099511628211ull;
    }
    return hash;
}

} // namespace ledger_detail

class ServiceLedger final {
public:
    enum class RecordResult { Added, AlreadyPresent, Full, Invalid };

    const std::vector<LedgerEntry> &entries() const { return entries_; }
    std::size_t size() const { return entries_.size(); }
    bool empty() const { return entries_.empty(); }

    const LedgerEntry *find(const std::u16string &name) const
    {
        for (const LedgerEntry &e : entries_)
            if (ledger_detail::sameName(e.name, name)) return &e;
        return nullptr;
    }

    LedgerEntry *findMutable(const std::u16string &name)
    {
        for (LedgerEntry &e : entries_)
            if (ledger_detail::sameName(e.name, name)) return &e;
        return nullptr;
    }

    // Guarda o estado original. Se o serviço já tem entrada, NÃO a substitui:
    // a entrada existente é a que descreve o estado anterior ao VYTRIX.
    RecordResult record(const LedgerEntry &entry)
    {
        if (!ledger_detail::entryValid(entry)) return RecordResult::Invalid;
        if (find(entry.name)) return RecordResult::AlreadyPresent;
        if (entries_.size() >= kLedgerMaxEntries) return RecordResult::Full;
        entries_.push_back(entry);
        return RecordResult::Added;
    }

    bool remove(const std::u16string &name)
    {
        const auto it = std::find_if(entries_.begin(), entries_.end(),
            [&](const LedgerEntry &e) { return ledger_detail::sameName(e.name, name); });
        if (it == entries_.end()) return false;
        entries_.erase(it);
        return true;
    }

    std::vector<std::uint8_t> serialize() const
    {
        using namespace ledger_detail;
        std::vector<std::uint8_t> payload;
        payload.reserve(entries_.size() * kLedgerEntryBytes);
        for (const LedgerEntry &e : entries_) {
            for (std::size_t i = 0; i <= kLedgerMaxName; ++i) {
                const char16_t c = i < e.name.size() ? e.name[i] : u'\0';
                payload.push_back(static_cast<std::uint8_t>(c & 0xFF));
                payload.push_back(static_cast<std::uint8_t>(c >> 8));
            }
            put32(payload, e.startType);
            put32(payload, e.delayed);
            put32(payload, e.wasRunning);
            put32(payload, e.appliedStartType);
            put32(payload, e.mode);
            put32(payload, e.stoppedByVytrix);
            put32(payload, e.source);
            put32(payload, e.verified);
            put64(payload, e.changedAt);
            put64(payload, e.operationId);
        }
        std::vector<std::uint8_t> out;
        out.reserve(kLedgerHeaderBytes + payload.size());
        put32(out, kLedgerMagic);
        put32(out, kLedgerVersion);
        put32(out, static_cast<std::uint32_t>(entries_.size()));
        put32(out, static_cast<std::uint32_t>(kLedgerEntryBytes));
        put32(out, static_cast<std::uint32_t>(payload.size()));
        put64(out, checksum(payload.data(), payload.size()));
        out.insert(out.end(), payload.begin(), payload.end());
        return out;
    }

    // Rejeita o ficheiro inteiro se qualquer verificação falhar.
    static bool parse(const std::uint8_t *data, std::size_t bytes, ServiceLedger &out)
    {
        using namespace ledger_detail;
        out = ServiceLedger{};
        if (!data || bytes < kLedgerHeaderBytes || bytes > kLedgerMaxBytes) return false;
        if (get32(data) != kLedgerMagic || get32(data + 4) != kLedgerVersion) return false;
        const std::uint32_t count = get32(data + 8);
        const std::uint32_t entryBytes = get32(data + 12);
        const std::uint32_t payloadBytes = get32(data + 16);
        const std::uint64_t sum = get64(data + 20);
        if (count > kLedgerMaxEntries || entryBytes != kLedgerEntryBytes ||
            payloadBytes != static_cast<std::uint64_t>(count) * kLedgerEntryBytes ||
            bytes != kLedgerHeaderBytes + payloadBytes) return false;
        const std::uint8_t *payload = data + kLedgerHeaderBytes;
        if (checksum(payload, payloadBytes) != sum) return false;

        ServiceLedger parsed;
        for (std::uint32_t i = 0; i < count; ++i) {
            const std::uint8_t *p = payload + static_cast<std::size_t>(i) * kLedgerEntryBytes;
            LedgerEntry e;
            std::size_t length = 0;
            while (length <= kLedgerMaxName) {
                const char16_t c = static_cast<char16_t>(p[length * 2] | (p[length * 2 + 1] << 8));
                if (c == u'\0') break;
                e.name.push_back(c);
                ++length;
            }
            if (length > kLedgerMaxName) return false;
            p += (kLedgerMaxName + 1) * 2;
            e.startType = get32(p);
            e.delayed = get32(p + 4);
            e.wasRunning = get32(p + 8);
            e.appliedStartType = get32(p + 12);
            e.mode = get32(p + 16);
            e.stoppedByVytrix = get32(p + 20);
            e.source = get32(p + 24);
            e.verified = get32(p + 28);
            e.changedAt = get64(p + 32);
            e.operationId = get64(p + 40);
            if (parsed.record(e) != RecordResult::Added) return false; // inválido ou duplicado
        }
        out = std::move(parsed);
        return true;
    }

private:
    std::vector<LedgerEntry> entries_;
};

} // namespace vytrix::service
