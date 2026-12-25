// Testes do núcleo do atualizador: SHA-256, semver, validação do zip e instalação transacional.
#include "Update/Sha256.h"
#include "Update/SemVer.h"
#include "Update/UpdateInstaller.h"
#include "Update/ZipPackage.h"

#include "miniz.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

using namespace vytrix::update;
namespace fs = std::filesystem;

static int checks = 0, failures = 0;
static void check(bool ok, const char *label)
{
    ++checks;
    if (!ok) { ++failures; std::printf("FALHOU: %s\n", label); }
}

struct Item { std::string name; std::vector<unsigned char> data; mz_uint32 attr = 0; int level = MZ_DEFAULT_LEVEL; };

static std::vector<unsigned char> fakePe(bool x64, std::size_t extra = 64)
{
    std::vector<unsigned char> d(0x100 + extra, 0);
    d[0] = 'M'; d[1] = 'Z'; d[0x3c] = 0x80;
    d[0x80] = 'P'; d[0x81] = 'E';
    const unsigned machine = x64 ? 0x8664 : 0x014c;
    d[0x84] = machine & 0xff; d[0x85] = machine >> 8;
    return d;
}

static std::vector<unsigned char> makeZip(const std::vector<Item> &items)
{
    mz_zip_archive z{};
    mz_zip_zero_struct(&z);
    mz_zip_writer_init_heap(&z, 0, 0);
    for (const auto &i : items) {
        mz_zip_writer_add_mem_ex(&z, i.name.c_str(), i.data.data(), i.data.size(), nullptr, 0,
                                 i.level, 0, 0);
    }
    void *buf = nullptr; size_t size = 0;
    mz_zip_writer_finalize_heap_archive(&z, &buf, &size);
    std::vector<unsigned char> out(static_cast<unsigned char *>(buf), static_cast<unsigned char *>(buf) + size);
    mz_zip_writer_end(&z);
    mz_free(buf);
    return out;
}

static std::vector<unsigned char> bytes(const std::string &s) { return {s.begin(), s.end()}; }
static const std::vector<std::string> kRequired = {"VYTRIX.exe", "VytrixService.exe", "VYTRIXUpdater.exe"};

static std::vector<Item> goodItems(const std::string &tag = "novo")
{
    return {{"VYTRIX.exe", fakePe(true, 200)}, {"VytrixService.exe", fakePe(true)},
            {"VYTRIXUpdater.exe", fakePe(true)}, {"Qt6Core.dll", bytes("qt-" + tag)},
            {"platforms/qwindows.dll", bytes("plat-" + tag)}};
}

static std::string readFile(const fs::path &p)
{
    std::ifstream in(p, std::ios::binary); std::stringstream ss; ss << in.rdbuf(); return ss.str();
}
static void writeFile(const fs::path &p, const std::string &s)
{
    fs::create_directories(p.parent_path());
    std::ofstream out(p, std::ios::binary); out << s;
}

int main()
{
    // ---- SHA-256 ----
    check(Sha256::hex("", 0) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "sha256 vazio");
    check(Sha256::hex("abc", 3) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "sha256 abc");
    {
        Sha256 h; std::string chunk(1000, 'a');
        for (int i = 0; i < 1000; ++i) h.update(chunk.data(), chunk.size());
        check(h.finishHex() == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0", "sha256 1M x 'a' (por blocos)");
        const char *two = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
        check(Sha256::hex(two, std::strlen(two)) == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1", "sha256 56 bytes (limite de padding)");
    }

    // ---- SemVer ----
    SemVer a, b;
    check(parseSemVer("v0.2.0", &a) && a.major == 0 && a.minor == 2, "semver v0.2.0");
    check(parseSemVer("1.10.0", &a) && parseSemVer("1.9.0", &b) && compareSemVer(a, b) > 0, "1.10.0 > 1.9.0 (numérico, não texto)");
    check(parseSemVer("0.3.0", &a) && parseSemVer("0.2.9", &b) && compareSemVer(a, b) > 0, "0.3.0 > 0.2.9");
    check(parseSemVer("0.2.0", &a) && parseSemVer("0.2.0", &b) && compareSemVer(a, b) == 0, "iguais");
    check(parseSemVer("1.0.0", &a) && parseSemVer("1.0.0-rc.1", &b) && compareSemVer(a, b) > 0 && b.isPrerelease(), "estável > rc");
    check(parseSemVer("1.0.0-beta.2", &a) && parseSemVer("1.0.0-beta.11", &b) && compareSemVer(a, b) < 0, "beta.2 < beta.11");
    check(parseSemVer("1.0.0-alpha", &a) && parseSemVer("1.0.0-alpha.1", &b) && compareSemVer(a, b) < 0, "alpha < alpha.1");
    check(parseSemVer("1.0.0-1", &a) && parseSemVer("1.0.0-a", &b) && compareSemVer(a, b) < 0, "numérico < alfanumérico");
    check(parseSemVer("1.2.3+build5", &a) && parseSemVer("1.2.3", &b) && compareSemVer(a, b) == 0, "build ignorado");
    for (const char *bad : {"", "1", "1.2", "1.2.3.4", "01.2.3", "1.2.x", "v", "1.2.3-", "1.2.3-a..b", "1.2.3+", "-1.2.3", "1.2.3-01", "99999999999.0.0"})
        check(!parseSemVer(bad, nullptr), (std::string("semver inválido: ") + bad).c_str());

    // ---- Caminhos ----
    for (const char *ok : {"VYTRIX.exe", "platforms/qwindows.dll", "qml/a/b.qml", "dir/"})
        check(isSafeRelativePath(ok), (std::string("caminho válido: ") + ok).c_str());
    for (const char *bad : {"", "/etc/passwd", "../evil.dll", "a/../../evil", "a/./b", "a//b", "C:/Windows/x.dll", "C:evil", "..\\evil", "a\\b",
                            "file.exe:stream", "NUL", "con.txt", "COM1", "lpt9.log", "aux/x", "trail.", "trail /x", "a/b ", "x.vytrix-old", "y.VYTRIX-NEW",
                            "bad|name", "bad?name", "ctl\x01name"})
        check(!isSafeRelativePath(bad), (std::string("caminho recusado: ") + bad).c_str());
    check(!isSafeRelativePath(std::string(300, 'a')), "caminho demasiado longo");

    // ---- Zip ----
    {
        const auto zip = makeZip(goodItems());
        ZipPackage p;
        check(p.open(zip.data(), zip.size(), kRequired), "zip válido abre");
        check(p.files().size() == 5, "5 ficheiros");
    }
    {
        auto items = goodItems(); items.erase(items.begin() + 1);
        const auto zip = makeZip(items); ZipPackage p;
        check(!p.open(zip.data(), zip.size(), kRequired) && p.error().find("VytrixService.exe") != std::string::npos, "ficheiro essencial em falta");
    }
    {
        auto items = goodItems(); items[0].data = fakePe(false);
        const auto zip = makeZip(items); ZipPackage p;
        check(!p.open(zip.data(), zip.size(), kRequired) && p.error().find("x64") != std::string::npos, "exe de 32 bits recusado");
    }
    {
        auto items = goodItems(); items[0].data = bytes("isto não é um executável");
        const auto zip = makeZip(items); ZipPackage p;
        check(!p.open(zip.data(), zip.size(), kRequired), "exe sem cabeçalho PE recusado");
    }
    for (const char *evil : {"../fora.dll", "a/../../fora.dll", "C:/x.dll", "a\\b.dll", "x.dll:ads", "NUL", "dir/../../../x"}) {
        auto items = goodItems(); items.push_back({evil, bytes("x")});
        const auto zip = makeZip(items); ZipPackage p;
        check(!p.open(zip.data(), zip.size(), kRequired), (std::string("zip com caminho malicioso recusado: ") + evil).c_str());
    }
    {
        auto items = goodItems(); items.push_back({"QT6CORE.DLL", bytes("dup")});
        const auto zip = makeZip(items); ZipPackage p;
        check(!p.open(zip.data(), zip.size(), kRequired), "duplicado sem distinguir maiúsculas");
    }
    {
        auto items = goodItems(); items.push_back({"platforms", bytes("x")});
        const auto zip = makeZip(items); ZipPackage p;
        check(!p.open(zip.data(), zip.size(), kRequired), "conflito ficheiro/pasta");
    }
    {
        auto items = goodItems(); items.push_back({"link.dll", bytes("alvo"), (0120777u << 16)});
        auto zip = makeZip(items); ZipPackage p;
        // O miniz grava sempre "DOS" como sistema de origem; marcar a entrada como Unix (3), como faz o utilitário zip.
        for (std::size_t i = 0; i + 46 < zip.size(); ++i)
            if (zip[i] == 'P' && zip[i+1] == 'K' && zip[i+2] == 1 && zip[i+3] == 2 &&
                std::memcmp(&zip[i + 46], "link.dll", 8) == 0) { zip[i + 5] = 3; zip[i + 38] = 0; zip[i + 39] = 0; zip[i + 40] = 0xff; zip[i + 41] = 0xa1; }  // 0120777
        check(!p.open(zip.data(), zip.size(), kRequired), "ligação simbólica recusada");
    }
    {
        const auto zip = makeZip(goodItems()); ZipPackage p;
        check(!p.open(zip.data(), zip.size() / 2, kRequired), "zip truncado recusado");
        check(!p.open(zip.data(), 10, kRequired), "zip minúsculo recusado");
        std::vector<unsigned char> junk(4096, 0x5a); ZipPackage q;
        check(!q.open(junk.data(), junk.size(), kRequired), "lixo recusado");
    }
    {
        ZipLimits lim; lim.maxEntries = 3;
        const auto zip = makeZip(goodItems()); ZipPackage p;
        check(!p.open(zip.data(), zip.size(), kRequired, lim), "limite de entradas");
        ZipLimits lim2; lim2.maxTotalBytes = 100;
        ZipPackage q;
        check(!q.open(zip.data(), zip.size(), kRequired, lim2), "limite de tamanho total");
    }
    {   // dados corrompidos (CRC) detetados na extração
        auto items = goodItems(); items[3].data = bytes(std::string(500, 'Z')); items[3].level = 0;
        auto zip = makeZip(items);
        for (std::size_t i = 0; i + 8 < zip.size(); ++i)
            if (std::memcmp(&zip[i], "ZZZZZZZZ", 8) == 0) { zip[i] ^= 0xff; break; }   // só se estiver "stored"
        ZipPackage p;
        const bool opened = p.open(zip.data(), zip.size(), kRequired);
        bool corruptCaught = !opened;
        if (opened) for (const auto &f : p.files()) {
            std::vector<unsigned char> out; std::string err;
            if (!p.extract(f, &out, &err)) corruptCaught = true;
        }
        check(corruptCaught, "corrupção detetada (CRC ou estrutura)");
    }

    // ---- Instalação transacional ----
    const fs::path root = fs::temp_directory_path() / "vytrix_update_tests";
    fs::remove_all(root);
    auto setupInstall = [&](const char *name) {
        const fs::path dir = root / name;
        writeFile(dir / "VYTRIX.exe", "exe-antigo");
        writeFile(dir / "Qt6Core.dll", "qt-antigo");
        writeFile(dir / "platforms/qwindows.dll", "plat-antigo");
        writeFile(dir / "VYTRIXUpdater.exe", "upd-antigo");
        writeFile(dir / "VytrixService.exe", "svc-antigo");
        writeFile(dir / "definicoes-do-utilizador.json", "{\"dados\":1}");   // ficheiro fora do pacote
        return dir;
    };
    const auto zipBytes = makeZip(goodItems());
    ZipPackage pkg;
    check(pkg.open(zipBytes.data(), zipBytes.size(), kRequired), "pacote de teste abre");

    {   // sucesso
        const fs::path dir = setupInstall("ok");
        InstallTransaction tx(dir);
        check(tx.stage(pkg) && tx.swap() && tx.verify(pkg), "instalação completa");
        check(fs::exists(dir / "Qt6Core.dll.vytrix-old"), "cópia de segurança existe antes do commit");
        tx.commit();
        check(!fs::exists(dir / "Qt6Core.dll.vytrix-old"), "cópia de segurança removida após commit");
        check(readFile(dir / "Qt6Core.dll") == "qt-novo" && readFile(dir / "platforms/qwindows.dll") == "plat-novo", "ficheiros novos instalados");
        check(readFile(dir / "definicoes-do-utilizador.json") == "{\"dados\":1}", "dados do utilizador intactos");
        check(!tx.rollback(), "rollback depois do commit não faz nada");
    }
    {   // falha ao preparar: nada muda
        const fs::path dir = setupInstall("stagefail");
        InstallTransaction tx(dir, {}, [](const char *s, const std::string &f) { return std::string(s) == "stage" && f == "Qt6Core.dll"; });
        check(!tx.stage(pkg), "falha na preparação");
        check(readFile(dir / "VYTRIX.exe") == "exe-antigo" && readFile(dir / "Qt6Core.dll") == "qt-antigo", "nada alterado");
        bool leftovers = false;
        for (auto &e : fs::recursive_directory_iterator(dir)) if (e.path().string().find(".vytrix-") != std::string::npos) leftovers = true;
        check(!leftovers, "sem temporários após falha na preparação");
    }
    {   // falha a meio da troca: rollback total
        const fs::path dir = setupInstall("swapfail");
        InstallTransaction tx(dir, {}, [](const char *s, const std::string &f) { return std::string(s) == "swap" && f == "Qt6Core.dll"; });
        check(tx.stage(pkg), "preparação ok");
        check(!tx.swap(), "falha a meio da troca");
        check(readFile(dir / "VYTRIX.exe") == "exe-antigo", "VYTRIX.exe restaurado");
        check(readFile(dir / "Qt6Core.dll") == "qt-antigo" && readFile(dir / "platforms/qwindows.dll") == "plat-antigo", "restantes restaurados");
        check(readFile(dir / "VytrixService.exe") == "svc-antigo", "serviço restaurado");
        bool leftovers = false;
        for (auto &e : fs::recursive_directory_iterator(dir)) if (e.path().string().find(".vytrix-") != std::string::npos) leftovers = true;
        check(!leftovers, "sem temporários após rollback");
        check(readFile(dir / "definicoes-do-utilizador.json") == "{\"dados\":1}", "dados intactos após rollback");
    }
    {   // verificação falha após a troca: rollback explícito
        const fs::path dir = setupInstall("verifyfail");
        InstallTransaction tx(dir, {}, [](const char *s, const std::string &) { return std::string(s) == "verify"; });
        check(tx.stage(pkg) && tx.swap() && !tx.verify(pkg), "verificação falha");
        check(tx.rollback(), "rollback bem-sucedido");
        check(readFile(dir / "VYTRIX.exe") == "exe-antigo" && readFile(dir / "Qt6Core.dll") == "qt-antigo", "versão anterior restaurada");
    }
    {   // ficheiro novo (sem original) é removido no rollback
        const fs::path dir = setupInstall("newfile");
        auto items = goodItems(); items.push_back({"extra/novo.dll", bytes("novo")});
        const auto z = makeZip(items); ZipPackage p; p.open(z.data(), z.size(), kRequired);
        InstallTransaction tx(dir, {}, [](const char *s, const std::string &f) { return std::string(s) == "swap" && f == "extra/novo.dll"; });
        check(tx.stage(p) && !tx.swap(), "falha no último ficheiro");
        check(!fs::exists(dir / "extra/novo.dll"), "ficheiro novo removido");
        check(readFile(dir / "VYTRIX.exe") == "exe-antigo", "anteriores repostos");
    }
    {   // limpeza de restos
        const fs::path dir = setupInstall("leftovers");
        writeFile(dir / "a.dll.vytrix-old", "x"); writeFile(dir / "sub/b.dll.vytrix-new", "y");
        check(InstallTransaction::cleanLeftovers(dir) == 2, "restos removidos");
        check(fs::exists(dir / "VYTRIX.exe"), "ficheiros normais intactos");
    }
    {   // duas instalações seguidas (atualizar duas vezes)
        const fs::path dir = setupInstall("twice");
        for (int i = 0; i < 2; ++i) {
            InstallTransaction tx(dir);
            check(tx.stage(pkg) && tx.swap() && tx.verify(pkg), "instalação repetida");
            tx.commit();
        }
        check(readFile(dir / "Qt6Core.dll") == "qt-novo", "estado final correto");
    }
    fs::remove_all(root);

    std::printf("%d verificacoes, %d falhas\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
