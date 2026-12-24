# Fase 12 — System Cleaner, Gestor de Arranque e Uninstaller

## Âmbito implementado

### System Cleaner
- Pré-visualização por categoria antes de qualquer remoção.
- Categorias fixas: temporários do utilizador, caches de shaders, caches de browsers, caches web de launchers e dumps locais de falhas.
- Só são considerados ficheiros com pelo menos uma hora; ficheiros recentes, bloqueados, links simbólicos/reparse points ou fora da raiz aprovada são ignorados.
- Caches de browser não incluem cookies, histórico, palavras-passe nem sessões.
- Caches de browsers/launchers são bloqueadas enquanto os processos correspondentes estiverem abertos.
- Crash dumps são explicitamente opcionais e não ficam seleccionados por omissão.
- A limpeza do Component Store usa `Dism.exe` com `/AnalyzeComponentStore` e `/StartComponentCleanup`; nunca percorre nem apaga manualmente `WinSxS` e nunca usa `/ResetBase`.
- Atalho para as definições do Sensor de Armazenamento do Windows.

### Gestor de Arranque
- Inventário de HKCU Run/RunOnce, HKLM Run/RunOnce e pastas Startup pessoal/comum.
- Apenas HKCU Run e a pasta Startup do utilizador são editáveis.
- HKLM, RunOnce e Startup comum são apenas de leitura.
- Cada alteração guarda tipo/dados originais ou o atalho original, com SHA-256, antes de o desactivar.
- Restauro verifica colisões e assinatura do ficheiro. Snapshots não resolvidos são mantidos.
- O impacto no arranque é apresentado como não medido; não são inventados tempos nem classificações.

### Uninstaller e recuperação
- A preparação de desinstalação é executada pelo próprio instalador elevado.
- `VYTRIX.exe --prepare-uninstall` fecha uma instância interactiva existente e tenta restaurar Game Agent, rede, energia/serviços/tarefas, tweaks e entradas de arranque.
- Se algum subsistema não confirmar o restauro, a preparação devolve erro e o instalador cancela a remoção, mantendo os snapshots.
- O Inno Setup chama depois `VytrixService.exe --uninstall`, que restaura o ledger SYSTEM e remove o serviço apenas se a recuperação terminar com sucesso.
- O botão na aplicação abre o desinstalador oficial; o Inno Setup é que executa as operações privilegiadas.
- Dados e relatórios pessoais em AppData não são apagados automaticamente.

## Limites e decisões de segurança
- Não há remoção de aplicações de terceiros ou limpeza automática de pastas de jogos/saves.
- Não há edição de entradas HKLM, RunOnce ou pastas Startup comuns.
- O VYTRIX não apaga manualmente `WinSxS`; o Component Store é gerido apenas pelo DISM oficial.
- Não é usado DISM `/ResetBase`, porque retiraria a possibilidade de desinstalar actualizações antigas.
- O DISM StartComponentCleanup é uma acção do Windows e não é reversível pelo mecanismo de snapshots do VYTRIX; requer confirmação separada e privilégios de administrador.
- A limpeza de caches pode fazer com que browsers/launchers reconstruam dados temporários na próxima utilização.
- O gestor de arranque não estima impacto sem telemetria de arranque fiável.

## Validação
- Testes portáveis de política da Fase 12: 23 verificações.
- As suites anteriores continuam a ser executadas com `VYTRIX_BUILD_TESTS=ON`.
- A compilação Qt/MSVC, execução das APIs Windows, limpeza em pastas reais e o percurso de desinstalação têm de ser validados no Windows. A remoção do serviço e simulações de falha devem ser feitas numa VM com snapshot.
