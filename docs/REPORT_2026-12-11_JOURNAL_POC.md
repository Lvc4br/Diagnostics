# Relatório — protótipo comparativo do journal local

**Data:** 2026-12-11  
**Estado:** primeira execução concluída em runners GitHub Actions Linux e Windows.  
**Classificação:** experimento exploratório em Python; não representa desempenho do Runtime C/C++.

## 1. Escopo executado

Foram processados 10.000 eventos sintéticos, com lote de 100, em três backends:
- binário append-only com frame fixo, sequência e CRC32;
- JSONL;
- SQLite WAL com `synchronous=FULL`.

Os campos são apenas inteiros allowlisted: sequência, timestamp sintético, código de evento, severidade, código de operação, resultado e duração. Nenhum dado de usuário, caminho, documento, tabela ou engenharia foi usado.

Os testes verificaram escrita, leitura/recuperação, contagem de eventos e detecção de truncamento da cauda binária.

## 2. Resultados brutos observados

### Linux — GitHub Actions ubuntu-latest

| Backend | Eventos recuperados | Bytes/evento | Tempo de escrita | Eventos/s |
|---|---:|---:|---:|---:|
| Binário append-only | 10.000/10.000 | 52,00 | 0,080532 s | 124.174 |
| JSONL | 10.000/10.000 | 139,74 | 0,125290 s | 79.815 |
| SQLite WAL FULL | 10.000/10.000 | 29,08 | 0,083454 s | 119.826 |

### Windows — GitHub Actions windows-latest

| Backend | Eventos recuperados | Bytes/evento | Tempo de escrita | Eventos/s |
|---|---:|---:|---:|---:|
| Binário append-only | 10.000/10.000 | 52,00 | 0,661028 s | 15.128 |
| JSONL | 10.000/10.000 | 139,74 | 0,716991 s | 13.947 |
| SQLite WAL FULL | 10.000/10.000 | 29,08 | 0,646101 s | 15.477 |

### Integridade

- Todos os três backends recuperaram os 10.000 eventos completos nos dois runners.
- O teste de truncamento retirou parte do último frame binário; a recuperação preservou 999 de 1.000 eventos e identificou a cauda danificada.
- Testes unitários de round-trip binário, truncamento, CRC32 e JSONL passaram nos dois sistemas.

## 3. Leitura técnica — sem extrapolar os dados

1. **SQLite apresentou menor tamanho final neste experimento**: 29,08 bytes/evento contra 52,00 do frame binário e 139,74 do JSONL. Isso não prova que SQLite terá menor footprint de DLL ou menor custo em um Runtime incorporado.
2. **Binário e SQLite ficaram próximos em throughput** nos dois runners. No Linux, binário ficou ligeiramente à frente; no Windows, SQLite ficou ligeiramente à frente. A diferença é pequena e não sustenta escolha definitiva.
3. **JSONL foi maior e mais lento** neste workload, mas continua útil para exportação e inspeção humana.
4. O runner Windows teve throughput muito inferior ao Linux. Não comparar esses números como se fossem diferenças intrínsecas dos formatos: hardware virtual, filesystem, cache, antivírus, virtualização e ambiente do runner podem divergir.
5. A latência p95/p99 apresentada pelo script é amortizada por lote; não é latência individual por evento. Não deve ser usada para estabelecer SLO.
6. O experimento sincroniza dados em lotes. Não representa fsync por evento, perda real de energia, falha de hardware, concorrência multiprocesso, Supervisor ou pressão de disco.
7. CRC32 detecta corrupção acidental; não autentica nem protege contra adulteração intencional.

## 4. Conclusão provisória

**Não selecionar ainda o backend definitivo.**

- Manter binário append-only como candidato pela simplicidade de escrita sequencial e controle de formato.
- Manter SQLite como candidato forte: teve menor tamanho de dados e throughput semelhante neste teste, com benefícios de transação e consulta.
- Manter JSONL para exportação/debug, não como primeira opção de journal primário de alto volume.

O resultado mais importante é que SQLite não pode ser descartado por suposto tamanho/custo sem benchmark: nesta prova, ele foi competitivo e gerou menos bytes por evento.

## 5. Próxima prova obrigatória — C/C++ nativo

Implementar os mesmos três backends em código nativo, com:
- mesmo schema lógico, mesma carga e mesmo número de eventos;
- builds x86/x64 e compiladores candidatos;
- escrita em lote e por evento, com políticas de durabilidade equivalentes explicitadas;
- latência individual p50/p95/p99, throughput, CPU, memória e tamanho de artefatos/dependências;
- teste de concorrência entre threads e processos;
- interrupção abrupta, falha de escrita, disco cheio, corrupção em cada posição de frame e recuperação;
- teste de compatibilidade em Windows 7 SP1, 10 e 11;
- registro de hardware, SO, filesystem, compilador, flags, configuração e artefatos brutos.

Somente após essa etapa deve ser escolhida a persistência do Runtime. Nenhum número deste relatório deve ser apresentado como desempenho da DLL final.
