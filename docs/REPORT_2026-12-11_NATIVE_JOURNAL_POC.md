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


## 11. Validação multiprocesso SQLite — aprovada (run 48810272826)

**Commit:** `32b55ea4bd405dbe8f7651b1ccb3c2f24a59f8ef`.  
**CI:** Ubuntu x64/GCC e Windows x64/MSVC — ambos concluídos com sucesso.  
**Artefatos:** `native-journal-results-ubuntu` e `native-journal-results-windows`.

O teste inicia quatro processos filhos independentes, cada um com sua própria conexão SQLite, gravando 250 registros (1.000 no total), em transações de 25 registros, com WAL, `synchronous=FULL` e busy timeout. Ao final, exige 1.000 registros, 1.000 sequências únicas e `PRAGMA integrity_check = ok`.

A primeira tentativa no Windows falhou ao iniciar os processos filhos usando `std::system`, por incompatibilidade no tratamento de aspas/caminhos. A implementação foi corrigida para usar `CreateProcessW` no Windows, mantendo o mecanismo POSIX/Linux separado. A nova execução passou nos dois ambientes.

| Critério | Ubuntu x64 | Windows x64 |
|---|---:|---:|
| Quatro processos independentes | aprovado | aprovado |
| 1.000 registros confirmados | aprovado | aprovado |
| 1.000 sequências únicas | aprovado | aprovado |
| Integridade SQLite | aprovado | aprovado |
| Leitor concorrente no mesmo processo | aprovado | aprovado |
| Quatro escritores concorrentes no mesmo processo | aprovado | aprovado |
| Recuperação de 20.000 eventos nos três backends | aprovado | aprovado |

### Métricas do benchmark no run 48810272826

| Plataforma / backend | Eventos/s | Bytes/evento | Append p50 / p95 / p99 (µs) | Lote durável p50 / p95 / p99 (µs) |
|---|---:|---:|---:|---:|
| Ubuntu — binário | 226.118 | 52,00 | 0,865 / 0,918 / 1,167 | 322,571 / 496,395 / 934,330 |
| Ubuntu — JSONL | 223.628 | 140,30 | 0,264 / 0,421 / 6,878 | 302,530 / 552,757 / 1.045,831 |
| Ubuntu — SQLite WAL FULL | 209.439 | 28,672 | 0,923 / 1,073 / 3,723 | 323,331 / 574,971 / 837,748 |
| Windows — binário | 30.586 | 52,00 | 0,500 / 0,700 / 4,600 | 2.913,0 / 4.440,4 / 8.960,2 |
| Windows — JSONL | 29.885 | 140,30 | 0,400 / 0,800 / 4,900 | 3.047,4 / 4.431,0 / 5.784,0 |
| Windows — SQLite WAL FULL | 29.166 | 28,672 | 0,300 / 0,500 / 2,100 | 3.017,5 / 4.615,3 / 6.520,0 |

Essas métricas pertencem a esta execução específica. Não comparar diretamente com runs anteriores como se fossem medições controladas; os runners e as condições de carga podem variar. O objetivo principal deste run foi validar o teste multiprocesso.

### Limites da conclusão

A aprovação demonstra que o SQLite WAL suportou este teste de quatro processos escritores concorrentes, em um único host de CI, nas versões de sistema e biblioteca usadas pelos runners. Não prova coordenação entre máquinas, comportamento em compartilhamentos de rede, resistência a falha de energia, crash em qualquer ponto de commit, disco cheio, falha física, nem desempenho em PCs antigos da EGT.

Os testes multiprocesso abrangem somente SQLite. Os formatos binário e JSONL ainda não possuem protocolo de locking/serialização multiprocesso testado. Não se deve permitir que múltiplos processos gravem nesses arquivos sem definir e validar um mecanismo explícito de coordenação.

**Conclusão:** SQLite passa a ter evidência positiva de concorrência multiprocesso em Windows x64 e Ubuntu x64, dentro do escopo acima. Isso fortalece sua candidatura, mas não decide o backend final do Diagnostics Runtime.


## 12. Validação multiprocesso dos journals binário e JSONL — aprovada (run 48815952673)

**Commit testado:** `13921ea63dd567045a3c2fc5e1cfa59c06b6714b`.  
**CI:** Ubuntu x64/GCC e Windows x64/MSVC — ambos os jobs concluídos com sucesso.  
**Artefatos:** Ubuntu `16538351797`; Windows `16539735880`.

A implementação experimental usa um arquivo sidecar estável por journal e mantém o bloqueio exclusivo durante abertura, gravação do lote e sincronização durável:
- Windows: `LockFileEx` / `UnlockFileEx`.
- Linux: `flock`.

Para cada formato (binário e JSONL), quatro processos independentes gravaram 250 registros cada, em lotes de 25. Os artefatos dos dois runners confirmam:

| Verificação | Ubuntu x64 | Windows x64 |
|---|---:|---:|
| Quatro processos por formato | aprovado | aprovado |
| Binário: 1.000 registros e recuperação completa | aprovado | aprovado |
| JSONL: 1.000 registros e recuperação completa | aprovado | aprovado |
| Sequências esperadas, sem duplicação ou lacunas | aprovado | aprovado |
| SQLite: testes anteriores de concorrência e integridade | aprovado | aprovado |
| Recuperação dos 20.000 eventos nos três backends | aprovado | aprovado |

Os campos booleanos `binary_multiprocess`, `binary_recovery_complete`, `jsonl_multiprocess` e `jsonl_recovery_complete` foram `true` nos dois artefatos. Os testes SQLite existentes também permaneceram aprovados.

### O que este resultado demonstra

Os processos cooperantes conseguiram serializar lotes no mesmo host, usando os mecanismos de bloqueio nativos de cada sistema. O bloqueio foi mantido até a sincronização solicitada pelo sistema operacional. Isso demonstra viabilidade técnica inicial do protocolo para Linux x64 e Windows x64 em runners de CI.

### Limites e correção pendente identificada na revisão

- O teste atual termina os processos escritores normalmente; **a liberação do bloqueio após encerramento forçado ainda não foi testada**.
- Timeout de contenção ainda não possui teste automatizado dedicado.
- Não há garantia para SMB/NFS, compartilhamentos de rede, múltiplas máquinas, falha de energia ou todos os pontos de crash.
- A revisão do validador JSONL identificou que ele ainda precisa rejeitar explicitamente um último registro sem newline. O teste de escrita atual só gera linhas completas; portanto, a aprovação multiprocesso não valida esse caso de recuperação.
- A validação de recuperação após truncamento/corrupção dos journals concorrentes deve ser adicionada separadamente.

### Próxima etapa

Antes de ampliar a carga ou considerar esse protocolo para o Runtime:
1. corrigir e testar a detecção de linha JSONL final incompleta;
2. testar truncamento de frame binário após gravação multiprocesso;
3. encerrar forçadamente um escritor enquanto mantém o lock e verificar que outro processo consegue prosseguir;
4. testar timeout de aquisição e garantir que o erro não deixa o journal em estado inconsistente.

**Conclusão:** a escrita multiprocesso binária e JSONL passa no teste básico de quatro processos, 1.000 registros por formato, em Ubuntu x64 e Windows x64. É uma aprovação restrita do POC, não uma decisão de backend nem uma garantia de durabilidade em produção.


## 13. Encerramento forçado durante posse do lock — aprovado (run 48819395760)

**Commit testado:** `b1e8a50f4de09932b940f66b80b022447eff4c42`.  
**CI:** Ubuntu x64/GCC e Windows x64/MSVC — ambos os jobs concluídos com sucesso.  
**Artefatos:** Ubuntu `16541100237`; Windows `16541045271`.

O teste inicia um processo filho que adquire o lock sidecar do journal e sinaliza que está pronto. O processo pai então encerra o filho abruptamente (`SIGKILL` no Linux; `TerminateProcess` no Windows), aguarda seu término e inicia outro escritor sobre o mesmo journal. O teste exige que o novo escritor consiga adquirir o lock e que o registro gravado seja recuperado integralmente.

Os dois artefatos confirmam os quatro indicadores:

| Verificação | Ubuntu x64 | Windows x64 |
|---|---:|---:|
| Binário: encerramento forçado libera lock | aprovado | aprovado |
| JSONL: encerramento forçado libera lock | aprovado | aprovado |
| Binário/JSONL: testes multiprocesso anteriores | aprovado | aprovado |
| JSONL: cauda sem newline detectada | aprovado | aprovado |
| SQLite: concorrência multiprocesso e integridade | aprovado | aprovado |
| Recuperação de 20.000 eventos nos três backends | aprovado | aprovado |

Campos confirmados como `true` nos dois artefatos: `binary_forced_termination_releases_lock`, `jsonl_forced_termination_releases_lock`, `binary_multiprocess`, `jsonl_multiprocess`, `jsonl_incomplete_tail_detected`, `concurrent_processes` e `integrity_check`.

### Interpretação e limites

O resultado demonstra que, nestes testes locais de mesmo host, o sistema operacional libera o bloqueio exclusivo quando o processo proprietário é encerrado abruptamente, permitindo que outro processo prossiga. Não demonstra que um lote parcialmente gravado seja atomicamente revertido, nem simula perda de energia, falha física, cache de dispositivo, corrupção em qualquer ponto da sincronização ou filesystem de rede. O protocolo ainda depende de todos os escritores cooperarem com o mesmo arquivo sidecar estável.

### Próxima etapa

Implementar teste de timeout limitado para aquisição do lock, com processo proprietário bloqueando o journal, prazo máximo verificável e limpeza/watchdog para impedir jobs presos. Depois, testar falhas controladas de escrita e sincronização e a preservação/retenção dos eventos pendentes. Nenhum backend foi selecionado.


## 14. Timeout limitado de aquisição do lock — aprovado (run 48821147812)

**Commit testado:** `54cee96593a72be6bffbede930fb8bbdc488645c`.  
**CI:** Ubuntu x64/GCC e Windows x64/MSVC — ambos concluídos com sucesso.  
**Artefatos:** Ubuntu `16542456403`; Windows `16541881870`.

Com um processo filho mantendo o lock exclusivo e sinalizando que está pronto, o processo de teste tenta adquirir o mesmo lock sem bloqueio do sistema operacional, repetindo tentativas até o prazo configurado de 250 ms. A aquisição deve falhar enquanto o proprietário mantiver o lock; a duração medida precisa ficar entre 200 ms e 1.500 ms. Em seguida, o processo proprietário é encerrado e o teste confirma a liberação do lock.

Os dois artefatos confirmam como `true`:
- `binary_lock_timeout_bounded`
- `jsonl_lock_timeout_bounded`
- `binary_forced_termination_releases_lock`
- `jsonl_forced_termination_releases_lock`

Os testes anteriores de escrita multiprocesso, recuperação e detecção de cauda JSONL incompleta também permaneceram aprovados.

**Interpretação:** a POC demonstra que o caminho de teste não espera indefinidamente e que o lock é liberado após a morte do processo proprietário. A tolerância de medição é ampla para absorver variações de agendamento da CI; isto não é ainda uma especificação de timeout do Runtime em produção. A implementação final deverá definir prazo, política de retry, cancelamento, comportamento de fila e resultado observável sem bloquear a aplicação hospedeira.

**Limites:** mesmo-host, filesystem local e locks cooperativos; não cobre SMB/NFS, perda de energia, atomicidade de lotes parciais nem falhas físicas do dispositivo.

### Próxima etapa

Adicionar falhas de escrita e sincronização controladas por uma camada de I/O injetável de teste, sem encher o disco dos runners. O teste deve distinguir bytes aceitos, bytes gravados, dados sincronizados e dados recuperáveis após reabertura. Não escolher backend com base apenas nesta POC.


## 15. Falhas controladas de I/O — aprovadas no POC (run 48821951146)

**Commit testado:** `8729a30d6c0f2e344050158046c55ff8b01a03e6`.  
**CI:** Ubuntu x64/GCC 15.2 e Windows x64/MSVC 1952 — ambos concluídos com sucesso.  
**Artefatos:** Ubuntu `16544036262`; Windows `16543216953`.

Os dois artefatos confirmam os três indicadores novos como `true`:

| Cenário | Ubuntu x64 | Windows x64 |
|---|---:|---:|
| Falha de escrita detectada | aprovado | aprovado |
| Registro binário parcial: registro anterior recuperado e cauda danificada identificada | aprovado | aprovado |
| Falha de sincronização: sucesso durável não confirmado | aprovado | aprovado |

### O que foi exercitado

1. **Falha de escrita:** tentativa de gravar em diretório pai inexistente; o erro de abertura/escrita é detectado.
2. **Registro parcial:** grava-se um frame binário completo e apenas 17 bytes do frame seguinte. Após reabertura, o registro completo é recuperado e a cauda incompleta é identificada.
3. **Falha de sync:** um registro é escrito e o buffer de usuário é descarregado; uma falha determinística é injetada na função de sincronização. O teste exige que o caminho não declare sucesso durável, embora a leitura imediata ainda encontre o registro no ambiente de teste.

### Limites importantes

Estes são testes controlados de falha, não simulações completas de falhas físicas:
- a falha de escrita não é disco cheio; é uma falha previsível de abertura/escrita causada por diretório inexistente;
- o registro parcial é uma gravação curta simulada deliberadamente, não interrupção elétrica durante uma chamada real do sistema;
- a falha de sync usa um ponto de injeção determinístico, não uma falha real retornada por `FlushFileBuffers` ou `fdatasync`;
- a leitura imediata após a falha de sync não prova persistência após queda de energia;
- o teste não valida recuperação de lote parcial para JSONL neste novo cenário, nem cobre todos os pontos de interrupção.

### Distinções de estado que permanecem obrigatórias

O Runtime não pode confundir:
- evento aceito pela API;
- bytes escritos no buffer/processo;
- bytes sincronizados conforme o mecanismo solicitado;
- evento recuperável após reabertura;
- cópia independente confirmada pelo Supervisor.

Uma falha de sincronização não pode ser reportada como persistência confirmada. Um registro parcial não pode ser promovido a evento íntegro. A evidência deve registrar a falha e preservar os registros completos anteriores.

**Conclusão:** os três cenários de falha controlada passaram nos dois sistemas. A evidência melhora a validação de erro de I/O e recuperação básica, mas não prova durabilidade diante de falha real de hardware/energia nem define o backend definitivo.

### Próxima etapa

Evoluir a abstração de I/O para injetar resultados de escrita curta, erro de escrita e erro de sincronização em pontos definidos; adicionar testes equivalentes para JSONL e interrupção em diferentes posições do lote; depois avaliar disco cheio de forma segura e reproduzível, sem consumir o disco do runner. Em paralelo, especificar como Runtime e Supervisor reconciliam aceito, escrito, sincronizado e confirmado.


## 16. Falhas controladas de I/O em JSONL — aprovadas (run 48823652030)

**Commit testado:** `a092fcd8f1e8cc7205991959df45b47ea17fc9ed`.  
**CI:** Ubuntu x64/GCC 15.2 e Windows x64/MSVC 1952 — ambos os jobs concluídos com sucesso.  
**Execução:** [GitHub Actions run 48823652030](https://github.com/Lvc4br/Diagnostics/actions/runs/48823652030).  
**Artefatos:** Ubuntu `16543679356`; Windows `16544480107`.

A revisão ampliou os testes de falha controlada para o formato JSONL, complementando os cenários binários já existentes. Os dois artefatos foram baixados e inspecionados; ambos confirmam os indicadores abaixo como `true`:

| Cenário | Ubuntu x64 | Windows x64 |
|---|---:|---:|
| Falha de escrita detectada | aprovado | aprovado |
| Frame binário parcial: registro anterior recuperado | aprovado | aprovado |
| Falha de sync binária: sucesso durável não confirmado | aprovado | aprovado |
| Linha JSONL parcial: linha anterior recuperada e cauda incompleta detectada | aprovado | aprovado |
| Falha de sync JSONL: sucesso durável não confirmado | aprovado | aprovado |
| Escrita multiprocesso binária e recuperação completa | aprovado | aprovado |
| Escrita multiprocesso JSONL e recuperação completa | aprovado | aprovado |
| Encerramento forçado libera lock binário e JSONL | aprovado | aprovado |
| Timeout limitado de lock binário e JSONL | aprovado | aprovado |
| SQLite: integridade, concorrência e rollback | aprovado | aprovado |
| Recuperação dos 20.000 eventos nos três backends | aprovado | aprovado |

Novos campos verificados nos dois artefatos:
- `jsonl_partial_record_recovered=true`
- `jsonl_sync_failure_not_confirmed=true`

### O que foi exercitado no JSONL

1. **Linha parcial:** o teste grava uma linha JSONL completa e apenas 19 bytes da linha seguinte, sem o terminador newline. Ao reabrir, exige recuperação da linha completa anterior e detecção da cauda incompleta.
2. **Falha de sincronização:** grava uma linha JSONL completa, descarrega o buffer de usuário e injeta falha determinística na etapa de sync. O teste exige que o código não declare sucesso durável, mesmo que a leitura imediata encontre a linha no ambiente de teste.

### Correção de CI durante a implementação

A primeira revisão dos testes JSONL adicionou as asserções do workflow, mas não publicou os dois novos indicadores no JSON de saída. Por isso, a leitura do artefato falhou com chave ausente nos dois sistemas; não foi uma falha observada na lógica de recuperação. O commit `a092fcd` corrigiu a serialização dos indicadores. A execução subsequente passou em ambos os sistemas e os dois artefatos confirmaram os valores esperados.

### Limites

- A linha parcial é uma gravação curta simulada, não uma queda real de energia ou encerramento do processo no meio de uma chamada real do sistema.
- A falha de sync continua sendo injetada por hook de teste; não é uma falha real retornada pelo sistema operacional.
- A leitura imediata após falha de sync não prova sobrevivência a perda de energia.
- A falha de escrita segue sendo abertura/escrita em diretório pai inexistente, não disco cheio.
- Os resultados são de runners de CI em mesmo host/filesystem local; não cobrem SMB/NFS, múltiplas máquinas, hardware antigo da EGT ou todas as posições possíveis de interrupção.

**Conclusão:** os testes controlados de escrita parcial e sync falho agora cobrem tanto binário quanto JSONL, com aprovação em Ubuntu x64 e Windows x64. Isso melhora a evidência de recuperação básica e de não confirmação indevida de durabilidade. Não demonstra durabilidade contra falha física/energia, não mede impacto sobre a aplicação hospedeira e não seleciona o backend definitivo do Runtime.

### Próxima etapa

Avançar para testes de interrupção em pontos adicionais do lote e validação de recuperação/reconciliação após reinício, mantendo separados os estados aceito, escrito, sincronizado, recuperável e confirmado pelo Supervisor. Depois, ampliar para x86 e Windows 7 SP1, medir CPU/RAM/footprint e validar em hardware representativo dos PCs antigos da EGT.