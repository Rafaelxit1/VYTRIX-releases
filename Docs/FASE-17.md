# VYTRIX — Fase 17 (auditoria da Fase 16)

## Estado honesto da validação
- **Não foi compilado com MSVC nem executado no Windows.** Verificado aqui: sintaxe com mingw-w64 (ServiceInspector, ServiceEngine, VytrixService, VytrixRecovery), sintaxe Qt (Linux) de ServiceOptimizer/SystemOperations, compilação de todos os QML (48 ficheiros, 0 erros) e testes unitários puros.
- `MemoryManager.cpp` (ramo Windows) só foi revisto à mão — **validar no primeiro build**.
- Não testado com o SCM real: falhas parciais, timeouts, estado a mudar a meio, falta de privilégios, persistência após reboot.

## Serviços do Windows (dentro de Sistema)
- Descoberta dinâmica via SCM (sem catálogo fixo). Classificação: Crítico / Manter ativo / Opcional / Seguro desativar. Dúvida nunca autoriza desativar.
- Três ações: Desativar todos os desnecessários (abrangente), Desativar selecionados (conservador), Reverter tudo (só o que o VYTRIX alterou).
- Serviço privilegiado: protocolo **v3** (`\\.\pipe\VYTRIX.Service.v3`), nome do serviço no pedido, revalidação e reclassificação no servidor, snapshot gravado ANTES da alteração, nunca sobrescreve o original, rollback se falhar.
- Ledger `service-ledger.bin` (versionado, checksum). Snapshots V2 antigos migram automaticamente (só limpam o legado após verificar o novo ledger).
- Reverter restaura o tipo de arranque exato (incl. Delayed Auto Start); nunca ativa o que estava Desativado; entrada mantida se falhar; relatório por serviço.
- **Requer reinstalar/reparar o serviço VYTRIX** (protocolo mudou).

## Processos (RAM)
- Identidade por PID + data de criação + caminho completo; grupos por nome+caminho; só `WM_CLOSE` (sem TerminateProcess); info de serviços, autostart, editor, CPU/RAM, svchost legítimo vs suspeito. "Dispensável" nunca vem só do consumo.

## Resíduos
- Rota de jogo: mantida (decisão do utilizador). Benchmark de DNS: mantido (faz parte da escolha de DNS).
- PerfOptions/GamePerf: **aplicar foi desativado** no protocolo (validate recusa); mantém-se só o restauro para reverter alterações antigas. "Expert" nos tweaks é nível de risco, mantido.

## Testes
service_protocol 44/0 · service_classifier 84/0 · system_policy 4/0 · expert_policy 10/0.

## Checklist manual no Windows
1. Build limpo e reparar/instalar o serviço. 2. Analisar → comparar com `services.msc`. 3. Desativar selecionados → reverter → conferir tipo de arranque. 4. Reiniciar entre desativar e reverter. 5. Executar sem admin/serviço parado. 6. Dois processos com o mesmo nome em pastas diferentes. 7. svchost com serviços. 8. PID reutilizado (fechar app já terminada).
