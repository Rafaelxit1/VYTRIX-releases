# Fase 14 — Release Final

## Âmbito

A Fase 14 prepara o VYTRIX Optimizer para distribuição x64 em Windows 10/11. Inclui:

- Versão de produto unificada `1.0.0` em CMake, recursos de versão do Windows, interface e instalador.
- Instalador Inno Setup (`Installer/vytrix.iss`) com instalação em Program Files, atalhos opcionais, instalação/actualização do serviço e desinstalação protegida.
- Actualização de uma instalação existente: o instalador pede ao serviço para parar antes de substituir os binários e volta a instalar/iniciar o serviço no fim. O ledger SYSTEM não é apagado durante a actualização.
- Assinatura Authenticode dos executáveis e assinatura do Setup/Uninstaller através do SignTool integrado no Inno Setup.
- Checksums SHA-256 e metadados da release.
- Actualizador assistido opcional. Só consulta o manifesto quando o utilizador carrega em **Verificar**; não existe verificação automática em segundo plano.

## Instalação local / criação do pacote

1. Extrai o projecto completo.
2. Executa `release.bat` numa máquina Windows x64 com acesso à Internet.
3. O script invoca `build.bat` (MSVC 2022 + Qt 6), localiza ou instala Inno Setup 7 através do `winget`, compila o instalador e produz os metadados.
4. O pacote é criado em `Dist/Release/VYTRIX-Setup-1.0.0-x64.exe`.

`build.bat` continua disponível para desenvolvimento e coloca os binários soltos em `Dist/VYTRIX`. `release.bat` é o caminho para preparar a distribuição.

## Assinatura digital

A assinatura não está incluída nem simulada nesta entrega. Para uma release assinada, é necessário um certificado de assinatura de código válido, instalado no `CurrentUser\My` ou `LocalMachine\My`, com chave privada disponível e EKU Code Signing (`1.3.6.1.5.5.7.3.3`).

Configuração por variáveis de ambiente antes de executar `release.bat`:

```bat
set VYTRIX_SIGN_CERT_THUMBPRINT=THUMBPRINT_SHA1_DO_CERTIFICADO
set VYTRIX_SIGN_CERT_STORE=CurrentUser
```

`VYTRIX_SIGN_CERT_STORE` aceita `CurrentUser` ou `LocalMachine`. A chave privada permanece no Windows Certificate Store e nunca deve ser copiada para o repositório, para o ZIP ou para a pasta de distribuição.

O script `Scripts/Sign-Release.ps1` assina `VYTRIX.exe`, `VytrixService.exe` e `VytrixRecovery.exe` com SHA-256 e timestamp RFC 3161, e verifica a assinatura com a política Authenticode. O Inno Setup assina também Setup e Uninstaller durante a compilação, usando o mesmo certificado. Avisos/erros do SignTool bloqueiam a release.

Sem certificado, `release.bat` pode produzir um instalador **não assinado** para testes locais. O metadata indica `signedByPublisher=false`. Não o distribuir como release pública final.

## Actualizações (opcionais)

O feed é desactivado por omissão. Não existe nesta entrega um servidor público, URL de download ou identidade de editor configurados. Para activar o feed numa build futura, define antes de compilar:

```bat
set VYTRIX_UPDATE_MANIFEST_URL=https://updates.exemplo.invalid/vytrix/stable.json
set VYTRIX_RELEASE_DOWNLOAD_URL=https://updates.exemplo.invalid/vytrix/VYTRIX-Setup-1.0.0-x64.exe
set VYTRIX_UPDATE_SIGNER_SUBJECT=Nome Simples Exacto do Editor Authenticode
set VYTRIX_SIGN_CERT_THUMBPRINT=THUMBPRINT_SHA1_DO_CERTIFICADO
set VYTRIX_SIGN_CERT_STORE=CurrentUser
```

Os dois URLs têm de usar HTTPS no mesmo host/porta e não podem conter user-info, query ou fragmento. O feed só é gerado se existir certificado, se a assinatura do instalador for válida e se o nome simples do editor corresponder exactamente a `VYTRIX_UPDATE_SIGNER_SUBJECT`.

`Scripts/New-UpdateManifest.ps1` cria `stable.json` com versão, nome exacto, dimensão, SHA-256 e notas. Publica o instalador e o manifesto no host HTTPS configurado. A aplicação só consulta o feed quando o utilizador pede; valida produto/canal/schema, versão, origem, nome, dimensão e SHA-256. Antes de permitir executar o instalador, verifica a cadeia Authenticode, revogação e o nome simples do editor configurado. Transferir não executa; a instalação exige clique explícito.

Não usar domínios `.invalid` acima como destinos reais: são exemplos reservados para documentação.

## Desinstalação e actualização

- O instalador fecha a aplicação através do mecanismo Inno Setup e pede ao serviço para parar antes de substituir executáveis.
- Uma actualização conserva o ledger e reinstala o serviço com os binários novos.
- A desinstalação chama primeiro `VYTRIX.exe --prepare-uninstall` e depois `VytrixService.exe --uninstall`.
- Se um restauro falhar, o Inno Setup cancela a remoção e mantém os ficheiros/snapshots necessários à recuperação. Se o serviço já não estiver registado mas o ledger SYSTEM continuar em ProgramData, a remoção também é bloqueada até reparar/restaurar o serviço.
- Os dados pessoais e relatórios em AppData não são apagados automaticamente.

## Critérios de aceitação pendentes no Windows

A Fase 14 só pode ser considerada **release final aceite** depois de:

1. `build.bat` e `release.bat` compilarem em Windows 10/11 x64 com MSVC/Qt e Inno Setup.
2. Instalação limpa em VM, arranque da app e instalação do serviço.
3. Actualização a partir da versão anterior, confirmando que os snapshots permanecem e o serviço reinicia.
4. Desinstalação com restauro completo e cancelamento quando há snapshots não recuperáveis.
5. Teste com certificado real: assinatura dos três executáveis, Setup e Uninstaller; `signtool verify /pa /v` sem avisos pendentes.
6. Se o feed for activado, teste de manifesto, SHA-256, publisher, download e bloqueio de ficheiro alterado/assinatura inválida.
7. Verificação de instalação e desinstalação com conta standard + pedidos UAC esperados.

Esta entrega contém o código e os scripts para a fase, mas não contém um instalador compilado, certificado, feed público, nem resultados de execução MSVC/Qt/VM. A versão `1.0.0` é uma candidata de release, não uma release pública já certificada.

### Validação nesta entrega

Foram executadas as dez suites C++ portáveis: **214 verificações, zero falhas**. O validador específico da release executou **32 verificações estáticas**, incluindo versão, configuração CMake, Inno Setup, assinatura, actualizador, preservação do ledger e ausência de chaves privadas no projecto. Isto não substitui a compilação nativa, a compilação do instalador nem os testes de instalação/actualização/desinstalação em Windows.
