# VYTRIX

Otimizador para Windows 10/11 (C++20, Qt 6 / QML, interface Liquid Glass).

> **Para quem vai trabalhar no projeto (pessoa ou Claude): lê primeiro [`Docs/TRABALHO.md`](Docs/TRABALHO.md).**

## Compilar

1. Extrai o ZIP para uma pasta local.
2. Executa `build.bat` (ou `build.bat run` para abrir no fim).
3. O executável e as DLLs ficam em `Dist\VYTRIX\VYTRIX.exe`.

O script verifica CMake, Visual Studio 2022 Build Tools e Qt 6 (instala o que faltar).

## Atualizações automáticas

O VYTRIX procura versões estáveis em https://github.com/Rafaelxit1/VYTRIX-releases/releases; quando há uma mais recente aparece o botão **Update · vX.Y.Z** na barra de título. Um clique descarrega (com progresso real), verifica (SHA-256) e instala, depois reinicia sozinho. Este repositório tem o código e as releases e precisa de continuar **público**, porque o atualizador faz pedidos sem autenticação. Detalhes e como publicar uma release: `Docs/ATUALIZADOR.md`.

## Menus

- **Início**: estado do PC em direto e atalhos.
- **Internet**: Rede · DNS · Conexões · Rota de jogos.
- **Tweaks**: otimizações reversíveis.
- **Jogos**: biblioteca de jogos e prioridade por jogo.
- **Sistema**: Sistema · Memória.
- **Manutenção**: Limpeza · Arranque · Restauro · Desinstalar.
- **Definições**.

## Pastas

- `App/` ponto de entrada · `Core/` lógica (tweaks, rede, rotas, memória, serviços) · `UI/` interface QML
- `Updater/` VYTRIXUpdater.exe · `Tools/` empacotamento de releases · `Service/` serviço privilegiado · `Catalog/` catálogos JSON · `Installer/` Inno Setup · `Tests/` testes
- `Docs/` fases e etapas (`FASE-xx.md`, `PLANO-GERAL.md`)

## Regras

Nada é alterado sem ação do utilizador; tudo é reversível; sem promessas de ping/FPS sem medição.
