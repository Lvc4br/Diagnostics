# Relatório — protótipo nativo comparativo do journal local

**Data:** 2026-12-11  
**Branch:** `experiment/native-journal-benchmark`  
**Commit validado:** `873ec582020ff7cf9503c047b885f5824aa19042` (benchmark e testes SQLite aprovados; teste adicional leitor-escritor em validação na revisão subsequente).  
**CI:** execução `48799520182` — Ubuntu x64 e Windows x64: sucesso para os testes SQLite de escritores concorrentes.  
**Classificação:** experimento C++17; não é o Diagnostics Runtime e não define o backend definitivo.

## 1. Escopo

Comparação nativa de três estratégias de persistência com 20.000 eventos sintéticos e lotes de 100:

- **Binário append-only:** frame fixo de 52 bytes, marcador de versão, sequência e CRC32.
- **JSONL:** um evento sintético allowlisted por linha.
- **SQLite:** WAL, `synchronous=FULL`, uma transação por lote.

Binário e JSONL descarregam o buffer e solicitam sincronização uma vez por lote: `fdatasync` em POSIX e `FlushFileBuffers` no Windows. SQLite confirma uma transação FULL-synchronous por lote. A durabilidade real ainda depende do filesystem, drivers, caches e hardware.

Os campos são sintéticos e numéricos. Nenhum dado pessoal, conteúdo de engenharia, documento ou caminho de usuário foi usado.

## 2. Validação automatizada

A execução mais recente do GitHub Actions terminou com sucesso nos dois ambientes. O JSON dos artefatos confirma os seguintes testes:

| Teste de recuperação/integridade | Ubuntu x64 | Windows x64 |
|---|---:|---:|
| Cauda binária truncada detectada | aprovado | aprovado |
| Corrupção binária detectada por CRC | aprovado | aprovado |
| Última linha JSONL incompleta detectada | aprovado | aprovado |
| SQLite: `PRAGMA integrity_check` | aprovado | aprovado |
| SQLite: truncamento de cópia detectado como corrupção | aprovado | aprovado |
| SQLite: rollback de transação não confirmada ao fechar conexão | aprovado | aprovado |
| SQLite: quatro threads/conexões concorrentes, 1.000 registros e sequências únicas | aprovado | aprovado |
| Recuperação normal dos 20.000 eventos nos três backends | aprovado | aprovado |

Os testes são controlados e sintéticos. O truncamento de uma cópia SQLite não simula falha física; fechar conexão com transação aberta não simula crash abrupto ou perda de energia. O teste concorrente cobre múltiplas conexões/threads no mesmo processo, não multiprocesso.

## 3. Resultados — Linux x64 / GCC 15.2

Carga: 20.000 eventos, lote 100.

| Backend | Bytes/evento | Eventos/s | Append p50 / p95 / p99 (µs) | Lote durável p50 / p95 / p99 (µs) |
|---|---:|---:|---:|---:|
| Binário | 52,00 | 185.201 | 1,052 / 1,072 / 1,512 | 373,682 / 524,857 / 1.414,571 |
| JSONL | 140,30 | 195.323 | 0,290 / 0,611 / 13,095 | 403,018 / 612,853 / 947,863 |
| SQLite WAL FULL | 28,672 | 184.471 | 0,541 / 0,621 / 2,465 | 403,439 / 508,016 / 1.360,720 |

## 4. Resultados — Windows x64 / MSVC 1952

Carga: 20.000 eventos, lote 100.

| Backend | Bytes/evento | Eventos/s | Append p50 / p95 / p99 (µs) | Lote durável p50 / p95 / p99 (µs) |
|---|---:|---:|---:|---:|
| Binário | 52,00 | 27.345 | 0,600 / 0,800 / 5,900 | 3.204,1 / 5.041,3 / 7.366,0 |
| JSONL | 140,30 | 26.916 | 0,400 / 1,000 / 6,800 | 3.348,7 / 5.155,1 / 7.385,6 |
| SQLite WAL FULL | 28,672 | 25.183 | 0,400 / 0,600 / 1,900 | 3.481,3 / 6.228,8 / 9.890,5 |

Todos os backends recuperaram 20.000 de 20.000 eventos em cada runner. Os números entre Linux e Windows não são comparação controlada de sistemas operacionais: os runners hospedados podem diferir em CPU, armazenamento, filesystem, virtualização, cache e carga concorrente.

## 5. Interpretação

1. **JSONL liderou throughput no runner Linux**, enquanto o binário liderou no Windows. O resultado reforça que não há um vencedor universal neste experimento.
2. **Binário ficou muito próximo de SQLite no Linux e liderou no Windows.** Seu formato fixo oferece controle e escrita sequencial, mas requer implementação rigorosa de versionamento, recuperação e evolução do schema.
3. **SQLite produziu o menor volume de dados por evento** nos dois runners: 28,672 bytes/evento, contra 52 bytes no binário e 140,3 no JSONL. Isso não mede o tamanho da biblioteca, o footprint do processo ou o custo de distribuição.
4. As latências de append e de sincronização por lote são distribuições separadas. Append não equivale a persistência durável; nenhuma delas é latência end-to-end da API do Runtime.
5. A sincronização por lote não comprova resistência a perda real de energia, defeito de hardware ou comportamento de todos os dispositivos de armazenamento.
6. CRC32 serve para detectar corrupção acidental neste protótipo; não fornece autenticação, assinatura nem proteção contra adulteração intencional.

## 6. Conclusão

**Não escolher ainda o journal definitivo.** O experimento mostra que os três candidatos são tecnicamente viáveis para investigação adicional, com trade-offs diferentes:

- **Binário append-only:** formato compacto e desempenho competitivo, mas exige maior responsabilidade de engenharia para schema, compatibilidade, recuperação e ferramentas de inspeção.
- **SQLite WAL:** menor volume de dados e semântica transacional madura; precisa de testes adicionais de integridade, corrupção, interrupção, concorrência, dependências e footprint no ambiente-alvo.
- **JSONL:** transparência e facilidade de inspeção/exportação; maior volume no workload medido e comportamento de desempenho variável entre runners.

Nenhum resultado autoriza declarar que um backend é o melhor para o Runtime em produção. Também não mede impacto sobre a aplicação hospedeira.


## 7. Teste concorrente SQLite — aprovado em CI

Foi adicionado um teste de concorrência com quatro threads e quatro conexões SQLite independentes no mesmo processo, WAL, `synchronous=FULL`, transações de 25 registros e 1.000 eventos no total. A verificação exige 1.000 linhas, 1.000 sequências distintas e `PRAGMA integrity_check = ok`.

A primeira execução do CI falhou na compilação porque a função de teste foi definida depois de seu primeiro uso sem declaração antecipada. O código foi corrigido com protótipo e vínculo explícito de `Threads::Threads` no CMake. A versão corrigida passou em Ubuntu x64 e Windows x64 no run 48799520182. Os dois artefatos confirmam 1.000 registros, 1.000 sequências únicas e integridade SQLite aprovada.

Este teste cobre múltiplas threads/conexões escritoras no mesmo processo para SQLite. Não valida concorrência multiprocesso, nem gravações concorrentes nos backends binário ou JSONL.

### Leitura simultânea durante escrita — validação pendente

Foi acrescentado um leitor SQLite read-only concorrente aos quatro escritores. O teste aguarda a inicialização do leitor, observa snapshots enquanto os escritores fazem commits e exige contagem monotônica e pelo menos um snapshot intermediário (mais que zero e menos que 1.000 registros). A primeira compilação dessa extensão falhou por declaração antecipada desatualizada; a assinatura foi corrigida. O CI da revisão corrigida está em andamento no run 48800305774. Nenhuma aprovação desse teste deve ser presumida até os dois jobs terminarem e os artefatos confirmarem o campo `concurrent_reader=true`.

## 8. Limitações ainda abertas

- Somente Linux x64 e Windows x64; x86 e Windows 7 ainda não foram testados.
- Não houve teste real de perda de energia, falha física, disco cheio, interrupção de escrita ou contenção multiprocesso.
- Os testes SQLite atuais são sintéticos e limitados: ainda faltam crash abrupto, interrupção durante commit, disco cheio, corrupção de páginas/WAL em diferentes pontos e recuperação em hardware/filesystems variados.
- Não foram medidos CPU, RAM, tamanho de executáveis, DLLs ou dependências.
- Não há Supervisor, IPC, Runtime integrado à ABI C, criptografia ou transmissão ao Manager.
- Os resultados vêm de runners GitHub Actions, não de PCs antigos da EGT.

## 9. Próxima etapa

A próxima rodada deve priorizar **concorrência multiprocesso, escrita concorrente nos formatos binário/JSONL e interrupções controladas**. Depois, medir CPU/RAM/footprint e ampliar a matriz para x86 e Windows 7 SP1. A seleção do backend só deve ocorrer após resultados reproduzíveis e critérios de aceitação previamente definidos.


## 10. Validação adicional — leitor e escritores concorrentes (run 48800305774)

**Commit de código testado:** `597577d8ba9339406a0ddc45f24fdcfabfcf1ac4`.  
**Resultado:** Ubuntu x64 e Windows x64 — ambos os jobs concluídos com sucesso. Os artefatos dos dois runners confirmam `concurrent_writers=true` e `concurrent_reader=true`, além de integridade SQLite aprovada e recuperação dos 20.000 eventos em cada backend.

O teste inicia uma conexão SQLite read-only junto a quatro conexões escritoras. O leitor observa snapshots durante os commits; o teste exige contagem monotônica e pelo menos um snapshot intermediário (maior que zero e menor que 1.000). Os escritores geram 1.000 registros no total, verificando 1.000 sequências únicas e `PRAGMA integrity_check`.

### Resultados do benchmark nessa execução

| Plataforma / backend | Eventos/s | Bytes/evento | Append p50 / p95 / p99 (µs) | Lote durável p50 / p95 / p99 (µs) |
|---|---:|---:|---:|---:|
| Ubuntu — binário | 186.952 | 52,00 | 0,861 / 0,881 / 1,022 | 322,573 / 1.027,307 / 1.564,556 |
| Ubuntu — JSONL | 167.439 | 140,30 | 0,221 / 0,401 / 8,983 | 349,132 / 1.182,045 / 1.568,431 |
| Ubuntu — SQLite WAL FULL | 38.579 | 28,672 | 0,370 / 0,461 / 1,853 | 352,237 / 1.327,988 / 2.291,502 |
| Windows — binário | 23.281 | 52,00 | 0,7 / 0,9 / 10,4 | 3.823,3 / 6.039,3 / 9.388,5 |
| Windows — JSONL | 22.095 | 140,30 | 0,6 / 1,2 / 10,8 | 3.810,5 / 5.824,9 / 8.147,6 |
| Windows — SQLite WAL FULL | 22.711 | 28,672 | 0,5 / 0,9 / 3,1 | 3.877,2 / 6.507,5 / 8.416,5 |

**Importante:** esta execução teve carga/condições de runner diferentes das execuções anteriores. Não comparar diretamente as taxas de execuções distintas como se fossem uma medição controlada. Os dados servem para registrar o resultado daquele run e validar que os testes automatizados passaram. O artefato Windows foi baixado e inspecionado; o artefato Ubuntu também confirma os mesmos indicadores booleanos.

### Conclusão atualizada

A concorrência leitor-escritor SQLite está aprovada em Linux x64 e Windows x64, dentro do escopo de múltiplas threads/conexões no mesmo processo. Ainda não há validação multiprocesso. Os testes de escrita concorrente dos backends binário e JSONL também não foram implementados. Nenhum backend foi selecionado.
