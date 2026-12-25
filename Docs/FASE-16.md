# Fase 16 — simplificação total

## Removido
- Páginas e código: Smart Scan, Benchmark, Monitor de rede, Expert (QML e C++).
- Rota de jogos: separadores «Rotas» e «Route Explorer»; Relay, rota por aplicação e «iniciar com o Windows» (precisavam de servidores/driver).
- Conexões: bloco de opções com Multipath e monitor.
- Definições: atualizações (precisavam de servidor) e a duplicação das opções de rotas.
- Etiquetas «Local», «Gratuito», «Real», «Local · Private», eyebrows e textos decorativos.
- Pastas inúteis: Modules (demo), Database, Scripts de release.

## Nova estrutura
Início · Internet (Rede, DNS, Conexões, Rota de jogos) · Tweaks · Jogos · Sistema (Sistema, Memória) · Manutenção (Limpeza, Arranque, Restauro, Desinstalar) · Definições.
Subabas com o componente `TabbedHub`. Paleta de comandos (Ctrl K) com códigos grupo×10+subaba.

## Interface
- Jogos: biblioteca em grelha de capas (gradiente gerado pelo nome); detalhe ao clicar.
- Barra de scroll própria (`GlassScrollBar`) em vez da barra branca nativa.
- Tweaks: filtros reduzidos a pesquisa, categoria e risco.
- Capitalização em frases, ortografia uniformizada, nomes em português.
- Tokens de tema, botões/toggles com foco, avisos (Banner), estados vazios, toasts.

## Limitações
- Nada foi compilado com MSVC nem executado em Windows: validado com Qt 6.4 em Linux (QML a carregar, capturas) e testes de lógica.
- `UpdateManager` continua no C++ mas sem interface (inerte sem URL configurado).
