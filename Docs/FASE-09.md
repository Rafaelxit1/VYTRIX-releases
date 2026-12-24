# Fase 09 — Game Agent

## Estado da entrega

O núcleo do Game Agent está incluído nesta versão e pronto para validação no Windows. A entrega implementa detecção, perfis de processo temporários, gestão opcional do plano de energia e preferência gráfica por aplicação do Windows. **A fase não é declarada integralmente concluída face ao âmbito original do `PLANO-V2.md`**: IFEO por jogo e perfis dedicados NVIDIA NVAPI / AMD ADLX ficam explicitamente adiados para a Fase 11, depois da fundação de recuperação da Fase 10, pelas razões indicadas abaixo.

A compilação nativa com MSVC/Qt e os testes reais de processos, registo e planos de energia têm de ser feitos num Windows 10/11 antes da aceitação final.

## Funcionalidades incluídas

### Detecção e Biblioteca

- Catálogo incorporado com 13 jogos: Fortnite, Counter-Strike 2, VALORANT, Rocket League, Apex Legends, GTA V, Overwatch 2, Rainbow Six Siege, Destiny 2, PUBG, Dead by Daylight, Forza Horizon 5 e Roblox.
- Detecção pelo nome do executável real para os jogos incorporados. Launchers, serviços de anti-cheat, processos auxiliares e crash reporters não são tratados como jogos.
- Adição manual de executáveis `.exe` à Biblioteca. Para jogos personalizados, a associação de perfil exige correspondência do caminho completo normalizado e do nome do executável — o mesmo nome noutra pasta não herda o perfil.
- Consulta dos processos candidatos a cada 1,8 segundos. O Game Agent evita abrir todos os processos do Windows: só consulta em detalhe executáveis que possam corresponder ao catálogo.
- Início directo de um executável personalizado quando suportado. Alguns jogos exigem o launcher oficial e podem não iniciar correctamente através do EXE; nesse caso, o utilizador deve abrir o jogo pelo launcher normal.

### Perfil temporário por processo

- Prioridade configurável por jogo: **Normal** ou **Acima do normal**. Não são permitidas prioridades Alta ou Tempo real.
- A aplicação automática é opcional e vem desligada por predefinição. Só aplica a prioridade acima do normal aos jogos que o utilizador configurou.
- Antes de alterar a prioridade, guarda atomicamente um snapshot com PID, instante de criação, caminho da imagem e prioridade original.
- Antes de restaurar, volta a verificar PID, instante de criação e caminho. Um PID reciclado ou um executável diferente nunca recebe a prioridade guardada para o processo anterior.
- Quando o jogo termina, o processo desaparece e a prioridade temporária deixa de existir; o registo é reconciliado pelo Game Agent. Ao desactivar o modo automático, tenta repor a prioridade original de processos ainda activos.
- A prioridade só tem efeito enquanto o processo existe. Não é feita qualquer alteração persistente ao executável nem ao processo do jogo.

### Plano de energia temporário

- Integração opcional com o plano `VYTRIX Jogo`, criado na Fase 05.
- O plano só é activado durante uma sessão detectada se a opção estiver ligada e o Game Agent não estiver a tentar substituir um snapshot de energia manual do utilizador.
- O Game Agent marca explicitamente quando foi ele próprio a activar o plano. Só repõe o plano original se ainda tiver essa propriedade; se o utilizador mudar manualmente de plano durante o jogo, o agente não substitui a escolha externa.
- O encerramento normal do VYTRIX tenta restaurar o plano que o próprio agente activou. Se o processo VYTRIX terminar de forma abrupta, o estado fica registado e é reconciliado na próxima abertura do VYTRIX. Recuperação independente e imediata por serviço/Watchdog pertence à Fase 10.
- O Game Agent não promete ganhos de FPS. Um plano de energia mais agressivo pode aumentar consumo, temperatura e ruído.

### Preferência gráfica por aplicação do Windows

- Disponível apenas para executáveis adicionados manualmente à Biblioteca.
- Guarda um snapshot exacto do valor e tipo original em `HKCU\\Software\\Microsoft\\DirectX\\UserGpuPreferences`, escreve a preferência `GpuPreference=2` (alto desempenho), verifica a escrita e preserva os restantes tokens do valor existente.
- O restauro volta a escrever o valor original byte a byte ou remove a entrada se ela não existia antes.
- A preferência do Windows é persistente até ser desactivada ou o jogo ser removido; é lida quando o jogo volta a arrancar. Não é uma alteração temporária ao processo nem garante que todos os sistemas tenham uma GPU discreta disponível.
- A página identifica esta função como preferência do Windows, não como perfil dedicado de NVIDIA, AMD ou Intel.

A página de definições gráficas do Windows permite escolher uma preferência de GPU por aplicação e esclarece que a preferência individual pode sobrepor-se à opção global. A integração do Game Agent utiliza a representação de utilizador encontrada no registo, que é um detalhe de implementação do Windows e não uma API pública estável documentada para aplicações de terceiros. Ver [Microsoft DirectX — Graphics Settings](https://devblogs.microsoft.com/directx/navigating-the-redesigned-graphics-settings-page/) e [Microsoft Q&A — localização da preferência por aplicação](https://learn.microsoft.com/en-us/answers/questions/3938578/managing-the-list-of-apps-on-multiple-videocards).

## Segurança e recuperação

- O Game Agent não injecta DLLs, não usa hooks, não instala drivers e não escreve na memória do jogo.
- Não altera serviços de anti-cheat nem tenta contornar anti-cheats.
- O catálogo de processos incorporados não inclui launchers, serviços de anti-cheat ou crash reporters.
- Os IDs de jogo, caminhos EXE, prioridades e snapshots são validados antes de serem carregados.
- O estado é guardado atomicamente em `game-agent-state.json`; se o estado não puder ser validado, as alterações automáticas ficam bloqueadas.
- Uma alteração à preferência gráfica escreve primeiro o snapshot e um indicador de recuperação pendente. Se a confirmação ou a gravação final falhar, o Game Agent tenta repor o original e conserva o journal para repetição segura.
- A prioridade temporária é validada pela identidade do processo, evitando actuar sobre um PID reciclado.

## Itens adiados — não incluídos nesta entrega

1. **IFEO / `PerfOptions` por jogo:** não é aplicado nesta fase. É uma alteração persistente no registo por nome de imagem, pode afectar executáveis homónimos e exige recuperação privilegiada fiável se o VYTRIX falhar. Foi substituída por prioridade temporária em tempo de execução (`SetPriorityClass`) até existir o serviço SYSTEM, pipe ACL e Watchdog da Fase 10; a implementação está planeada para a Fase 11. Não criar nem alterar manualmente chaves IFEO como parte desta versão.
2. **Perfis NVIDIA NVAPI DRS por jogo e AMD ADLX:** não incluídos. A implementação destes perfis está planeada para a Fase 11. A base actual contém headers NVAPI, mas não inclui `nvapi64.lib`; o SDK ADLX também não está presente. O CMake torna a ligação NVAPI opcional para que a ausência da biblioteca não impeça a compilação, mas isso não equivale a perfis gráficos por jogo. A preferência Windows por aplicação é uma opção separada e mais limitada.
3. **Detecção por biblioteca/launcher:** não há importação automática de bibliotecas Steam, Epic, GOG, EA, Ubisoft ou Battle.net, nem capas/metadata. A detecção incorporada usa nomes de executável e os jogos adicionais são seleccionados manualmente.
4. **Overlay e métricas dentro do jogo:** não incluídos; não há overlay injectado nem recolha de telemetria por driver nesta fase.
5. **Serviço de recuperação autónomo:** fica para a Fase 10. Se o VYTRIX for terminado abruptamente enquanto um jogo continua activo, a recuperação do plano de energia pode aguardar pela próxima abertura do VYTRIX.

## Testes portáveis

A suite `vytrix_game_agent_policy_tests` cobre:

- reconhecimento de jogos e rejeição de launchers/anti-cheats/crash reporters;
- IDs de jogos conhecidos;
- allowlist de prioridades;
- validação de caminhos EXE absolutos e rejeição de caminhos relativos/DLLs;
- identidade do processo e reutilização de PID;
- propriedade e restauro do plano de energia.

Nesta entrega foram executadas as suites C++ portáveis:

- Motor de optimizações: 58 verificações, 0 falhas.
- Política de sistema: 14 verificações, 0 falhas.
- Política de rede: 16 verificações, 0 falhas.
- Política Smart Scan: 15 verificações, 0 falhas.
- Política Benchmark: 17 verificações, 0 falhas.
- Política Game Agent: 24 verificações, 0 falhas.

**Total: 144 verificações C++ portáveis, sem falhas.** Estas suites não substituem a compilação Qt/MSVC nem testes com processos reais no Windows.

## Validação necessária no Windows

1. Extrair o ZIP numa pasta nova e executar `build.bat`; confirmar que a aplicação compila e abre.
2. Abrir **Game Agent** e confirmar que os 13 jogos incorporados aparecem na Biblioteca.
3. Adicionar um executável de teste próprio; confirmar que só é detectado quando o caminho completo corresponde e que outro EXE com o mesmo nome noutra pasta não herda o perfil.
4. Com a opção automática desligada, confirmar que a prioridade não muda. Depois, configurar um jogo como `Acima do normal`, activar o modo automático e confirmar a leitura da prioridade durante a execução.
5. Fechar o processo de teste e confirmar que a sessão é removida; repetir com o processo terminado abruptamente.
6. Testar a opção de plano `VYTRIX Jogo` num cenário de teste, confirmando que o plano original é restaurado e que uma alteração manual do utilizador não é substituída.
7. Num PC com mais do que uma GPU, testar a preferência Windows por aplicação num executável de teste; confirmar que se aplica apenas no próximo arranque e que desligar a opção repõe o valor original.
8. Confirmar que erros de acesso ou escrita mantêm o snapshot pendente e não são apresentados como sucesso.
9. Fechar e reabrir o VYTRIX com um jogo activo e testar a reconciliação do estado.

**Critério de aceitação:** detecção correcta, perfil temporário apenas nos jogos configurados, nenhuma alteração a executáveis/anti-cheats, plano de energia restaurado sem substituir escolhas manuais e snapshots recuperáveis. IFEO e perfis dedicados NVAPI/ADLX não fazem parte do critério desta entrega e continuam adiados.
