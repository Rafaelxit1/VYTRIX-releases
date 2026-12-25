#include <algorithm>
#include <cstdio>
#include <iterator>
#include "Service/ServiceProtocol.h"
#include "Service/ServicePolicy.h"
#include "Service/WatchdogPolicy.h"

using namespace vytrix::service;

int main()
{
    int checks = 0;
    int failures = 0;
    const auto check = [&](bool ok, const char *label) {
        ++checks;
        if (!ok) { ++failures; std::printf("FALHOU: %s\n", label); }
    };
    Request r{};
    r.action = static_cast<std::uint32_t>(Action::Ping);
    check(validate(r), "ping valido");
    const auto setName = [](Request &req, const char16_t *name) {
        std::fill(std::begin(req.serviceName), std::end(req.serviceName), u'\0');
        for (std::size_t i = 0; name[i] != u'\0'; ++i) req.serviceName[i] = name[i];
    };
    r = {};
    r.action = static_cast<std::uint32_t>(Action::DisableService);
    r.value = kModeComprehensive;
    setName(r, u"DiagTrack");
    check(validate(r), "desativar servico por nome (abrangente)");
    r.value = kModeConservative;
    check(validate(r), "desativar servico por nome (conservador)");
    r.value = 7;
    check(!validate(r), "modo desconhecido recusado");
    r.value = kModeComprehensive;
    setName(r, u"");
    check(!validate(r), "nome vazio recusado");
    setName(r, u"..\\evil");
    check(!validate(r), "nome com separador recusado");
    setName(r, u"A/B");
    check(!validate(r), "nome com barra recusado");
    setName(r, u"Servico\x01");
    check(!validate(r), "nome com caracter de controlo recusado");
    setName(r, u"DiagTrack");
    r.serviceName[kMaxServiceName] = u'X';
    check(!validate(r), "nome sem terminador recusado");
    setName(r, u"DiagTrack");
    r.serviceName[100] = u'Z';
    check(!validate(r), "lixo depois do terminador recusado");
    setName(r, u"DiagTrack");
    r.resourceId = 3;
    check(!validate(r), "resourceId inesperado recusado");
    r = {};
    r.action = static_cast<std::uint32_t>(Action::RestoreServiceByName);
    setName(r, u"Fax");
    check(validate(r), "restaurar servico por nome");
    r.value = 1;
    check(!validate(r), "restaurar com valor recusado");
    r = {};
    r.action = static_cast<std::uint32_t>(Action::RestoreAllServices);
    check(validate(r), "restaurar todos os servicos sem parametros");
    setName(r, u"Fax");
    check(!validate(r), "restaurar todos os servicos com nome recusado");
    r = {};
    r.action = static_cast<std::uint32_t>(Action::Ping);
    setName(r, u"Fax");
    check(!validate(r), "acao sem nome nao aceita payload de nome");
    r = {};
    r.action = static_cast<std::uint32_t>(Action::ListLedgerEntry);
    r.resourceId = 5;
    check(validate(r), "listar entrada do ledger");
    r.resourceId = kMaxLedgerListIndex;
    check(!validate(r), "indice do ledger fora do limite");
    r = {};
    r.action = 10; // antiga SetServiceStartup (IDs fixos)
    check(!validate(r), "acao antiga de IDs fixos ja nao existe");
    r.action = 11;
    check(!validate(r), "antiga RestoreService ja nao existe");
    check(kLegacyServiceNames.size() == 7, "tabela legada so serve a migracao");
    check(sizeof(Request) == 32 + (kMaxServiceName + 1) * 2, "tamanho do pedido v3");
    check(kProtocolVersion == 3, "protocolo v3");
    r.action = static_cast<std::uint32_t>(Action::SetTaskEnabled);
    r.resourceId = static_cast<std::uint32_t>(TaskId::CeipConsolidator);
    r.value = 0;
    check(validate(r), "alterar tarefa permitida");
    r.resourceId = 99;
    check(!validate(r), "bloqueia tarefa fora da allowlist");
    r.action = static_cast<std::uint32_t>(Action::RestoreAll);
    r.resourceId = 0;
    r.value = 0;
    check(validate(r), "restauro total sem parametros");
    r.flags = 1;
    check(!validate(r), "rejeita flags desconhecidas");
    r = {};
    r.action = 0xDEADBEEF;
    check(!validate(r), "rejeita acao desconhecida");
    check(kTasks.size() == 4, "catalogo de tarefas fechado");
    check(kGamePerfTargets.size() == kGamePerfTargetCount, "catalogo Expert fechado");

    r = {};
    r.action = static_cast<std::uint32_t>(Action::SetGamePerfPriority);
    r.resourceId = static_cast<std::uint32_t>(GamePerfTargetId::Fortnite);
    r.value = kIfeoAboveNormalValue;
    check(!validate(r), "aplicar PerfOptions foi retirado (so restauro)");
    r.value = 4;
    check(!validate(r), "prioridade tempo real recusada");
    r.resourceId = 99;
    r.value = kIfeoAboveNormalValue;
    check(!validate(r), "executavel fora da allowlist Expert recusado");
    r = {};
    r.action = static_cast<std::uint32_t>(Action::RestoreGamePerfPriority);
    r.resourceId = static_cast<std::uint32_t>(GamePerfTargetId::Fortnite);
    check(validate(r), "restauro Expert validado");
    r.resourceId = 99;
    check(!validate(r), "restauro fora da allowlist recusado");

    WatchdogState watchdog{};
    check(!beginBoot(watchdog, 100), "primeiro arranque nao aciona recovery");
    check(watchdog.pendingBoot == 1 && watchdog.failedBoots == 0, "primeiro arranque fica pendente");
    check(!beginBoot(watchdog, 100), "reinicio do servico no mesmo boot nao conta como falha");
    check(!beginBoot(watchdog, 100 + 4'000'000), "pequeno desvio de amostragem mantem o mesmo boot");
    check(!beginBoot(watchdog, 100 + 60'000'000), "novo boot dentro de margem superior conta como arranque novo");
    check(watchdog.failedBoots == 1, "um boot sem logon conta uma falha");
    check(beginBoot(watchdog, 120'000'100) && watchdog.failedBoots == 2, "dois boots sem logon acionam recovery no seguinte");
    markHealthy(watchdog);
    check(watchdog.pendingBoot == 0 && watchdog.failedBoots == 0, "logon saudavel limpa contadores");
    check(!beginBoot(watchdog, 400), "boot seguinte depois de saude nao aciona recovery");
    std::printf("%d verificacoes, %d falhas\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
