
## Fase 07 — Smart Scan e Perfis

A entrega `VYTRIX-Fase07.zip` acrescenta uma análise de leitura ao pedido e no arranque da aplicação, com hardware/Windows, memória, disco do sistema, GPU, energia, VBS/HVCI/HAGS, núcleos P/E quando a topologia do Windows os distingue, adaptadores com velocidade e informação de driver quando disponível, serviços activos, entradas de arranque e detecção de launchers em localizações comuns. O índice de preparação usa apenas RAM, espaço livre no disco do Windows e build do Windows; não representa FPS, qualidade do hardware ou uma medição de desempenho. A fórmula é transparente: RAM abaixo de 8 GB (-18), RAM abaixo de 16 GB (-8), disco livre abaixo de 15 GB (-18), disco abaixo de 30 GB (-8) e build inferior a 19045 (-12). Quando algum dos três dados não pode ser lido, a pontuação aparece como indisponível em vez de assumir 100.

As recomendações são justificadas e distinguem alterações reversíveis de sugestões informativas/manuais. Nesta fase podem ser aplicadas automaticamente apenas duas recomendações do catálogo (Modo de Jogo e Game DVR), através do motor de snapshots existente. HAGS é apenas informativo e não é activado automaticamente. Alertas de VBS/HVCI nunca propõem desligar protecções.

### Perfis

- **Seguro:** Modo de Jogo e Game DVR, baixo risco.
- **Jogos:** Seguro + dicas Game Bar e Power Throttling apenas quando aplicável a desktop.
- **Competitivo:** Jogos + desactivar aceleração do rato, explicitamente indicado na pré-visualização e sujeito a novo início de sessão.

Os perfis aceitam apenas IDs fixos numa allowlist. Só revertem as opções que o próprio perfil activou; os tweaks que já estavam activos antes não passam a ser propriedade do perfil. Os IDs geridos são guardados atomicamente em `profile-state.json`; estado inválido bloqueia operações de perfil. Se uma opção exigir administrador e a aplicação não estiver elevada, essa opção é ignorada e identificada no resultado.

**Protecções:** nenhum perfil altera `exp.vbs_off`, `exp.smartscreen_off`, `exp.mitigations_off`, Secure Boot ou TPM. A lista de anti-cheats (Vanguard, Easy Anti-Cheat, BattlEye, FACEIT e RICOCHET) é informativa; os requisitos exactos dependem do jogo/versão e devem ser confirmados junto do fornecedor.

### Limitações assumidas

- A distinção P/E só é apresentada quando o Windows reporta classes de eficiência heterogéneas; caso contrário, a interface indica que não foram diferenciados.
- Resizable BAR surge como não confirmado pela leitura genérica; não se presume o seu estado sem API específica do fabricante.
- HAGS, VBS e HVCI são lidos através dos valores de configuração conhecidos; um valor não encontrado aparece como não verificado e não equivale a uma auditoria completa do estado efectivo do sistema.
- O tipo SSD/HDD é identificado através da propriedade de penalização de procura quando o dispositivo a fornece; caso contrário aparece não identificado. Velocidade e versão do driver de rede podem ficar indisponíveis em interfaces virtuais, desligadas ou sem correspondência no registo do driver.
- A pesquisa de launchers usa caminhos comuns; jogos instalados só são contados por manifests Steam/Epic nos caminhos detectados. Bibliotecas personalizadas e jogos de GOG/EA/Ubisoft/Battle.net não são enumerados nesta fase.
- Serviços activos são contados globalmente; não se recolhem nomes de processos nem dados pessoais. As entradas de arranque são apenas contadas nas chaves Run/RunOnce de HKCU e HKLM; os valores e nomes não são recolhidos.
- O Benchmark Engine da Fase 08 continua por implementar. Nenhum resultado ou ganho de FPS/ping é inferido.

**Validação:** 15 verificações novas da allowlist de perfis passaram. Em conjunto com as suites existentes, foram executadas 103 verificações portáveis sem falhas (58 motor, 14 política de sistema, 16 política de rede, 15 política Smart Scan). A compilação MSVC/Qt e os testes reais de hardware/Windows continuam pendentes.

**Aceitação no Windows:** compilar com `build.bat`; confirmar CPU/GPU/RAM/disco/Windows e adaptadores; comparar a leitura com o Gestor de Tarefas/Definições; aplicar cada perfil num utilizador de teste; confirmar que só os IDs novos ficam sob gestão do perfil; reverter e comparar os valores originais; testar estado `profile-state.json` inválido; confirmar que o VBS/HVCI/Secure Boot/TPM não são alterados.

---

## Nota de manutenção do roadmap

As Fases 05, 06 e 07 ficam descritas como **implementadas no código, ainda não validadas no Windows**. A numeração 08–14 mantém-se inalterada.
