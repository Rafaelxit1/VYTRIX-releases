// Testes do motor de tweaks com um registo falso (corre em qualquer sistema).
#include <cstdio>
#include <map>
#include <set>

#include "TweakEngine.h"

using namespace vx;

static int g_fail = 0, g_run = 0;
#define CHECK(c) do { ++g_run; if (!(c)) { ++g_fail; std::printf("  FALHOU linha %d: %s\n", __LINE__, #c); } } while (0)

struct FakeReg : IRegistry {
    std::map<std::string, RegValue> data;
    std::set<std::string> failWrite;    // escrever dá erro
    std::set<std::string> ignoreWrite;  // escreve "com sucesso" mas não guarda (o Windows ignora)
    static std::string k(const RegKey &key) { return (key.hive == Hive::HKCU ? "U|" : key.hive == Hive::NvDrs ? "N|" : "L|") + key.path + "|" + key.name; }
    bool read(const RegKey &key, std::optional<RegValue> &out, std::string &) override {
        auto it = data.find(k(key));
        out = it == data.end() ? std::nullopt : std::optional<RegValue>(it->second);
        return true;
    }
    bool write(const RegKey &key, const RegValue &v, std::string &err) override {
        if (failWrite.count(key.name)) { err = "acesso negado"; return false; }
        if (ignoreWrite.count(key.name)) return true;
        data[k(key)] = v; return true;
    }
    bool remove(const RegKey &key, std::string &) override { data.erase(k(key)); return true; }
};

struct MemStore : IStateStore {
    std::map<std::string, Snapshot> snaps;
    std::vector<HistoryEntry> hist;
    bool failErase = false;
    bool saveSnapshot(const Snapshot &s, std::string &) override { snaps[s.tweakId] = s; return true; }
    bool loadSnapshot(const std::string &id, Snapshot &out) override {
        auto it = snaps.find(id); if (it == snaps.end()) return false; out = it->second; return true; }
    bool eraseSnapshot(const std::string &id, std::string &err) override {
        if (failErase) { err = "disco cheio"; return false; } snaps.erase(id); return true; }
    std::vector<std::string> snapshotIds() override { std::vector<std::string> v; for (auto &p : snaps) v.push_back(p.first); return v; }
    void appendHistory(const HistoryEntry &h) override { hist.push_back(h); }
    std::vector<HistoryEntry> history(size_t) override { return hist; }
};

static RegKey K(const char *name, Hive h = Hive::HKCU) { return {h, "Software\\T", name}; }

static TweakDef twoOps()
{
    TweakDef d; d.id = "t.two"; d.title = "dois"; d.reboot = true;
    d.ops = {{K("A"), RegValue::dword(0)}, {K("B", Hive::HKLM), RegValue::str("High")}};
    return d;
}

static void test_apply_revert_restores_original()
{
    std::puts("apply/revert repõe o original");
    FakeReg r; MemStore s; TweakEngine e(r, s);
    e.setCatalog({twoOps()});
    r.data[FakeReg::k(K("A"))] = RegValue::dword(1);  // A existia, B não
    CHECK(e.state("t.two") == TweakState::Inactive);
    Result a = e.apply("t.two");
    CHECK(a.ok); CHECK(a.needsReboot);
    CHECK(r.data[FakeReg::k(K("A"))] == RegValue::dword(0));
    CHECK(r.data[FakeReg::k(K("B", Hive::HKLM))] == RegValue::str("High"));
    CHECK(e.state("t.two") == TweakState::Active);
    Result v = e.revert("t.two");
    CHECK(v.ok);
    CHECK(r.data[FakeReg::k(K("A"))] == RegValue::dword(1));
    CHECK(r.data.count(FakeReg::k(K("B", Hive::HKLM))) == 0);  // não existia -> apagado
    CHECK(e.state("t.two") == TweakState::Inactive);
    CHECK(s.snaps.empty());
}

static void test_write_failure_rolls_back()
{
    std::puts("falha a meio desfaz tudo");
    FakeReg r; MemStore s; TweakEngine e(r, s);
    e.setCatalog({twoOps()});
    r.data[FakeReg::k(K("A"))] = RegValue::dword(7);
    r.failWrite.insert("B");
    Result a = e.apply("t.two");
    CHECK(!a.ok); CHECK(!a.error.empty());
    CHECK(r.data[FakeReg::k(K("A"))] == RegValue::dword(7));
    CHECK(r.data.count(FakeReg::k(K("B", Hive::HKLM))) == 0);
    CHECK(s.snaps.empty());
    CHECK(e.state("t.two") == TweakState::Inactive);
}

static void test_verification_failure()
{
    std::puts("o Windows ignora a escrita -> verificação falha -> desfaz");
    FakeReg r; MemStore s; TweakEngine e(r, s);
    e.setCatalog({twoOps()});
    r.ignoreWrite.insert("B");
    Result a = e.apply("t.two");
    CHECK(!a.ok);
    CHECK(r.data.count(FakeReg::k(K("A"))) == 0);  // A foi escrito e depois desfeito
    CHECK(s.snaps.empty());
}

static void test_drift()
{
    std::puts("drift: deteta, corrige, e reverte para o ORIGINAL");
    FakeReg r; MemStore s; TweakEngine e(r, s);
    e.setCatalog({twoOps()});
    r.data[FakeReg::k(K("A"))] = RegValue::dword(5);
    CHECK(e.apply("t.two").ok);
    r.data[FakeReg::k(K("A"))] = RegValue::dword(9);  // algo mudou
    CHECK(e.state("t.two") == TweakState::Drifted);
    CHECK(e.apply("t.two").ok);                        // reaplicar
    CHECK(e.state("t.two") == TweakState::Active);
    CHECK(e.revert("t.two").ok);
    CHECK(r.data[FakeReg::k(K("A"))] == RegValue::dword(5));  // o original, não o 9
}

static void test_idempotent_apply_keeps_original()
{
    std::puts("aplicar duas vezes não sobrescreve o snapshot");
    FakeReg r; MemStore s; TweakEngine e(r, s);
    e.setCatalog({twoOps()});
    r.data[FakeReg::k(K("A"))] = RegValue::dword(3);
    CHECK(e.apply("t.two").ok);
    CHECK(e.apply("t.two").ok);
    CHECK(e.revert("t.two").ok);
    CHECK(r.data[FakeReg::k(K("A"))] == RegValue::dword(3));
}

static void test_type_change()
{
    std::puts("restaura o TIPO original (string -> dword -> string)");
    FakeReg r; MemStore s; TweakEngine e(r, s);
    TweakDef d; d.id = "t.type"; d.ops = {{K("X"), RegValue::dword(1)}};
    e.setCatalog({d});
    r.data[FakeReg::k(K("X"))] = RegValue::str("0");
    CHECK(e.apply("t.type").ok);
    CHECK(r.data[FakeReg::k(K("X"))].type == RegType::Dword);
    CHECK(e.revert("t.type").ok);
    CHECK(r.data[FakeReg::k(K("X"))] == RegValue::str("0"));
}

static void test_revert_failure_keeps_snapshot()
{
    std::puts("revert falhado mantém o snapshot");
    FakeReg r; MemStore s; TweakEngine e(r, s);
    e.setCatalog({twoOps()});
    r.data[FakeReg::k(K("A"))] = RegValue::dword(1);
    CHECK(e.apply("t.two").ok);
    r.failWrite.insert("A");
    Result v = e.revert("t.two");
    CHECK(!v.ok);
    CHECK(s.snaps.count("t.two") == 1);
    r.failWrite.clear();
    CHECK(e.revert("t.two").ok);  // segunda tentativa funciona
    CHECK(r.data[FakeReg::k(K("A"))] == RegValue::dword(1));
}

static void test_revert_all()
{
    std::puts("revertAll repõe tudo, mesmo ids fora do catálogo");
    FakeReg r; MemStore s; TweakEngine e(r, s);
    TweakDef a; a.id = "a"; a.ops = {{K("P"), RegValue::dword(1)}};
    TweakDef b; b.id = "b"; b.ops = {{K("Q"), RegValue::qword(5)}};
    e.setCatalog({a, b});
    CHECK(e.apply("a").ok); CHECK(e.apply("b").ok);
    e.setCatalog({a});  // "b" desapareceu do catálogo
    RevertAllResult ra = e.revertAll();
    CHECK(ra.restored == 2); CHECK(ra.failed == 0);
    CHECK(r.data.empty());
}

static void test_applies_and_admin()
{
    std::puts("filtro por hardware e admin");
    TweakDef nv; nv.id = "nv"; nv.needs.gpu = "nvidia";
    nv.ops = {{{Hive::NvDrs, "base", "1057EB71"}, RegValue::dword(1)}};
    CHECK(nv.needsAdmin());
    HwProfile hw; std::string why;
    CHECK(!applies(nv, hw, &why)); CHECK(!why.empty());
    hw.nvidia = true; CHECK(applies(nv, hw));
    TweakDef lap; lap.needs.laptop = "no"; hw.laptop = true;
    CHECK(!applies(lap, hw));
    TweakDef old; old.needs.minBuild = 22000; hw.build = 19045;
    CHECK(!applies(old, hw)); hw.build = 0; CHECK(applies(old, hw));  // build desconhecida: não esconde
    TweakDef user; user.ops = {{K("Z"), RegValue::dword(1)}};
    CHECK(!user.needsAdmin());
}

static void test_nvdrs_roundtrip()
{
    std::puts("hive NvDrs usa o mesmo motor (snapshot/revert)");
    FakeReg r; MemStore s; TweakEngine e(r, s);
    TweakDef d; d.id = "nv.p"; d.ops = {{{Hive::NvDrs, "base", "1057EB71"}, RegValue::dword(1)}};
    e.setCatalog({d});
    CHECK(e.apply("nv.p").ok);
    CHECK(e.state("nv.p") == TweakState::Active);
    CHECK(e.revert("nv.p").ok);
    CHECK(r.data.empty());
}

static void test_unknown_and_empty()
{
    std::puts("ids desconhecidos / revert sem apply");
    FakeReg r; MemStore s; TweakEngine e(r, s);
    CHECK(!e.apply("nao.existe").ok);
    CHECK(e.revert("nao.existe").ok);
}

int main()
{
    test_apply_revert_restores_original();
    test_write_failure_rolls_back();
    test_verification_failure();
    test_drift();
    test_idempotent_apply_keeps_original();
    test_type_change();
    test_revert_failure_keeps_snapshot();
    test_revert_all();
    test_applies_and_admin();
    test_nvdrs_roundtrip();
    test_unknown_and_empty();
    std::printf("\n%d verificações, %d falhas\n", g_run, g_fail);
    return g_fail ? 1 : 0;
}
