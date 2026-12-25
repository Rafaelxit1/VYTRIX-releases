#include "ZipPackage.h"

#include "miniz.h"

#include <algorithm>
#include <set>

namespace vytrix::update {

std::string toLowerAscii(std::string s)
{
    for (auto &c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}

namespace {
bool endsWith(const std::string &s, const std::string &suffix)
{
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool reservedDeviceName(const std::string &segment)
{
    std::string base = toLowerAscii(segment.substr(0, segment.find('.')));
    while (!base.empty() && base.back() == ' ') base.pop_back();
    static const char *names[] = {"con", "prn", "aux", "nul", "conin$", "conout$"};
    for (const char *n : names) if (base == n) return true;
    if (base.size() == 4 && (base.compare(0, 3, "com") == 0 || base.compare(0, 3, "lpt") == 0) &&
        base[3] >= '0' && base[3] <= '9') return true;
    return false;
}
}

bool isSafeRelativePath(const std::string &name, std::string *why)
{
    auto fail = [&](const char *reason) { if (why) *why = reason; return false; };
    if (name.empty()) return fail("nome vazio");
    if (name.size() > 240) return fail("nome demasiado longo");
    if (name.front() == '/') return fail("caminho absoluto");
    std::string segment;
    auto checkSegment = [&](const std::string &s) -> const char * {
        if (s.empty()) return "segmento vazio";
        if (s == "." || s == "..") return "segmento relativo (. ou ..)";
        if (s.back() == '.' || s.back() == ' ') return "segmento termina em ponto ou espaço";
        if (reservedDeviceName(s)) return "nome reservado do Windows";
        return nullptr;
    };
    for (unsigned char c : name) {
        if (c < 0x20 || c == 0x7f) return fail("caractere de controlo");
        if (c == '\\') return fail("barra invertida");
        if (c == ':') return fail("dois pontos (unidade ou fluxo alternativo)");
        if (c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') return fail("caractere inválido");
    }
    std::size_t start = 0;
    const bool isDir = name.back() == '/';
    const std::string trimmed = isDir ? name.substr(0, name.size() - 1) : name;
    for (std::size_t i = 0; i <= trimmed.size(); ++i) {
        if (i == trimmed.size() || trimmed[i] == '/') {
            if (const char *reason = checkSegment(trimmed.substr(start, i - start))) return fail(reason);
            start = i + 1;
        }
    }
    const std::string lower = toLowerAscii(trimmed);
    if (endsWith(lower, ".vytrix-old") || endsWith(lower, ".vytrix-new")) return fail("sufixo temporário reservado");
    return true;
}

bool isPeX64(const unsigned char *d, std::size_t n)
{
    if (n < 0x40 || d[0] != 'M' || d[1] != 'Z') return false;
    const std::uint32_t pe = d[0x3c] | (d[0x3d] << 8) | (d[0x3e] << 16) | (std::uint32_t(d[0x3f]) << 24);
    if (pe > n || n - pe < 6 || d[pe] != 'P' || d[pe + 1] != 'E' || d[pe + 2] != 0 || d[pe + 3] != 0) return false;
    const std::uint16_t machine = static_cast<std::uint16_t>(d[pe + 4] | (d[pe + 5] << 8));
    return machine == 0x8664;
}

struct ZipPackage::Impl
{
    mz_zip_archive zip{};
    bool open = false;
    ~Impl() { if (open) mz_zip_reader_end(&zip); }
};

ZipPackage::ZipPackage() : m_impl(std::make_unique<Impl>()) {}
ZipPackage::~ZipPackage() = default;

bool ZipPackage::open(const unsigned char *data, std::size_t size,
                      const std::vector<std::string> &required, const ZipLimits &limits)
{
    m_files.clear(); m_total = 0; m_error.clear();
    if (!data || size < 22) { m_error = "O ficheiro não é um pacote zip válido (demasiado pequeno)."; return false; }
    if (m_impl->open) { mz_zip_reader_end(&m_impl->zip); m_impl->open = false; }
    mz_zip_zero_struct(&m_impl->zip);
    if (!mz_zip_reader_init_mem(&m_impl->zip, data, size, 0)) {
        m_error = "O ficheiro não é um pacote zip válido."; return false;
    }
    m_impl->open = true;

    const mz_uint count = mz_zip_reader_get_num_files(&m_impl->zip);
    if (count == 0 || count > limits.maxEntries) { m_error = "Número de ficheiros do pacote fora dos limites."; return false; }

    std::set<std::string> seen;
    for (mz_uint i = 0; i < count; ++i) {
        mz_zip_archive_file_stat st;
        if (!mz_zip_reader_file_stat(&m_impl->zip, i, &st)) { m_error = "Entrada do pacote ilegível."; return false; }
        const std::string name = st.m_filename;
        std::string why;
        if (!isSafeRelativePath(name, &why)) { m_error = "Caminho inseguro no pacote (\"" + name + "\"): " + why + "."; return false; }
        const bool isDir = mz_zip_reader_is_file_a_directory(&m_impl->zip, i) != 0;
        if (isDir) continue;
        if (st.m_bit_flag & 1) { m_error = "O pacote tem ficheiros cifrados: \"" + name + "\"."; return false; }
        if (st.m_method != 0 && st.m_method != MZ_DEFLATED) { m_error = "Método de compressão não suportado em \"" + name + "\"."; return false; }
        // Ligações simbólicas (modo Unix S_IFLNK no atributo externo) nunca são aceites.
        const mz_uint32 hostSystem = st.m_version_made_by >> 8;
        if (hostSystem == 3 && (((st.m_external_attr >> 16) & 0170000) == 0120000)) {
            m_error = "O pacote contém uma ligação simbólica: \"" + name + "\"."; return false;
        }
        if (st.m_uncomp_size > limits.maxEntryBytes) { m_error = "Ficheiro demasiado grande no pacote: \"" + name + "\"."; return false; }
        if (st.m_uncomp_size > 1024 * 1024 &&
            st.m_uncomp_size > static_cast<std::uint64_t>(std::max<mz_uint64>(st.m_comp_size, 1)) * limits.maxRatio) {
            m_error = "Taxa de compressão suspeita em \"" + name + "\"."; return false;
        }
        const std::string key = toLowerAscii(name);
        if (!seen.insert(key).second) { m_error = "Ficheiro duplicado no pacote: \"" + name + "\"."; return false; }
        m_total += st.m_uncomp_size;
        if (m_total > limits.maxTotalBytes) { m_error = "O pacote descompactado excede o limite de tamanho."; return false; }
        m_files.push_back({name, st.m_uncomp_size, i});
    }
    // Um ficheiro não pode ser também o prefixo de diretório de outro ("a" e "a/b").
    for (const auto &a : m_files) {
        const std::string prefix = toLowerAscii(a.name) + "/";
        for (const auto &b : m_files)
            if (toLowerAscii(b.name).compare(0, prefix.size(), prefix) == 0) {
                m_error = "Conflito ficheiro/pasta no pacote: \"" + a.name + "\"."; return false;
            }
    }
    if (m_files.empty()) { m_error = "O pacote não contém ficheiros."; return false; }

    for (const auto &req : required) {
        const std::string want = toLowerAscii(req);
        const auto it = std::find_if(m_files.begin(), m_files.end(),
                                     [&](const ZipFileEntry &e) { return toLowerAscii(e.name) == want; });
        if (it == m_files.end()) { m_error = "Ficheiro essencial em falta no pacote: " + req + "."; return false; }
        if (endsWith(want, ".exe") || endsWith(want, ".dll")) {
            std::vector<unsigned char> bytes;
            std::string err;
            if (!extract(*it, &bytes, &err)) { m_error = err; return false; }
            if (!isPeX64(bytes.data(), bytes.size())) {
                m_error = "O ficheiro " + req + " não é um executável Windows x64 (pacote incompatível)."; return false;
            }
        }
    }
    return true;
}

bool ZipPackage::extract(const ZipFileEntry &entry, std::vector<unsigned char> *out, std::string *error) const
{
    if (!m_impl->open) { if (error) *error = "Pacote não aberto."; return false; }
    size_t got = 0;
    void *heap = mz_zip_reader_extract_to_heap(const_cast<mz_zip_archive *>(&m_impl->zip), entry.index, &got, 0);
    if (!heap) {
        if (error) *error = "Falha ao descompactar \"" + entry.name + "\" (dados corrompidos ou CRC inválido).";
        return false;
    }
    const bool sizeOk = got == entry.size;
    if (sizeOk) out->assign(static_cast<unsigned char *>(heap), static_cast<unsigned char *>(heap) + got);
    mz_free(heap);
    if (!sizeOk) { if (error) *error = "Tamanho inesperado em \"" + entry.name + "\"."; return false; }
    return true;
}

} // namespace vytrix::update
