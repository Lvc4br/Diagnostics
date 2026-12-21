# Journal prototype — instruções

Este diretório contém uma prova de conceito de formato, não o journal definitivo do Runtime.

## Executar

Requer Python 3.10+ (somente biblioteca padrão):

```powershell
python experiments/journal/benchmark.py --events 20000 --batch 100 --output journal-results.json
python -m unittest discover -s tests/journal -v
```

## Backends comparados

- `binary_append_only`: frames de tamanho fixo, versão, sequência e CRC32 para detecção de corrupção acidental.
- `jsonl`: um evento JSON por linha.
- `sqlite_wal_full`: SQLite em WAL, synchronous=FULL, transações em lotes.

Os três usam os mesmos campos sintéticos inteiros. Não há mensagens livres, nomes de usuário, caminhos, documentos ou dados de engenharia.

## Como interpretar

- Escrita e fsync são agrupados por lote para binário/JSONL; SQLite confirma uma transação por lote.
- A latência apresentada é tempo médio amortizado por evento dentro do lote, não uma distribuição de latência individual.
- Bytes/evento considera o arquivo final (e sidecars SQLite remanescentes após checkpoint e fechamento).
- A recuperação verifica contagem, sequência e corrupção/truncamento final no formato binário.
- O teste não simula perda de energia real, falhas de controladora, cache volátil, concorrência entre processos, contenção, Supervisor, criptografia ou política de cotas.
- O CRC32 detecta corrupção acidental; não autentica o conteúdo e não protege contra adulteração intencional.
- O protótipo foi escrito em Python. Seus números não devem ser usados para estimar desempenho, footprint ou latência de uma DLL C/C++.

## Critérios para a etapa seguinte

1. Revisar os resultados brutos dos runners Windows e Linux.
2. Repetir com mais de um tamanho de lote e volume de eventos.
3. Implementar versões C/C++ nativas dos mesmos três backends.
4. Medir p50/p95/p99 real por evento, CPU, memória, footprint, bytes/evento e recuperação.
5. Injetar truncamento em todas as posições de frame, corrupção interna, falhas de escrita e encerramento abrupto.
6. Definir e testar política de durabilidade, rotação, cotas, concorrência e recuperação antes de selecionar o formato.

O frame binário deste protótipo é experimental e não constitui compromisso de compatibilidade.
