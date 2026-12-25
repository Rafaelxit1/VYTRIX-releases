// Testes da classificação contextual de serviços e do ledger (lógica pura, sem Windows).
#include <cstdio>

#include "Service/ServiceClassifier.h"
#include "Service/ServiceLedger.h"

using namespace vytrix::service;

namespace {
int checks = 0, failures = 0;
void check(bool ok, const char *label)
{
    ++checks;
    if (!ok) { ++failures; std::printf("FALHOU: %s\n", label); }
}

ServiceFacts ms(const char *name, std::uint32_t start = kScStartAuto, std::uint32_t state = kScStateRunning)
{
    ServiceFacts f;
    f.name = name;
    f.displayName = name;
    f.microsoftBinary = true;
    f.type = kScTypeShareProcess;
    f.startType = start;
    f.state = state;
    return f;
}

std::u16string u16(const char *s) { std::u16string o; while (*s) o.push_back(static_cast<char16_t>(*s++)); return o; }
} // namespace

int main()
{
    const MachineContext desktop; // desktop sem hardware opcional
    MachineContext laptop = desktop;
    laptop.isPortable = true;

    // ---------- classificação ----------
    {
        auto c = classify(ms("DiagTrack"), desktop);
        check(c.category == Category::SafeToDisable && c.tier == Tier::Conservative, "DiagTrack: seguro e conservador");
        check(c.stopAllowed, "DiagTrack: pode parar-se agora");
        check(eligibleForMode(DisableMode::Conservative, c) && eligibleForMode(DisableMode::Comprehensive, c), "DiagTrack entra nos dois modos");
    }
    {
        auto c = classify(ms("MapsBroker"), desktop);
        check(c.category == Category::SafeToDisable && c.tier == Tier::Extended, "MapsBroker: seguro mas só abrangente");
        check(eligibleForMode(DisableMode::Comprehensive, c) && !eligibleForMode(DisableMode::Conservative, c), "modo conservador preserva os extended");
    }
    {
        check(classify(ms("RpcSs"), desktop).category == Category::Critical, "RPC é crítico");
        check(classify(ms("WinDefend"), desktop).category == Category::Critical, "Defender é crítico");
        check(classify(ms("wuauserv"), desktop).category == Category::Critical, "Windows Update é crítico");
        check(classify(ms("Audiosrv"), desktop).category == Category::Critical, "áudio é crítico");
        check(classify(ms("Dhcp"), desktop).category == Category::Critical, "DHCP é crítico");
        check(!eligibleForMode(DisableMode::Comprehensive, classify(ms("RpcSs"), desktop)), "crítico nunca elegível");
        check(classify(ms("WSearch"), desktop).category == Category::Optional, "Windows Search é opcional");
        check(classify(ms("SysMain"), desktop).category == Category::Optional, "SysMain é opcional (sem recomendação universal)");
        check(!eligibleForMode(DisableMode::Comprehensive, classify(ms("SysMain"), desktop)), "opcional não é elegível por defeito");
        check(classify(ms("XblAuthManager"), desktop).category == Category::Optional, "serviços Xbox são opcionais");
        check(classify(ms("WpnService"), desktop).category == Category::KeepEnabled, "notificações: manter ativo");
    }
    // Microsoft não é motivo para ficar de fora da análise: serviço desconhecido do Windows é Optional.
    {
        auto c = classify(ms("ServicoDoWindowsDesconhecido"), desktop);
        check(c.category == Category::Optional, "serviço Microsoft desconhecido é analisado e preservado como Optional");
        check(!eligibleForMode(DisableMode::Comprehensive, c), "desconhecido nunca elegível");
    }
    // Terceiros.
    {
        ServiceFacts f = ms("MeuServicoXPTO");
        f.microsoftBinary = false;
        auto c = classify(f, desktop);
        check(c.category == Category::KeepEnabled, "terceiros: manter ativo");
        check(!eligibleForMode(DisableMode::Comprehensive, c), "terceiros nunca elegíveis");
        f.name = "EasyAntiCheat";
        check(classify(f, desktop).category == Category::Critical, "anti-batota de terceiros é crítico");
        f.name = "DiagTrack";   // nome conhecido mas binário fora do Windows
        check(classify(f, desktop).category == Category::KeepEnabled, "nome conhecido com binário de terceiros fica protegido");
    }
    // Informação insuficiente.
    {
        ServiceFacts f = ms("DiagTrack");
        f.infoComplete = false;
        auto c = classify(f, desktop);
        check(c.category == Category::KeepEnabled && !eligibleForMode(DisableMode::Comprehensive, c), "sem informação suficiente: preservar");
        f = ms("DiagTrack");
        f.dependentsKnown = false;
        check(classify(f, desktop).category == Category::KeepEnabled, "dependentes por verificar: preservar");
        f = ms("MapsBroker");
        f.triggersKnown = false;
        check(classify(f, desktop).category == Category::Optional, "triggers por verificar: preservar");
    }
    // Dependências inversas.
    {
        ServiceFacts f = ms("DiagTrack");
        f.dependents.push_back({"OutroServico", kScStartAuto, kScStateRunning});
        auto c = classify(f, desktop);
        check(c.category == Category::KeepEnabled, "dependente ativo bloqueia");
        f.dependents[0].startType = kScStartDisabled;
        check(classify(f, desktop).category == Category::SafeToDisable, "dependente já desativado não bloqueia");
        f.dependents[0] = {"Critico", kScStartDemand, kScStateStopped};
        check(classify(f, desktop).category == Category::KeepEnabled, "dependente parado mas ativável bloqueia");
    }
    // Trigger: parado não é inútil.
    {
        ServiceFacts f = ms("PcaSvc", kScStartDemand, kScStateStopped);
        f.triggerCount = 2;
        auto c = classify(f, desktop);
        check(c.category == Category::Optional, "serviço parado com trigger e sem triggerOk fica Optional");
        ServiceFacts g = ms("MapsBroker", kScStartDemand, kScStateStopped);
        g.triggerCount = 1;
        check(classify(g, desktop).category == Category::SafeToDisable, "triggerOk explícito permite o candidato");
        ServiceFacts h = ms("DiagTrack", kScStartDemand, kScStateStopped);
        h.triggerCount = 3;
        check(classify(h, desktop).category == Category::Optional, "trigger inesperado num candidato sem triggerOk: preservar");
    }
    // Hardware presente.
    {
        MachineContext bt = desktop; bt.hasBluetoothRadio = true;
        check(classify(ms("BTAGService"), desktop).category == Category::SafeToDisable, "sem Bluetooth: seguro");
        check(classify(ms("BTAGService"), bt).category == Category::KeepEnabled, "com Bluetooth: manter");
        MachineContext cam = desktop; cam.hasImagingDevice = true;
        check(classify(ms("FrameServer"), cam).category == Category::KeepEnabled, "com câmara: manter");
        MachineContext sc = desktop; sc.hasSmartCardReader = true;
        check(classify(ms("SCardSvr"), sc).category == Category::KeepEnabled, "com leitor de cartões: manter");
        MachineContext modem = desktop; modem.hasModem = true;
        check(classify(ms("Fax"), modem).category == Category::KeepEnabled, "com modem: Fax mantém-se");
        check(classify(ms("Fax"), desktop).category == Category::SafeToDisable, "sem modem: Fax dispensável");
        MachineContext partial = desktop; partial.complete = false;
        check(classify(ms("BTAGService"), partial).category == Category::KeepEnabled, "sondagem de hardware incompleta: preservar");
        check(classify(ms("DiagTrack"), partial).category == Category::SafeToDisable, "sem gate de hardware, DiagTrack não depende da sondagem");
        check(classify(ms("lfsvc"), desktop).category == Category::SafeToDisable, "localização em desktop: dispensável");
        check(classify(ms("lfsvc"), laptop).category == Category::Optional, "localização em portátil: preservar");
        MachineContext dom = desktop; dom.isDomainJoined = true;
        check(classify(ms("TrkWks"), dom).category == Category::Optional, "domínio: preservar");
        MachineContext srv = desktop; srv.isServerSku = true;
        check(classify(ms("DiagTrack"), srv).category == Category::Optional, "Windows Server: preservar");
    }
    // Funcionalidade em uso.
    {
        MachineContext used = desktop;
        used.inUse.push_back("mapsbroker");
        check(classify(ms("MapsBroker"), used).category == Category::KeepEnabled, "mapas offline em uso: manter");
        check(classify(ms("MapsBroker"), desktop).category == Category::SafeToDisable, "sem mapas: dispensável");
    }
    // Já desativado antes.
    {
        auto c = classify(ms("DiagTrack", kScStartDisabled, kScStateStopped), desktop);
        check(c.alreadyDisabled, "já desativado é detetado");
        check(!eligibleForMode(DisableMode::Comprehensive, c) && !eligibleForMode(DisableMode::Conservative, c), "já desativado não é alterado");
    }
    // Tipos de arranque que não se repõem fielmente.
    {
        ServiceFacts f = ms("DiagTrack", kScStartBoot);
        check(classify(f, desktop).category == Category::KeepEnabled, "arranque BOOT: protegido");
        f.startType = kScStartSystem;
        check(classify(f, desktop).category == Category::KeepEnabled, "arranque SYSTEM: protegido");
    }
    // Drivers e serviços por utilizador.
    {
        ServiceFacts d = ms("QualquerDriver");
        d.type = kScTypeKernelDriver;
        check(classify(d, desktop).category == Category::Critical, "drivers nunca são geridos");
        ServiceFacts u = ms("BluetoothUserService_1a2b3");
        u.type = kScTypeUserInstance | kScTypeShareProcess;
        check(classify(u, desktop).category == Category::KeepEnabled, "serviços por utilizador não são alterados");
    }
    // Nomes sem distinção de maiúsculas.
    check(classify(ms("diagtrack"), desktop).category == Category::SafeToDisable, "nomes insensíveis a maiúsculas");

    // ---------- ledger ----------
    {
        ServiceLedger l;
        LedgerEntry e;
        e.name = u16("DiagTrack");
        e.startType = kScStartAuto;
        e.delayed = 1;
        e.wasRunning = 1;
        e.stoppedByVytrix = 1;
        e.changedAt = 123456789;
        e.operationId = 7;
        check(l.record(e) == ServiceLedger::RecordResult::Added, "ledger: primeira alteração regista");

        LedgerEntry modified = e;
        modified.startType = kScStartDisabled; // estado já modificado numa operação posterior
        modified.delayed = 0;
        modified.wasRunning = 0;
        modified.stoppedByVytrix = 0;
        check(l.record(modified) == ServiceLedger::RecordResult::AlreadyPresent, "ledger: não substitui o original");
        check(l.find(u16("DIAGTRACK"))->startType == kScStartAuto && l.find(u16("diagtrack"))->delayed == 1, "ledger: original preservado (tipo e arranque atrasado)");

        LedgerEntry manual;
        manual.name = u16("Fax");
        manual.startType = kScStartDemand;
        check(l.record(manual) == ServiceLedger::RecordResult::Added, "ledger: segundo serviço");

        // reinício do computador = o ficheiro é lido de novo
        const auto bytes = l.serialize();
        ServiceLedger after;
        check(ServiceLedger::parse(bytes.data(), bytes.size(), after), "ledger: lê depois de reiniciar");
        check(after.size() == 2, "ledger: mantém as 2 entradas");
        const LedgerEntry *back = after.find(u16("DiagTrack"));
        check(back && back->startType == kScStartAuto && back->delayed == 1 && back->wasRunning == 1 &&
              back->stoppedByVytrix == 1 && back->changedAt == 123456789 && back->operationId == 7, "ledger: campos idênticos depois de reiniciar");
        check(after.find(u16("Fax"))->startType == kScStartDemand, "ledger: Manual exato");

        // falha na reposição: a entrada permanece (remove só é chamado depois de verificado)
        ServiceLedger retry = after;
        check(retry.find(u16("Fax")) != nullptr, "ledger: entrada preservada enquanto a reposição não for verificada");
        check(retry.remove(u16("Fax")) && retry.find(u16("Fax")) == nullptr && retry.size() == 1, "ledger: remove só a entrada pedida");
        check(!retry.remove(u16("NaoExiste")), "ledger: remover inexistente é inofensivo");
    }
    {
        // Serviço que já estava Disabled: não é registado pelo fluxo (e se for migrado, repõe Disabled).
        ServiceLedger l;
        LedgerEntry e;
        e.name = u16("RetailDemo");
        e.startType = kScStartDisabled;
        check(l.record(e) == ServiceLedger::RecordResult::Added, "ledger aceita Disabled original (reposição devolve Disabled, não ativa)");
        const auto bytes = l.serialize();
        ServiceLedger back;
        check(ServiceLedger::parse(bytes.data(), bytes.size(), back) && back.find(u16("RetailDemo"))->startType == kScStartDisabled, "Disabled original sobrevive");
    }
    {
        // Validação de entradas inválidas.
        ServiceLedger l;
        LedgerEntry bad;
        bad.name = u16("");
        check(l.record(bad) == ServiceLedger::RecordResult::Invalid, "ledger: nome vazio recusado");
        bad.name = u16("A\\B");
        check(l.record(bad) == ServiceLedger::RecordResult::Invalid, "ledger: nome com separador recusado");
        bad.name = u16("Ok");
        bad.startType = 9;
        check(l.record(bad) == ServiceLedger::RecordResult::Invalid, "ledger: tipo de arranque desconhecido recusado (nunca convertido)");
        bad.startType = kScStartDemand;
        bad.delayed = 1;
        check(l.record(bad) == ServiceLedger::RecordResult::Invalid, "ledger: arranque atrasado só com Automático");
        bad.delayed = 0;
        bad.stoppedByVytrix = 1;
        bad.wasRunning = 0;
        check(l.record(bad) == ServiceLedger::RecordResult::Invalid, "ledger: 'parado pelo VYTRIX' exige que estivesse a correr");
        LedgerEntry boot;
        boot.name = u16("ServicoBoot");
        boot.startType = kScStartBoot;
        check(l.record(boot) == ServiceLedger::RecordResult::Added, "ledger preserva BOOT exato (não converte)");
        LedgerEntry longName;
        longName.name = std::u16string(257, u'a');
        check(l.record(longName) == ServiceLedger::RecordResult::Invalid, "ledger: nome > 256 recusado");
    }
    {
        // Corrupção: o ficheiro inteiro é rejeitado.
        ServiceLedger l;
        LedgerEntry e; e.name = u16("DiagTrack"); e.startType = kScStartAuto;
        l.record(e);
        auto bytes = l.serialize();
        ServiceLedger out;
        auto flipped = bytes; flipped[bytes.size() - 1] ^= 0x40;
        check(!ServiceLedger::parse(flipped.data(), flipped.size(), out), "ledger corrompido rejeitado (checksum)");
        auto truncated = bytes; truncated.pop_back();
        check(!ServiceLedger::parse(truncated.data(), truncated.size(), out), "ledger truncado rejeitado");
        auto wrongMagic = bytes; wrongMagic[0] ^= 1;
        check(!ServiceLedger::parse(wrongMagic.data(), wrongMagic.size(), out), "magic errado rejeitado");
        auto wrongVersion = bytes; wrongVersion[4] = 99;
        check(!ServiceLedger::parse(wrongVersion.data(), wrongVersion.size(), out), "versão desconhecida rejeitada");
        check(!ServiceLedger::parse(nullptr, 0, out), "vazio rejeitado");
        check(out.empty(), "falha de leitura deixa o ledger vazio, nunca parcial");
    }
    {
        // Migração do formato V2 (7 serviços fixos) → ledger dinâmico.
        ServiceLedger l;
        const char *names[] = {"DiagTrack", "dmwappushservice", "MapsBroker", "Fax", "RetailDemo", "SysMain", "WSearch"};
        for (int i : {0, 5}) {
            LedgerEntry e;
            e.name = u16(names[i]);
            e.startType = i == 0 ? kScStartAuto : kScStartDemand;
            e.delayed = i == 0 ? 1 : 0;
            e.source = static_cast<std::uint32_t>(LedgerSource::MigratedFromV2);
            check(l.record(e) == ServiceLedger::RecordResult::Added, "migração: entrada V2 copiada");
        }
        // segunda execução da migração (por exemplo após falha ao limpar a origem) é inofensiva
        LedgerEntry again; again.name = u16("DiagTrack"); again.startType = kScStartAuto; again.delayed = 1;
        check(l.record(again) == ServiceLedger::RecordResult::AlreadyPresent, "migração repetida não duplica");
        check(l.find(u16("DiagTrack"))->source == 1, "origem da migração fica registada");
    }
    {
        // Muitas entradas: limite respeitado.
        ServiceLedger l;
        std::size_t added = 0;
        for (std::size_t i = 0; i < kLedgerMaxEntries + 5; ++i) {
            LedgerEntry e; e.name = u16(("S" + std::to_string(i)).c_str());
            if (l.record(e) == ServiceLedger::RecordResult::Added) ++added;
        }
        check(added == kLedgerMaxEntries, "ledger: limite de entradas");
        const auto bytes = l.serialize();
        ServiceLedger back;
        check(ServiceLedger::parse(bytes.data(), bytes.size(), back) && back.size() == kLedgerMaxEntries, "ledger cheio lê-se de volta");
    }

    std::printf("%d verificacoes, %d falhas\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
