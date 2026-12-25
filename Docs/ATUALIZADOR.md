# VYTRIX — Atualizador automático (GitHub Releases)

Código: https://github.com/Rafaelxit1/VYTRIX (privado) · Releases públicas: https://github.com/Rafaelxit1/VYTRIX-releases · Canal estável por omissão; canal Beta opcional em Definições › Sobre.

## Como funciona

1. **Verificar** (`Core/Update/UpdateManager`): 4 s depois de abrir, em segundo plano, consulta `https://api.github.com/repos/Rafaelxit1/VYTRIX-releases/releases/latest` (Beta: `/releases?per_page=20`). Timeout de inatividade 30 s; falhas de rede, limite da API (403/429) e respostas inválidas são tratadas sem incomodar. Um **404** nas releases já não é assumido como “ainda não há versões”: o atualizador consulta `GET /repos/Rafaelxit1/VYTRIX-releases`. Se o repositório responder 200, ainda não há release estável; se também responder 404, o GitHub está a esconder um repositório **privado** ou inacessível (pedidos sem token) e a app avisa em português. Versões comparadas por **semver** (`SemVer.h`); iguais/inferiores e pre-releases (no canal Stable) são ignoradas.
2. **Confirmar**: só mostra o botão se a release tiver `VYTRIX-win-x64.zip` **e** `release-manifest.json`, e se o manifesto bater com a release (versão, tag, `windows-x64`, nome e tamanho do pacote). Os URLs têm de ser `https://github.com/Rafaelxit1/VYTRIX-releases/releases/download/<tag>/…`.
3. **Botão Update** (barra de título, `Update · v0.3.0`): só existe com atualização aplicável; cliques repetidos são ignorados (estado + `update.lock`).
4. **Download** com progresso real (`bytes recebidos / Content-Length`); sem tamanho total → barra indeterminada, sem % inventada. Valida tamanho e SHA-256 do manifesto e depois a estrutura do zip (caminhos seguros, x64, ficheiros essenciais).
5. **Instalar** (`VYTRIXUpdater.exe`, sem janela): pede UAC só se a pasta não for gravável ou se o serviço VYTRIX estiver instalado. Relê o pacote para memória, **revalida tamanho + SHA-256 + zip**, espera que a app feche (nunca a força), pára o serviço, grava `.vytrix-new`, renomeia os antigos para `.vytrix-old`, instala, verifica, arranca o serviço e a nova versão (sem direitos de administrador), e só então apaga as cópias de segurança. Qualquer falha ⇒ **rollback** automático e a versão anterior volta a arrancar.
6. A app mostra o resultado no arranque seguinte (notificação) e limpa temporários.

A pasta de instalação é sempre a do próprio `VYTRIXUpdater.exe` (nunca vem de argumentos). Dados e definições (`%LOCALAPPDATA%\VYTRIX`) nunca são tocados; ficheiros da instalação que não pertencem ao pacote também não.

## Faixa de atualização
`UI/Windows/UpdateOverlay.qml`: painel escuro de vidro (título, subtítulo "O VYTRIX irá reiniciar após a instalação.", barra fina, estado), conforme a imagem de referência. Bloqueia o resto da interface, arrasta-se para mover a janela, X/Alt+F4 ficam bloqueados enquanto decorre; em erro mostra o motivo 7 s e o botão Update volta para repetir.

## Publicar uma nova versão
1. Altera a versão **só** em `CMakeLists.txt` (`project(VYTRIX VERSION x.y.z …)`) e faz commit.
2. `git tag vX.Y.Z && git push origin vX.Y.Z` (use `vX.Y.Z-beta.1` para pre-release).
3. O workflow `.github/workflows/release.yml` compila no repositório privado, corre os testes, gera `VYTRIX-win-x64.zip` + `release-manifest.json` + `SHA256SUMS.txt` (`Tools/make_release_package.py`, SHA-256 calculado sobre o ficheiro real) e cria a Release em `Rafaelxit1/VYTRIX-releases` com o secret `RELEASES_REPO_TOKEN`. Se o token faltar ou algo falhar, **nada é publicado**. Também pode ser corrido à mão com `workflow_dispatch`.
4. Manual (sem Actions): `build.bat`, depois `python Tools/make_release_package.py --dist Dist/VYTRIX --version X.Y.Z --out Dist/Release` e anexar os ficheiros a uma Release em `Rafaelxit1/VYTRIX-releases`.

## Repositório público de releases (obrigatório para o atualizador)
O atualizador faz pedidos **sem autenticação** a `api.github.com` e descarrega `https://github.com/Rafaelxit1/VYTRIX-releases/releases/download/<tag>/…`. `Rafaelxit1/VYTRIX` pode continuar **privado**. O repositório `Rafaelxit1/VYTRIX-releases` tem de estar **público**: num repositório privado o GitHub responde 404 a esses pedidos e o botão **Update** nunca aparece. Não há token embutido na aplicação (um PAT no cliente seria um segredo público).

Para o fluxo completo funcionar:
1. Mantém `Rafaelxit1/VYTRIX-releases` **público**.
2. Configura o secret `RELEASES_REPO_TOKEN` em `Rafaelxit1/VYTRIX` com permissão de escrita nas releases de `Rafaelxit1/VYTRIX-releases`.
3. Publica pelo menos uma Release com a tag `vX.Y.Z` (o workflow `.github/workflows/release.yml` gera `VYTRIX-win-x64.zip` + `release-manifest.json` + `SHA256SUMS.txt`). Sem Release, a app diz “Ainda não há versões estáveis publicadas.”
4. A versão em `CMakeLists.txt` tem de coincidir com a tag. A primeira release desta linha é `v0.2.1`.

O workflow de build em `main` (`.github/workflows/build.yml`) **não** publica Release; só um push de tag `v*` o faz.

## Limitações conhecidas
- Os binários **não são assinados** (Authenticode): o SHA-256 garante integridade face ao manifesto, mas o manifesto vem do mesmo repositório; quem controlar a conta do GitHub controla as atualizações. Recomenda-se ativar 2FA e, mais tarde, assinar os binários.
- A versão mostrada em "Adicionar/Remover Programas" (Inno Setup) não é atualizada pelo atualizador.
- Ficheiros removidos entre versões não são apagados da instalação (só se substituem os do pacote).
- Enquanto o serviço VYTRIX está a ser substituído (alguns segundos) as otimizações privilegiadas ficam indisponíveis.
