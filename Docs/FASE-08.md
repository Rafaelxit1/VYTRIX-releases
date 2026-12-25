# Fase 08 — Benchmark Engine

## Estado da entrega

O código da Fase 08 está incluído nesta versão. As cinco suites C++ portáveis passaram **120 verificações sem falhas** após as últimas alterações. A compilação nativa com MSVC/Qt e os testes reais de PresentMon, PDH, Event Log e QSQLITE continuam pendentes no Windows.

## Funcionalidades incluídas

### Captura de FPS e frametime

- A página **Benchmark** permite seleccionar um processo Windows activo e recolher três execuções consecutivas de 20, 30 ou 60 segundos (a API também aceita durações entre 10 e 180 segundos).
- A identidade do processo é verificada através do caminho da imagem e do instante de criação do processo, no início de cada corrida e durante a captura; um PID reciclado durante a sessão não é aceite como se fosse o mesmo processo. Uma captura que termine antes da duração prevista fica assinalada como incompleta. O relatório guarda apenas um hash SHA-256 do caminho, não o caminho completo.
- A barra de progresso acompanha o tempo de cada execução, não apenas os limites entre corridas.
- A recolha é feita pelo executável de consola PresentMon, iniciado directamente através de `QProcess`, sem `cmd.exe`, PowerShell ou scripts intermédios.
- O VYTRIX aceita o executável oficial com nome iniciado por `PresentMon`; o utilizador selecciona-o na interface. O binário PresentMon **não está incluído no ZIP** e o VYTRIX não valida automaticamente a assinatura digital do ficheiro seleccionado. Obtém o executável a partir do repositório oficial e confirma a origem antes de o seleccionar.
- São usados os argumentos `--process_id`, `--output_file`, `--timed`, `--terminate_after_timed`, `--no_console_stats` e `--session_name` documentados pela aplicação de consola PresentMon.
- O CSV de frames é interpretado através de colunas compatíveis (`MsBetweenDisplayChange`, `MsBetweenPresents` ou `DisplayedTime`). A análise exige pelo menos 30 frames válidos em cada uma das três execuções para publicar a média agregada de FPS/frametime. As três corridas também têm de terminar com a duração completa e sem erros; capturas interrompidas não são transformadas numa média de três execuções nem aceites na comparação A/B.
- Métricas: FPS médio, 1% low, 0,1% low, frametime p99/p99.9 e número total de frames. Os valores 1% low e 0,1% low são aproximações calculadas como o inverso (1000/ms) dos percentis p99 e p99.9, respectivamente. Stutters até 60 segundos são mantidos no cálculo; gaps superiores a 60 segundos, valores não finitos e valores não positivos são filtrados.
- O dashboard mostra p99 e p99.9 em cartões separados. O tempo de arranque é identificado como a última medição registada, não como média das três execuções.

### Métricas do Windows

- CPU total, tempo DPC agregado, tempo ISR agregado, transferências/s e bytes/s do disco físico total, RAM disponível/utilizada e carga de RAM.
- Contadores recolhidos através de PDH, com amostragem aproximada de um segundo durante cada execução.
- **DPC/ISR são valores agregados do sistema** (`Processor(_Total)`); não identificam o driver responsável. O diagnóstico ETW por driver previsto no planeamento continua por implementar.
- Os valores `Disk Transfers/sec` e `Disk Bytes/sec` são contadores de actividade observada. Não são um benchmark sintético de IOPS nem uma medição isolada da velocidade máxima do SSD.
- O tempo de arranque é lido do evento mais recente `Diagnostics-Performance / Event ID 100`. É uma medição do último arranque registado, não uma medição feita dentro de cada execução do benchmark. Só muda depois de reiniciar o Windows e de o evento estar disponível.
- A monitorização de ping/jitter/perda permanece na página **Network** da Fase 06; esta fase não volta a recolher nem a incluir rede no relatório A/B.

### Comparação Baseline / Depois

- Cada cenário tem um nome; a comparação usa as sessões Baseline e Depois mais recentes com esse nome.
- São exigidas três execuções completas em cada sessão, o mesmo executável (comparado através de um hash SHA-256 do caminho) e a mesma duração. O PID pode mudar entre sessões para permitir voltar a abrir o jogo.
- Um limiar heurístico de 1,5% classifica variações abaixo desse valor como **«sem efeito mensurável»**. Não é um intervalo de confiança estatístico nem uma promessa de precisão científica.
- A comparação inclui FPS, 1% low, 0,1% low, frametime p99, DPC/ISR agregados, utilização de RAM e tempo de arranque, quando existem valores válidos nas duas sessões.
- As sessões guardam as métricas e as três execuções individuais. O histórico usa SQLite (`QSQLITE`) quando o driver está disponível; caso contrário, utiliza ficheiros JSON. O histórico e a comparação também procuram sessões JSON de fallback quando o SQLite está disponível mas uma gravação individual falhou.
- Exportação de relatório JSON e execuções CSV. Exportação PNG ainda não está incluída.

## Limitações conhecidas / itens que continuam planeados

1. DPC/ISR por driver através de uma sessão ETW kernel — não incluído; apenas contadores PDH agregados.
2. Resolução do temporizador Windows — não recolhida nesta fase.
3. Exportação PNG e gráficos de relatório — não incluídos; existem exportações JSON/CSV.
4. Benchmark sintético de disco/IOPS — não incluído; só existem contadores de actividade do disco durante a sessão.
5. Métricas de rede por cenário — continuam na página Network e não fazem parte do relatório A/B desta fase.
6. O executável PresentMon é uma dependência externa escolhida pelo utilizador, não um binário distribuído dentro do ZIP.
7. O histórico SQLite desta fase não equivale à conclusão da antiga Fase 02: a base de dados geral da aplicação, as migrações e a persistência transversal continuam pendentes.

## Validação necessária no Windows

1. Extrair o ZIP e executar `build.bat`. Confirmar que `Dist\\VYTRIX\\VYTRIX.exe` é criado e abre.
2. Confirmar que `Dist\\VYTRIX\\sqldrivers\\qsqlite.dll` existe. Se o plugin não estiver disponível, a aplicação deve indicar o fallback JSON.
3. Obter o executável PresentMon a partir do [repositório oficial](https://github.com/GameTechDev/PresentMon) e seleccioná-lo na página Benchmark.
4. Escolher um jogo/processo que esteja aberto, usar uma cena repetível e executar Baseline com três corridas.
5. Aplicar apenas uma alteração que se queira testar; repetir a mesma cena, resolução, limite de FPS, duração e condições de fundo como Depois.
6. Confirmar FPS médio, 1% low, 0,1% low e frametime, sem resultados quando faltarem dados suficientes.
7. Confirmar que a comparação recusa sessões com processos/durações incompatíveis e assinala variações inferiores ao limiar como «sem efeito mensurável».
8. Confirmar DPC/ISR, RAM e disco quando os contadores PDH estão disponíveis; confirmar que a página não afirma diagnóstico por driver.
9. Confirmar o tempo de arranque depois de reiniciar o Windows e gerar um novo evento de diagnóstico.
10. Testar exportação JSON/CSV, histórico após fechar/reabrir a aplicação, fallback JSON e cancelamento de captura.

## Referências técnicas

- [PresentMon — repositório oficial e licença](https://github.com/GameTechDev/PresentMon)
- [PresentMon — opções da aplicação de consola e formato CSV](https://github.com/GameTechDev/PresentMon/blob/main/README-ConsoleApplication.md)
- [Microsoft — contadores DPC/ISR e Performance Monitor](https://learn.microsoft.com/en-us/troubleshoot/windows-server/support-tools/troubleshoot-issues-performance-monitor)
- [Qt — drivers SQL, incluindo QSQLITE](https://doc.qt.io/qt-6/sql-driver.html)
