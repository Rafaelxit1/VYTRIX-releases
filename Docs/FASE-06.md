# VYTRIX Optimizer — Fase 06: Network Optimizer

## Objectivo

Ligar as páginas Network e DNS a funcionalidades reais do Windows, com diagnóstico sem privilégios e alterações elevadas apenas quando necessárias. Todas as alterações devem ter snapshot, validação e reversão.

## Componentes adicionados

- `Core/Network/NetworkManager.h/.cpp`: interface C++ para adaptadores, DNS, DNS over HTTPS, benchmark, monitor ICMP, Nagle/ACK por adaptador e TCP global via WMI.
- `Core/Network/NetworkPolicy.h`: allowlist dos fornecedores DNS, dos perfis TCP geridos e validação de GUIDs.
- `UI/Windows/NetworkPage.qml`: monitor ICMP, dados dos adaptadores, propriedades de driver detectadas e página TCP global.
- `UI/Windows/DnsPage.qml`: seleção de adaptador, Cloudflare/Google/Quad9, DoH, benchmark e restauro.
- `App/main.cpp`: instancia o `NetworkManager`, associa notificações e publica o contexto QML `networkManager`.
- `network-state.json`: estado persistente, escrito por `QSaveFile` na pasta local de dados da aplicação.

## APIs e comportamento

### Adaptadores

`GetAdaptersAddresses` recolhe nome, descrição, tipo, estado, velocidade, MAC, endereços IPv4/IPv6, gateway e DNS. A leitura de opções avançadas verifica a presença de palavras-chave conhecidas do driver. Não escreve directamente nessas opções.

### DNS e DoH

A aplicação usa `GetInterfaceDnsSettings` para capturar o DNS IPv4 original. A documentação desta API determina que, na leitura, apenas se define `Version` e que `Flags` fica vazio. Como esta leitura não permite preservar com segurança todo o estado DNS/DoH IPv6, a Fase 06 limita deliberadamente a aplicação, verificação e restauro DNS a IPv4. O VYTRIX não escreve, limpa nem restaura DNS IPv6; a configuração IPv6 permanece completamente inalterada. A lista de servidores e templates IPv4 é fixa no código: Cloudflare, Google e Quad9. Não existe entrada de servidor/template arbitrário.

Quando DoH é pedido, usa-se `DNS_INTERFACE_SETTINGS3` e `DNS_DOH_SERVER_SETTINGS_ENABLE` para os servidores IPv4, sem activar `FALLBACK_TO_UDP`. Nenhuma flag IPv6 é enviada e nenhuma configuração DNS IPv6 é alterada. Quando DoH IPv4 não é pedido, o VYTRIX tenta limpar as propriedades DoH IPv4 através da versão 3 se suportada; em versões que apenas aceitam a estrutura versão 1, aplica DNS normal e não declara DoH activo.

O estado IPv4 original (lista de servidores e propriedades DoH quando disponíveis) é guardado antes de escrever. Se a aplicação falhar ou a leitura posterior não confirmar os valores solicitados, o VYTRIX tenta restaurar o estado IPv4. O snapshot é mantido quando a reposição automática falha. Os dados do snapshot são validados antes de serem usados. IPv6 não participa nesta operação e permanece intocado.

### Benchmark DNS

20 consultas A por UDP/53 para domínios de referência, vinculadas ao IPv4 do adaptador seleccionado, com mediana dos tempos de resposta, número de respostas válidas e perda. O socket é associado ao IPv4 unicast do adaptador seleccionado. O benchmark liga-se directamente ao servidor DNS indicado e verifica IP/porta de origem, ID de transacção, resposta DNS e pelo menos uma resposta. Não altera o DNS activo nem mede DoH.

### TCP por adaptador

`TcpAckFrequency` e `TCPNoDelay` são alterados apenas na chave de interface com GUID confirmado. Os valores e tipos originais são guardados em snapshot. Uma falha de escrita ou verificação desencadeia tentativa imediata de rollback; se o rollback falhar, o snapshot fica disponível para restauro manual. O VYTRIX não promete que desactivar Nagle reduza ping em todos os cenários.

### TCP global

A classe WMI `MSFT_NetTCPSetting` em `ROOT\StandardCimv2` é consultada através de COM. Apenas perfis com nomes da allowlist podem ser alterados. `AutoTuningLevelLocal` passa para `Normal` (valor enum 3) e é lido novamente através de uma segunda consulta. O estado original é guardado e pode ser restaurado. ECN e timestamps são apresentados como informação, sem alterar esses campos nesta fase.

### Monitor ICMP

Amostragem de 1 em 1 segundo, com histórico máximo de 60 resultados. A média e o jitter são calculados sobre as respostas recebidas; a perda é a percentagem de amostras falhadas. O monitor usa IPv4 e ICMP Echo nativo. Firewalls e routers podem bloquear ICMP; o resultado não equivale sempre ao ping dentro de um jogo.

## Segurança e reversibilidade

- DNS providers e perfis TCP usam allowlists.
- GUIDs de adaptador têm formato canónico e têm de corresponder a um adaptador listado.
- Alterações exigem administrador; diagnóstico não.
- O estado local tem schema e secções obrigatórias. Estado inválido bloqueia alterações.
- DNS snapshots validam endereços IPv4 e propriedades DoH antes de restaurar; IPv6 não é alterado.
- Registo Nagle/ACK tem snapshot por adaptador e rollback imediato após falha.
- Não são executados `cmd.exe`, PowerShell ou comandos de shell.

## Limitações declaradas

- Interrupt Moderation, EEE, Green Ethernet, RSS, LSO/RSC e Flow Control: detecção read-only. Para alterar com segurança é necessário validar valores e comportamento por driver, guardar tipos/valores específicos e gerir reinício/reconexão do adaptador.
- ECN e timestamps: leitura, sem alteração nesta fase.
- ETW por processo, deteção de servidores de jogos e monitor IPv6: não implementados nesta entrega.
- DoH per-interface IPv4 requer suporte do Windows à estrutura `DNS_INTERFACE_SETTINGS3`; a documentação Microsoft aponta Windows 10 Build 19645 como requisito mínimo. Windows 10 22H2 Build 19045 não deve ser assumido como compatível com esta via. A opção DoH desta fase não reconfigura DoH IPv6.

## Testes executados nesta entrega

- Motor de tweaks: 58 verificações, 0 falhas.
- Política de serviços/tarefas: 14 verificações, 0 falhas.
- Política de rede: 16 verificações, 0 falhas.
- Integridade do ZIP: verificada no empacotamento.

## Validação ainda necessária no Windows

Este ambiente não contém Qt 6.8.1, MSVC 2022 ou Windows SDK. Por isso, não foi possível compilar o executável nem executar testes reais nas APIs Windows. No Windows, extrair o ZIP e executar `build.bat`; o script configura os testes CTest, compila e corre as suites antes de empacotar em `Dist\VYTRIX`. Depois testar manualmente: DNS automático e estático, DoH em Windows compatível, rollback de DNS, Nagle/ACK por adaptador de teste, WMI TCP e perda de pacotes ICMP.

## Fontes técnicas

- [SetInterfaceDnsSettings — Microsoft Learn](https://learn.microsoft.com/en-us/windows/win32/api/netioapi/nf-netioapi-setinterfacednssettings)
- [DNS_INTERFACE_SETTINGS3 — Microsoft Learn](https://learn.microsoft.com/en-us/windows/win32/api/netioapi/ns-netioapi-dns_interface_settings3)
- [DNS_DOH_SERVER_SETTINGS — Microsoft Learn](https://learn.microsoft.com/en-us/windows/win32/api/netioapi/ns-netioapi-dns_doh_server_settings)
- [GetInterfaceDnsSettings — Microsoft Learn](https://learn.microsoft.com/en-us/windows/win32/api/netioapi/nf-netioapi-getinterfacednssettings)
- [MSFT_NetTCPSetting — Microsoft Learn](https://learn.microsoft.com/en-us/windows/win32/fwp/wmi/nettcpipprov/msft-nettcpsetting)
- [Set-NetTCPSetting / valores AutoTuning — Microsoft Learn](https://learn.microsoft.com/en-us/powershell/module/nettcpip/set-nettcpsetting)
