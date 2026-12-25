# VYTRIX — Fase 05

## Âmbito

**Backends Serviços + Energia + Tarefas Agendadas e plano de energia «VYTRIX Jogo».**

Esta fase não inclui DNS, TCP, adaptadores de rede, Smart Scan, Benchmark, deteção de jogos ou serviço SYSTEM. Esses elementos pertencem a fases posteriores do `PLANO-V2.md`.

## Implementação incluída

### 1. Gestor de Serviços

- Utiliza o Service Control Manager do Windows (`OpenSCManager`, `OpenService`, `QueryServiceConfig`, `QueryServiceStatusEx`, `ChangeServiceConfig` e `ChangeServiceConfig2`).
- Mostra estado, tipo de arranque e presença dos serviços catalogados.
- O catálogo é fechado em `Core/System/SystemPolicy.h`; nomes fornecidos pela interface não são passados livremente ao SCM.
- Permite configurar Manual nos serviços opcionais autorizados e Desativado apenas nos que têm `allowDisable=true`.
- `SysMain` e `WSearch` são apenas informativos/Manual nesta entrega; não podem ser desativados através do VYTRIX.
- Não pára nem termina serviços que já estejam em execução. A alteração do tipo de arranque é aplicada pelo Windows no próximo arranque do serviço.
- Guarda o tipo de arranque original, o estado Delayed Auto Start e se estava em execução. Como esta versão não altera o estado de execução, o restauro repõe e verifica a configuração de arranque.

### 2. Gestor de Tarefas Agendadas

- Utiliza COM/Task Scheduler (`ITaskService`, `ITaskFolder`, `IRegisteredTask`).
- Apenas permite as quatro tarefas específicas de Application Experience/CEIP definidas em `SystemPolicy.h`.
- Consulta se cada tarefa existe e se está ativa.
- Antes de desativar, guarda o estado Enabled original num snapshot persistente.
- O restauro volta a aplicar o valor original e faz uma leitura de confirmação.
- Tarefas ausentes nesta versão do Windows são apresentadas como indisponíveis. Não são substituídas por nomes aproximados nem é feita enumeração para desativar tarefas arbitrárias.

### 3. Energia — «VYTRIX Jogo»

- Lê o plano ativo com `PowerGetActiveScheme`.
- Cria um duplicado com `PowerDuplicateScheme` e atribui o nome `VYTRIX Jogo` com `PowerWriteFriendlyName`.
- Tenta aplicar apenas definições AC suportadas: estado mínimo/máximo do CPU, core parking, preferência de desempenho, modo de boost, suspensão seletiva USB e gestão de energia PCIe.
- Cada definição escrita é relida com `PowerReadACValueIndex`. Definições não expostas pelo Windows/hardware são ignoradas e contabilizadas; falhas de verificação abortam a ativação e removem o duplicado.
- O plano original não é modificado. O VYTRIX guarda os GUIDs original e duplicado antes de ativar o novo plano.
- Ao restaurar, ativa e verifica primeiro o plano original; só depois remove o plano `VYTRIX Jogo` e limpa o snapshot.
- As definições DC (bateria) não são escritas. O perfil é explícito e exige confirmação na interface.
- A configuração de CPU pode aumentar consumo, temperatura e ruído. Não há promessa de aumento de FPS.

## Persistência e segurança

O ficheiro `system-operations.json` é guardado em `%LOCALAPPDATA%\VYTRIX\VYTRIX\` através de `QSaveFile`, com commit atómico. Os snapshots são guardados antes de operações que alterem o sistema. Se uma reversão falhar, o snapshot não é apagado, permitindo nova tentativa. Se o JSON estiver ilegível ou não puder ser aberto, as operações de escrita são bloqueadas (fail-closed) e a interface mostra o erro. O restauro de tarefas usa sempre o caminho fixo de `SystemPolicy.h`; o caminho não é lido do JSON local.

Os serviços e tarefas exigem sessão elevada; o VYTRIX continua a arrancar normalmente e mostra a opção para reiniciar como administrador apenas quando necessário. O perfil de energia usa APIs de Power Management e não altera o plano original. Os campos dos snapshots são validados antes do restauro (tipo de arranque e estado booleano da tarefa).

A política exclui deliberadamente RPC, DCOM, áudio, DHCP/rede base, Event Log, Defender, Windows Update, Crypto e Plug and Play. Não são permitidos comandos livres, `cmd.exe`, PowerShell ou nomes arbitrários de serviços/tarefas.

## Interface

Foi adicionada a página **Sistema** à barra lateral, com três separadores:

- **Serviços:** estado real, risco, aviso, opções Manual/Desativar arranque e restauro individual.
- **Tarefas:** estado real, tarefas instaladas, desativação e restauro individual.
- **Energia:** plano ativo, ativação confirmada do VYTRIX Jogo e restauro do plano original.

A página não altera serviços/tarefas automaticamente ao abrir. A consulta é de leitura; as operações de escrita dependem de ação explícita.

## Testes efetuados nesta entrega

- 58 verificações do motor de tweaks: passam.
- 14 verificações da política do catálogo de serviços/tarefas: passam.
- A política verifica que serviços críticos (RPC, DCOM, Defender, Windows Update, DHCP) e tarefas arbitrárias não estão no allowlist.

## Validações ainda obrigatórias no Windows

Esta entrega ainda não foi compilada nesta sessão com MSVC, Qt 6.8.1 e Windows SDK. Antes de marcar a Fase 05 como concluída, executar no Windows:

1. `build.bat` e confirmar que `Dist\VYTRIX\VYTRIX.exe` abre e a página Sistema aparece.
2. Testar consulta de serviços em modo normal e confirmar que não ocorrem alterações.
3. Em ambiente de teste, alterar um serviço permitido para Manual/Desativado, verificar no SCM, restaurar e confirmar que o tipo de arranque e Delayed Auto Start regressam ao valor inicial.
4. Desativar uma tarefa de teste presente, confirmar `Enabled=false`, restaurar e confirmar o valor original.
5. Criar/ativar `VYTRIX Jogo`, confirmar que o plano anterior permanece instalado e que apenas o duplicado fica ativo.
6. Restaurar o plano original e confirmar que o plano duplicado foi removido.
7. Testar falhas de acesso/permissões: o VYTRIX deve mostrar o erro, manter snapshots quando necessário e não afirmar sucesso sem confirmação.

**Estado:** implementação de código incluída; validação nativa Windows pendente. Não declarar a fase concluída até estes testes passarem.

## Referências oficiais de API

- [Power Scheme Management](https://learn.microsoft.com/en-us/windows/win32/power/managing-power-schemes)
- [PowerDuplicateScheme](https://learn.microsoft.com/en-us/windows/win32/api/powrprof/nf-powrprof-powerduplicatescheme)
- [PowerWriteACValueIndex](https://learn.microsoft.com/en-us/windows/desktop/api/powersetting/nf-powersetting-powerwriteacvalueindex)
- [PowerWriteFriendlyName](https://learn.microsoft.com/en-us/windows/win32/api/powrprof/nf-powrprof-powerwritefriendlyname)
- [QueryServiceStatusEx](https://learn.microsoft.com/en-us/windows/desktop/api/Winsvc/nf-winsvc-queryservicestatusex)
- [Service Configuration](https://learn.microsoft.com/en-us/windows/win32/Services/service-configuration)
- [ITaskService](https://learn.microsoft.com/en-us/windows/desktop/api/taskschd/nn-taskschd-itaskservice)
- [IRegisteredTask::put_Enabled](https://learn.microsoft.com/en-us/windows/win32/api/taskschd/nf-taskschd-iregisteredtask-put_enabled)
