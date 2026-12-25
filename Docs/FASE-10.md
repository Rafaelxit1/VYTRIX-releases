# Fase 10 — VYTRIX Service, pipe, Watchdog e Recovery

## Estado desta entrega

A fundação da Fase 10 está incluída no código e preparada para validação no Windows 10/11. Inclui os executáveis `VytrixService.exe` e `VytrixRecovery.exe`, instalação do serviço como `LocalSystem`, IPC local através de Named Pipe, ledger protegido, Watchdog de arranque e restauro autónomo das alterações que este serviço gere.

**A fase ainda não está aceite como concluída:** a compilação nativa MSVC/Qt, a instalação real do serviço, os testes do Task Scheduler/SCM e a simulação de falhas de arranque numa VM Windows são obrigatórios. Não foram executados neste ambiente.

## Arquitectura

- **VYTRIX.exe:** interface e cliente IPC. Pede a instalação/desinstalação do serviço através de UAC explícito; depois de instalado, as acções autorizadas no catálogo são executadas pelo serviço, sem UAC por cada toggle.
- **VytrixService.exe:** serviço Windows automático sob a conta `LocalSystem`. O binário é instalado na pasta VYTRIX dentro de Program Files, obtida pela Known Folder API, com ACL protegida. A aplicação não envia comandos, scripts, nomes de serviço, caminhos ou argumentos arbitrários.
- **Named Pipe:** `\\.\pipe\VYTRIX.Service.v2` (a partir da entrega Fase 11; a entrega original Fase 10 utilizava v1), local e com `PIPE_REJECT_REMOTE_CLIENTS`. Usa mensagens binárias de tamanho fixo, versão/magic, IDs fechados e validação no cliente e no servidor. A DACL permite acesso local de leitura/escrita a utilizadores interactivos; o servidor confirma o PID/sessão e impersona o cliente para verificar o SID interactivo. As operações continuam limitadas à allowlist compilada.
- **I/O do pipe:** operações overlapped com timeout e cancelamento no pedido de paragem. O cliente confirma a leitura da resposta; o serviço não usa `FlushFileBuffers` bloqueante.
- **Ledger protegido:** `VYTRIXService\service-state.bin` dentro de ProgramData, obtida pela Known Folder API em vez de uma variável de ambiente. As chamadas a `SHGetKnownFolderPath` inicializam COM na thread que executa a consulta e libertam a memória devolvida pela API. O directório é validado contra reparse points, fica com owner `SYSTEM` e DACL apenas para `SYSTEM`/Administradores; o ficheiro é escrito atomicamente através de temporário, `FlushFileBuffers` e substituição write-through. Estado inválido bloqueia as operações privilegiadas.
- **VytrixRecovery.exe:** aceita apenas `--recover` e só prossegue quando o token do processo pertence a `LocalSystem`. Lê o ledger protegido, restaura os snapshots permitidos, verifica o estado e conserva snapshots quando uma operação falha.

## Operações privilegiadas incluídas nesta fase

O serviço gere apenas o catálogo controlado já existente nas Fases 05/09:

- Arranque dos serviços `DiagTrack`, `dmwappushservice`, `MapsBroker`, `Fax` e `RetailDemo` para Manual/Desativado, conforme a política; `SysMain` e `WSearch` não podem ser desactivados pelo serviço.
- Activar/desactivar apenas as quatro tarefas conhecidas de Application Experience/CEIP definidas em `ServicePolicy.h`.
- Restaurar individualmente um serviço/tarefa ou todas as alterações guardadas no ledger.
- Criar manualmente um ponto de restauro do Windows através de `SRSetRestorePointW`, quando a Protecção do Sistema estiver disponível e permitir a operação.
- Consultar estado, número de snapshots e estado do Watchdog.

Cada alteração guarda o estado original no ledger antes de escrever. A operação é verificada através de nova leitura; em caso de falha tenta rollback. Se a reposição não puder ser confirmada, o snapshot não é apagado. Snapshots locais de versões anteriores à Fase 10 também são verificados depois de um `RestoreAll`; se não estiverem no ledger SYSTEM, permanecem guardados e só são aplicados directamente quando a aplicação está elevada.

## Watchdog e recuperação

O serviço calcula uma identidade aproximada do arranque do Windows a partir da hora UTC e do uptime. Como essas leituras não são atómicas, o Watchdog aceita uma diferença de até cinco segundos como a mesma identidade de arranque, evitando contar um restart do serviço como um novo boot. Um arranque fica pendente até ocorrer um sinal de saúde. O serviço marca-o como saudável quando recebe `WTS_SESSION_LOGON`; a aplicação também envia uma confirmação após iniciar a interface. Uma paragem explícita do serviço ou um encerramento ordenado do Windows limpa o estado pendente.

Se forem registados **dois ciclos de arranque consecutivos sem confirmação de saúde**, a recuperação é accionada no arranque seguinte do serviço. O serviço tenta primeiro lançar `VytrixRecovery.exe --recover` como processo filho `LocalSystem`; se o executável Recovery falhar, tenta o restauro através do motor interno do próprio serviço. Os snapshots não restaurados continuam no ledger.

Esta política detecta arranques sem logon/heartbeat, não diagnostica todas as causas possíveis de um ecrã azul nem substitui o Windows Recovery Environment. O teste de duas falhas tem de ser feito numa VM com snapshot, nunca simulando cortes de energia no PC principal.

## Instalação e remoção

- O botão **Instalar serviço** pede UAC uma vez, copia/protege os binários em `%ProgramFiles%\VYTRIX`, regista o serviço automático `VYTRIXService` como `LocalSystem`, aplica ACL de serviço restritiva e inicia-o.
- Se a aplicação já estiver nessa mesma pasta, a instalação não tenta copiar um executável sobre si próprio; actualiza as ACLs e a configuração do serviço.
- O botão **Remover serviço** pede UAC, inicia o serviço se necessário, pede ao próprio serviço `LocalSystem` que restaure todos os snapshots e só depois pára/elimina o serviço. Uma falha de restauro impede a remoção. Os binários são conservados quando a aplicação também está na pasta de instalação, para permitir reinstalar o serviço.
- `build.bat` coloca `VytrixService.exe` e `VytrixRecovery.exe` ao lado de `VYTRIX.exe` em `Dist\VYTRIX` e inclui os runtimes MSVC usados pelos três executáveis.

## Limites explícitos

- O ledger Recovery desta fase cobre **serviços e tarefas** que o serviço gere. A Fase 11 acrescenta IFEO/PerfOptions por jogo ao ledger SYSTEM e ao `RestoreAll`/Recovery. O Recovery ainda não restaura todo o catálogo de tweaks de registo, planos de energia, DNS/TCP, nem perfis de drivers; essas integrações permanecem fora deste âmbito.
- O ponto de restauro é pedido manualmente na página Sistema; não é criado automaticamente antes de cada toggle. A sua criação depende das definições e disponibilidade da Protecção do Sistema do Windows.
- Snapshots locais anteriores à instalação do serviço podem exigir uma execução administrativa única para completar a migração/restauro; nunca são apagados só porque o ledger SYSTEM ficou vazio.
- A assinatura Authenticode dos binários pertence à Fase 14. A instalação continua protegida por UAC e ACLs de destino, mas esta versão não valida uma assinatura de editor.
- A identidade do arranque baseada em relógio UTC menos uptime é uma aproximação; alterações extraordinárias ao relógio do sistema podem afectar a identificação. A aceitação do Watchdog exige simulações em VM.
- O serviço está limitado ao catálogo actual. Não existe execução de CMD, PowerShell, scripts, caminhos fornecidos pelo utilizador, DLL injection, hooks ou drivers próprios.

## Testes executados nesta entrega

As suites C++ portáveis foram compiladas directamente e executadas neste ambiente:

- Motor de optimizações: 58 verificações — 0 falhas.
- Política de sistema: 14 verificações — 0 falhas.
- Política de rede: 16 verificações — 0 falhas.
- Smart Scan: 15 verificações — 0 falhas.
- Benchmark: 17 verificações — 0 falhas.
- Game Agent: 24 verificações — 0 falhas.
- Protocolo/Watchdog do serviço: 20 verificações — 0 falhas.

**Total: 164 verificações C++ portáveis, sem falhas.**

Estes testes validam sobretudo políticas e regras portáveis; não substituem a compilação Windows nem os testes de integração das APIs do serviço.

## Critérios de aceitação no Windows

1. `build.bat` compila `VYTRIX.exe`, `VytrixService.exe`, `VytrixRecovery.exe` e executa todas as suites CTest.
2. A instalação pede UAC uma vez e `services.msc` mostra `VYTRIXService` como Automático/LocalSystem.
3. A aplicação normal comunica pelo pipe e consulta o serviço sem permissões administrativas.
4. Cada serviço/tarefa autorizado pode ser alterado, relido e restaurado; IDs e acções fora da allowlist são recusados.
5. O teste de reinício/paragem do serviço não bloqueia o SCM nem deixa o pipe preso.
6. A remoção do serviço restaura primeiro todos os snapshots; um restauro falhado impede a remoção.
7. Em VM, duas inicializações consecutivas sem sinal de saúde deixam o Recovery pendente; no arranque seguinte, Recovery repõe os snapshots e o histórico confirma o restauro.
8. Confirmar também um encerramento normal, para garantir que não é contado como falha de arranque.


## Compatibilidade do protocolo após a Fase 11

A Fase 11 elevou o protocolo para versão 2 e mudou o pipe para `\\.\pipe\VYTRIX.Service.v2`. Isto impede que o cliente novo envie acções Expert a um serviço v1. O serviço instalado pela Fase 10 deve ser actualizado a partir da página Sistema através de **Reparar / iniciar serviço**. O ledger `service-state.bin` v1 é reconhecido e migrado para o formato v2; os snapshots de serviços/tarefas, o contador do Watchdog e a identidade aproximada do boot são preservados. A migração só grava o novo formato depois de validar integralmente os campos antigos.
