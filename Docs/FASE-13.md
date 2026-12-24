# Fase 13 — Visual V2, Dashboard, Overlay e Pesquisa Global

## Âmbito implementado

### Dashboard
- Novo índice de preparação do PC baseado no Smart Scan existente; se os dados necessários não estiverem disponíveis, apresenta `—` em vez de uma pontuação inventada.
- Cartões de CPU, RAM, GPU 3D e latência de rede com histórico curto em sparklines.
- CPU obtida através de `GetSystemTimes`; RAM através de `GlobalMemoryStatusEx`.
- GPU obtida, quando disponível, pelo contador PDH `GPU Engine(*)\\Utilization Percentage`, mostrando o motor 3D mais ocupado (máximo entre instâncias), nunca a soma potencialmente superior a 100%.
- Latência, jitter e perda usam exclusivamente as amostras do `NetworkManager`; não inicia monitorização sem pedido do utilizador.
- Último resultado do Benchmark, optimizações activas/alteradas, drift e atalhos para Smart Scan, Benchmark, optimizações e perfil Jogos.
- O botão `Optimizar para jogar` abre uma pré-visualização do perfil `games`; a aplicação continua a exigir confirmação explícita.

### Pesquisa global — Ctrl+K
- Pesquisa páginas e atalhos da aplicação.
- Pesquisa definições relevantes (tema, VYTRIX leve, movimento reduzido e overlay).
- Pesquisa tweaks pelo título, descrição e categoria e navega para o resultado correspondente.
- Respeita o Modo Seguro: tweaks Expert inactivos não aparecem nos resultados quando o Modo Seguro está activo.
- Todo o processamento é local; não envia texto nem dados para a rede.

### Visual de Optimizations
- Vista em grelha (duas colunas quando existe espaço) e vista em lista.
- Filtros por categoria, impacto, risco e evidência A/B/C.
- Os filtros não alteram o estado das optimizações; apenas a apresentação.
- Os tweaks continuam a usar o motor existente, com snapshot, verificação, confirmação e reversão.

### Overlay independente
- Janela opcional sempre no topo, fora do processo do jogo, sem DLL injection, hooks ou drivers próprios.
- CPU e RAM em directo; GPU 3D quando o contador PDH está disponível; ping apenas quando o utilizador activa a monitorização da rede.
- FPS é explicitamente identificado como resultado da última prova PresentMon, não como FPS em directo. A captura PresentMon actual é por sessão de benchmark e não fornece um feed contínuo para o overlay.
- Funciona melhor em jogos em modo janela sem margens. Não há garantia de aparecer sobre jogos em fullscreen exclusivo.
- Predefinição desligada; a opção fica guardada em Settings > Desempenho e na Pesquisa Global.

### Design e acessibilidade
- Componentes Liquid Glass com reflexo mais subtil, borda reactiva e microescala no hover.
- Cabeçalhos de página normalizados, navegação lateral revista e atalho visível `Ctrl K` na barra superior.
- Respeita a definição de movimento reduzido/nenhum e o modo VYTRIX leve.

## Limitações e validação pendente

- O valor GPU representa o motor 3D mais ocupado reportado pelo contador PDH, não uma leitura universal de todos os motores. Se o driver/Windows não expuser o contador, o cartão mostra `N/D`.
- O overlay não captura FPS em tempo real. Essa integração exige uma sessão PresentMon contínua e validada, fora do âmbito desta entrega.
- O overlay não interfere com o processo do jogo e pode não aparecer sobre fullscreen exclusivo.
- A interface foi revista estaticamente, mas precisa de compilação Qt 6.8.1/MSVC, validação visual em Windows 10/11, escala DPI e testes com tema claro/escuro.
- Não foi possível executar a compilação nativa neste ambiente porque Qt/MSVC não estão instalados.

## Critérios para aceitar a Fase 13

1. `build.bat` compila e abre o VYTRIX sem erros QML.
2. Dashboard actualiza CPU/RAM sem bloquear a interface; GPU pode mostrar `N/D` quando indisponível.
3. `Ctrl+K` abre/fecha a pesquisa; páginas, definições e tweaks conduzem ao destino certo.
4. Pesquisa não expõe tweaks Expert inactivos no Modo Seguro.
5. Grelha/lista e filtros mantêm os mesmos estados reais dos tweaks.
6. Overlay pode ser activado/desactivado, mantém-se independente da janela principal e não interfere com o processo do jogo.
7. O overlay identifica correctamente FPS como última prova, não como medição em directo.
8. Temas, movimento reduzido e VYTRIX leve continuam funcionais.


## Validação estática

As dez suites C++ portáveis passaram com 214 verificações e zero falhas. Foram efectuadas 87 verificações estáticas aos ficheiros QML, integração CMake, contexto de telemetria, definições e fluxos da pesquisa global. A configuração CMake nativa não pôde prosseguir porque o ambiente de validação não tem Qt 6 (`Qt6Config.cmake` em falta); a compilação MSVC/Qt e o `qmllint` no Windows continuam pendentes.
