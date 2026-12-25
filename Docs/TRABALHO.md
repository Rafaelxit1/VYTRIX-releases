# VYTRIX — o ficheiro do trabalho

Atualizado em **25/12/2026**. Lê isto antes de alterar o projeto e confirma sempre o `main`.

## 1. O que é
Otimizador para Windows 10/11 orientado a jogos. C++20, Qt 6.8.1 (QML), MSVC 2022, CMake, Inno Setup.
Executáveis: `VYTRIX.exe` (app), `VytrixService.exe` (serviço privilegiado), `VytrixRecovery.exe`, `VYTRIXUpdater.exe`.
Versão: **0.2.1**, definida em `CMakeLists.txt`.

## 2. Como trabalhar
- Respostas em português europeu.
- Design: **Liquid Glass**, muito cuidado, nível de aplicação `.exe` profissional.
- Compilar no Windows com `build.bat`.
- Entregar o trabalho completo, com capturas quando há alterações visuais.
- Ser honesto sobre o que foi ou não compilado e testado.

## 3. Regras do projeto
- Tudo reversível; nada escondido; administrador só quando necessário.
- Não copiar tweaks às cegas; não prometer FPS/ping sem medições.
- Sem botões decorativos, dados simulados ou `PowerShell`/`cmd` com texto livre; sem alterações ao sistema no arranque.
- Toggles uniformes: processar → verificar → ON ou erro.
- Código modular.
- Num zip entregue, a pasta raiz chama-se `VYTRIX`.

## 4. Histórico de fases e atualizações
Os documentos `FASE-xx.md` são o registo da época: descrevem o que existia nessa fase e parte foi depois removida ou alterada. Em caso de conflito, vale este ficheiro e o código.

| Fase | O que entrou | Detalhe |
|---|---|---|
| 01–04 | Base C++/Qt, definições e primeiras áreas (sem documento próprio) | `PLANO-GERAL.md` |
| 05 | Serviços, energia, tarefas agendadas, plano «VYTRIX Jogo» | `FASE-05.md` |
| 06 | Rede e DNS: adaptadores, DoH, snapshot e reposição | `FASE-06.md` |
| 07 | Smart Scan e perfis | `FASE-07.md` |
| 08 | Motor de benchmark (PresentMon, PDH) | `FASE-08.md` |
| 09 | Game Agent: deteção de jogos e perfis temporários | `FASE-09.md` |
| 10 | Serviço SYSTEM, named pipe, watchdog e recuperação | `FASE-10.md` |
| 11 | Expert: estado de segurança e inventário de drivers | `FASE-11.md` |
| 12 | Limpeza, gestor de arranque, desinstalador | `FASE-12.md` |
| 13 | Visual V2, dashboard, overlay, pesquisa Ctrl+K | `FASE-13.md` |
| 14 | Preparação de release e instalador | `FASE-14.md` |
| 15 | DNS Optimizer, RAM, Conexões, monitor de rede | `FASE-15.md` |
| 15b | Smart Gaming Routing, etapas 1+2 e modo automático | `SMART-GAMING-ROUTING.md` |
| 16 | Simplificação: saíram Smart Scan, Benchmark, Monitor, Expert, Rotas e Route Explorer, e o que precisava de servidores próprios | `FASE-16.md` |
| 17 | Auditoria: serviços dinâmicos, processos, resíduos | `FASE-17.md` |
| Atualizador | Atualização automática por GitHub Releases, com SHA-256 e rollback | `ATUALIZADOR.md` |
| Build | Workflow de compilação e testes em Windows | `.github/workflows/build.yml` |
| PR #4 | Limpeza segura de RAM, QoS local, biblioteca de jogos com capas, redesenho Liquid Glass | commit `b028ef4` |
| Build fix | Pasta `bin` do Qt no PATH antes do `ctest` no `build.bat` | commit `b280284` |
| Repositório único | Código e releases passaram a viver em `Rafaelxit1/VYTRIX-releases` (público) | este ficheiro |

## 5. Estrutura
- `App/` entrada · `Core/` lógica · `UI/` QML (registar ficheiros novos em `UI/QmlFiles.cmake`)
- `Service/` · `Updater/` · `Tools/make_release_package.py`
- `Catalog/` JSON · `Installer/vytrix.iss` · `Tests/` · `Docs/`
- Menus: Início · Internet (Rede, DNS, Conexões, Rota de jogos) · Tweaks · Jogos · Sistema (Sistema, Memória) · Manutenção (Limpeza, Arranque, Restauro, Desinstalar) · Definições.

## 6. Arquitetura importante
- **Serviços do Windows:** descoberta dinâmica pelo SCM; classes Crítico / Manter ativo / Opcional / Seguro desativar. A dúvida nunca autoriza desativar.
- **Protocolo v3** (`\\.\pipe\VYTRIX.Service.v3`): o serviço revalida, grava o estado original antes de alterar (`service-ledger.bin`) e nunca o sobrescreve.
- **Processos:** identidade por PID + hora de criação + caminho; fechar usa só `WM_CLOSE`. A limpeza de RAM usa `EmptyWorkingSet` em processos elegíveis, sem terminar aplicações.
- **Atualizador** (`Core/Update/`): consulta as releases deste repositório sem token; valida tamanho, SHA-256, caminhos do zip e x64; o `VYTRIXUpdater.exe` substitui os ficheiros com cópia de segurança e rollback.

## 7. Publicar uma versão
1. Subir a versão em `CMakeLists.txt` e fazer commit.
2. Criar e enviar a tag `vX.Y.Z`.
3. O workflow **Release** compila, testa, empacota e publica a release neste repositório.

## 8. Por validar e pendentes
- Atualização real num PC: ter a 0.2.1 instalada, publicar a 0.2.2 e confirmar botão, download, UAC, reinício, rollback e definições intactas.
- Serviços no Windows real: desativar/reverter, reinício a meio, falhas parciais, falta de permissões.
- Funções do PR #4: passaram testes e build, falta revê-las e vê-las a correr no Windows.
- Gerar o `.exe` direto na pasta `Dist` (hoje fica em `Dist\VYTRIX\`).
- Especificação 02 (Advanced Optimization): por fazer.
- Binários sem assinatura digital.
- `VYTRIXUpdater.cpp`: numa instalação falhada, `rolledBack` pode ficar `true` com rollback incompleto (confirmar e corrigir).
- Confirmar que os atalhos de teclado ficam bloqueados durante a atualização.
