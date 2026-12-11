# Relatório — protótipo nativo comparativo do journal local

**Data:** 2026-12-11  
**Branch:** `experiment/native-journal-benchmark`  
**Commit validado:** `d47310a527c09b64567c6dc722a7569c9f23f1c8`  
**CI:** execução `48798748716` — Ubuntu x64 e Windows x64: sucesso.  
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

| Teste de recuperação | Ubuntu x64 | Windows x64 |
|---|---:|---:|
| Cauda binária truncada detectada | aprovado | aprovado |
| Corrupção binária detectada por CRC | aprovado | aprovado |
| Última linha JSONL incompleta detectada | aprovado | aprovado |
| Recuperação normal dos 20.000 eventos nos três backends | aprovado | aprovado |

Os testes de falha binária e JSONL verificam a preservação do prefixo completo anterior ao dano. **SQLite ainda não possui campanha equivalente de corrupção/interrupção**: sua recuperação neste experimento é validada pela contagem de linhas/eventos, não por injeção de corrupção.

## 3. Resultados — Linux x64 / GCC 15.2

Carga: 20.000 eventos, lote 100.

| Backend | Bytes/evento | Eventos/s | Append p50 / p95 / p99 (µs) | Lote durável p50 / p95 / p99 (µs) |
|---|---:|---:|---:|---:|
| Binário | 52,00 | 384.050 | 0,775 / 0,797 / 1,004 | 171,005 / 194,580 / 232,693 |
| JSONL | 140,30 | 495.881 | 0,195 / 0,249 / 3,743 | 167,210 / 202,824 / 239,616 |
| SQLite WAL FULL | 28,672 | 438.119 | 0,352 / 0,428 / 0,815 | 176,553 / 205,797 / 257,990 |

## 4. Resultados — Windows x64 / MSVC 1952

Carga: 20.000 eventos, lote 100.

| Backend | Bytes/evento | Eventos/s | Append p50 / p95 / p99 (µs) | Lote durável p50 / p95 / p99 (µs) |
|---|---:|---:|---:|---:|
| Binário | 52,00 | 29.049 | 0,600 / 0,700 / 3,700 | 3.183,9 / 4.601,5 / 6.549,9 |
| JSONL | 140,30 | 26.764 | 0,400 / 0,700 / 4,500 | 3.354,5 / 4.898,2 / 7.519,2 |
| SQLite WAL FULL | 28,672 | 27.154 | 0,300 / 0,400 / 1,200 | 3.398,9 / 5.006,7 / 6.875,1 |

Todos os backends recuperaram 20.000 de 20.000 eventos em cada runner. Os números entre Linux e Windows não são comparação controlada de sistemas operacionais: os runners hospedados podem diferir em CPU, armazenamento, filesystem, virtualização, cache e carga concorrente.

## 5. Interpretação

1. **JSONL liderou throughput no runner Linux**, mas não no Windows. Isso impede uma conclusão simples de que um formato é sempre mais rápido.
2. **Binário teve o maior throughput no runner Windows** e ficou próximo dos demais no Linux. Seu formato fixo oferece controle e escrita sequencial, mas requer implementação rigorosa de versionamento, recuperação e evolução do schema.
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


## 7. Teste concorrente SQLite — em validação

Foi adicionado um teste de concorrência com quatro threads e quatro conexões SQLite independentes no mesmo processo, WAL, `synchronous=FULL`, transações de 25 registros e 1.000 eventos no total. A verificação exige 1.000 linhas, 1.000 sequências distintas e `PRAGMA integrity_check = ok`.

A primeira execução do CI falhou na compilação porque a função de teste foi definida depois de seu primeiro uso sem declaração antecipada. O código foi corrigido com protótipo e vínculo explícito de `Threads::Threads` no CMake. A versão corrigida passou no Ubuntu x64 no run 48799520182; o artefato confirma 1.000 registros, 1.000 sequências únicas e integridade SQLite aprovada. A validação equivalente no Windows ainda está em andamento, portanto a aprovação multiplataforma permanece pendente.

Este teste cobre apenas múltiplas threads/conexões no mesmo processo para SQLite. Não valida concorrência multiprocesso, nem gravações concorrentes nos backends binário ou JSONL.

## 8. Limitações ainda abertas

- Somente Linux x64 e Windows x64; x86 e Windows 7 ainda não foram testados.
- Não houve teste real de perda de energia, falha física, disco cheio, interrupção de escrita ou contenção multiprocesso.
- Os testes SQLite atuais são sintéticos e limitados: ainda faltam crash abrupto, interrupção durante commit, disco cheio, corrupção de páginas/WAL em diferentes pontos e recuperação em hardware/filesystems variados.
- Não foram medidos CPU, RAM, tamanho de executáveis, DLLs ou dependências.
- Não há Supervisor, IPC, Runtime integrado à ABI C, criptografia ou transmissão ao Manager.
- Os resultados vêm de runners GitHub Actions, não de PCs antigos da EGT.

## 9. Próxima etapa

A próxima rodada deve priorizar **integridade e recuperação do SQLite**, seguida por concorrência e interrupções controladas. Depois, medir CPU/RAM/footprint e ampliar a matriz para x86 e Windows 7 SP1. A seleção do backend só deve ocorrer após resultados reproduzíveis e critérios de aceitação previamente definidos.
