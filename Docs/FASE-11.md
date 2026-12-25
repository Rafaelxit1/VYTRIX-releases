# Fase 11 — Expert: estado real, IFEO experimental e inventário de drivers

## Estado desta entrega

A página **Expert** está integrada na navegação e os backends de leitura/alteração estão incluídos no código. A entrega ainda não está aceite como concluída: faltam a compilação nativa MSVC/Qt, a validação WMI/SetupAPI no Windows e testes de instalação/restauro do serviço numa VM.

A análise WMI e o inventário PCI/SetupAPI só são executados quando a página Expert fica visível, para evitar atrasar o arranque normal da aplicação.

## O que a página mostra

### Segurança — leitura apenas

- Microsoft Defender: `MSFT_MpComputerStatus.RealTimeProtectionEnabled` no namespace `ROOT\\Microsoft\\Windows\\Defender`.
- VBS e HVCI/Integridade da memória: `Win32_DeviceGuard` no namespace `ROOT\\Microsoft\\Windows\\DeviceGuard`, incluindo `VirtualizationBasedSecurityStatus`, `SecurityServicesConfigured` e `SecurityServicesRunning`.
- Secure Boot: estado comunicado pelo valor `UEFISecureBootEnabled`.
- Mitigações de CPU: leitura dos valores `FeatureSettingsOverride` e `FeatureSettingsOverrideMask`, quando presentes. A aplicação mostra os valores brutos e avisa que a interpretação depende da versão do Windows e do processador; não infere um estado de segurança completo a partir destes dois valores.

O VYTRIX **não** desliga o Defender, não cria exclusões, não desactiva VBS/HVCI/Secure Boot e não altera as mitigações Spectre/Meltdown. O estado é informativo e não é apresentado como previsão de FPS.

### MSI e afinidade — inventário apenas

A aplicação enumera dispositivos PCI presentes das classes Display, Net, SCSIAdapter e HDC e lê:

- `MSISupported` em `Interrupt Management\\MessageSignaledInterruptProperties`;
- `DevicePolicy` em `Interrupt Management\\Affinity Policy`.

Os valores são apresentados como informação do driver/dispositivo. O VYTRIX não escreve `MSISupported`, `DevicePolicy` nem `AssignmentSetOverride`.

A documentação Microsoft indica que o suporte MSI deve ser definido pelo INF do driver (AddReg) e explica que as políticas de afinidade são consumidas pelo sistema/driver. A própria Microsoft recomenda manter a política padrão quando aplicável. Forçar esses valores genericamente a partir de um optimizador pode deixar de respeitar requisitos do controlador.

### BCD — aviso, sem escrita

A página explica que opções de temporização como `useplatformtick` e `disabledynamictick` são marcadas pela documentação Microsoft como opções destinadas a depuração. Não existe backend para alterar BCD nesta fase. Não são emitidos comandos `bcdedit`, nem são modificados os elementos de arranque.

### IFEO / PerfOptions — alteração experimental, lista fechada

A única alteração persistente nova disponibilizada na página Expert é `CpuPriorityClass=6` (Acima do normal) sob:

`HKLM\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Image File Execution Options\\<executável>\\PerfOptions`

A operação:

1. Só aceita 13 IDs de executáveis compilados na allowlist `ServicePolicy.h`.
2. Não aceita caminhos, nomes de executáveis ou valores arbitrários enviados pelo utilizador.
3. Recusa prioridades Alta e Tempo real; apenas o valor 6 é permitido.
4. Exige que o serviço VYTRIX esteja ligado e que o serviço tenha registado um ponto de restauro do Windows.
5. Lê e valida o estado original do valor e das chaves antes de escrever.
6. Guarda o snapshot tipado no ledger protegido de `LocalSystem` antes da alteração.
7. Lê novamente `CpuPriorityClass` para confirmar a escrita; se a verificação falhar, tenta rollback e conserva o snapshot se não conseguir confirmar o restauro.
8. Disponibiliza restauro individual e integra os snapshots no `RestoreAll`, Watchdog e `VytrixRecovery.exe`.

**Limitação de evidência:** a Microsoft não publica um contrato de suporte para usar IFEO `PerfOptions\\CpuPriorityClass` como optimização de jogos. O mapeamento do valor 6 para Acima do normal é documentado por fontes técnicas comunitárias e não oficiais. O Windows pode ignorar o valor, o comportamento pode variar e não há garantia de melhoria de FPS/frametime. A configuração aplica-se a futuras instâncias com aquele nome de executável e não altera retroactivamente um processo já aberto. Não é activada automaticamente pelo Game Agent.

Os nomes da allowlist cobrem Fortnite (incluindo EAC/EOS), VALORANT, Counter-Strike 2, GTA V, Apex Legends, Rocket League, Overwatch 2, Roblox, League of Legends, Rainbow Six Siege, Destiny 2 e Minecraft for Windows. A presença na allowlist não garante compatibilidade com todos os anti-cheats, launchers ou versões. O utilizador deve testar individualmente e restaurar se detectar comportamento inesperado.

## Backends de fabricantes GPU

A aplicação mostra disponibilidade real, não botões fictícios:

- **NVIDIA:** os headers do NVAPI estão no ZIP, mas `ThirdParty/nvapi/amd64/nvapi64.lib` não está incluído. A ligação opcional que existe é para DRS global; perfis DRS por jogo não são acrescentados nesta fase.
- **AMD:** o SDK ADLX não está incluído; não se escrevem chaves privadas ou não documentadas do driver.
- **Intel:** não existe integração oficial de perfis por jogo nesta entrega.

A ausência de SDKs não impede a compilação do resto da aplicação.

## Serviço e migração de versão

A Fase 11 amplia o protocolo de serviço para `kProtocolVersion = 2` e muda o Named Pipe para:

`\\\\.\\pipe\\VYTRIX.Service.v2`

O serviço v1 da Fase 10 não responde ao pipe v2. Depois de extrair e compilar esta versão, abrir a página **Sistema** e executar **Reparar / iniciar serviço** para actualizar o binário instalado em `%ProgramFiles%\\VYTRIX`.

O formato do ledger SYSTEM passa de V1 para V2. A migração valida o tamanho, magic, versão, estados e snapshots antigos antes de gravar o novo formato. Preserva snapshots de serviços/tarefas, contadores do Watchdog e a identidade aproximada do arranque. Não deve ser apagado manualmente `service-state.bin` durante a actualização.

## Testes executados nesta entrega

As suites portáveis herdadas da Fase 10 e as novas suites foram compiladas directamente com GCC neste ambiente:

- Motor de optimizações: 58 verificações.
- Política de sistema: 14 verificações.
- Política de rede: 16 verificações.
- Política Smart Scan: 15 verificações.
- Política Benchmark: 17 verificações.
- Política Game Agent: 24 verificações.
- Protocolo/Watchdog do serviço: 26 verificações.
- Política Expert: 10 verificações.

**Total: 180 verificações C++ portáveis, sem falhas.** Estes testes não compilam o código Windows/Qt e não substituem a validação nativa.

## Critérios de aceitação no Windows

1. `build.bat` compila `VYTRIX.exe`, `VytrixService.exe` e `VytrixRecovery.exe`, e todas as suites CTest passam.
2. Ao abrir o VYTRIX na página Dashboard, não é executada a enumeração WMI/PCI Expert; ao abrir Expert, os estados reais são apresentados ou marcados como indisponíveis.
3. Defender, VBS/HVCI, Secure Boot, valores de mitigação, MSI, afinidade e BCD são apenas lidos; confirmar que nenhuma destas opções é alterada.
4. Actualizar o serviço v1 para v2 através da página Sistema e confirmar que os snapshots antigos de serviços/tarefas continuam no ledger.
5. Em VM com snapshot, criar ponto de restauro, aplicar IFEO a um alvo de teste autorizado, confirmar o valor 6 e restaurar o valor original.
6. Testar `RestoreAll` e `VytrixRecovery.exe --recover` com snapshot IFEO pendente e confirmar que o valor original é reposto e o snapshot só é removido após verificação.
7. Testar uma falha de escrita/estado e confirmar que o snapshot não é descartado se o rollback não puder ser verificado.

Não simular falhas de arranque nem testar alterações de registo Expert no PC principal. Usar uma VM com snapshot para a validação de IFEO/Recovery.

## Referências técnicas

- Microsoft Learn — [BCDEdit /set](https://learn.microsoft.com/en-us/windows-hardware/drivers/devtest/bcdedit--set): `useplatformtick` e `disabledynamictick` estão identificadas como opções destinadas a depuração.
- Microsoft Learn — [Enabling Message-Signaled Interrupts in the Registry](https://learn.microsoft.com/en-us/windows-hardware/drivers/kernel/enabling-message-signaled-interrupts-in-the-registry): MSI é configurado através do INF do driver.
- Microsoft Learn — [Interrupt Affinity](https://learn.microsoft.com/en-us/windows-hardware/drivers/kernel/interrupt-affinity-and-priority): valores de política de afinidade e recomendação de usar a política padrão quando aplicável.
- Microsoft Learn — [MSFT_MpComputerStatus](https://learn.microsoft.com/en-us/previous-versions/windows/desktop/defender/msft-mpcomputerstatus): propriedade read-only `RealTimeProtectionEnabled`.
- Microsoft Learn — [Enable memory integrity](https://learn.microsoft.com/en-us/windows/security/hardware-security/enable-virtualization-based-protection-of-code-integrity): validação de VBS/HVCI através de `Win32_DeviceGuard`.
- Fonte comunitária não oficial — [Windows' Built-In Process Limiter](https://www.aloneguid.uk/posts/2020/12/proc-limit-image-file-exec/): referência ao IFEO `PerfOptions`; não é um contrato de suporte Microsoft.
