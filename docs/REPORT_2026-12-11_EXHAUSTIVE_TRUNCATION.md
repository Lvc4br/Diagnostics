# Validação exaustiva de truncamento — journal nativo

**Data:** 2026-12-11  
**Branch:** `experiment/native-journal-multiprocess`  
**Workflow run:** [48825070155](https://github.com/Lvc4br/Diagnostics/actions/runs/48825070155)  
**Commits:** código `f3dd2bb`; workflow `e0908c4`  
**Classificação:** teste experimental do POC C++17; não é o Runtime e não seleciona backend.

## Resultado

Ubuntu x64/GCC 15.2 e Windows x64/MSVC 1952 concluíram com sucesso: instalação/configuração, compilação, execução dos testes e validação do JSON dos artefatos. Os dois artefatos foram baixados e inspecionados.

| Verificação | Ubuntu x64 | Windows x64 |
|---|---:|---:|
| Teste exaustivo de truncamento binário | aprovado | aprovado |
| Posições binárias testadas | 52 | 52 |
| Teste exaustivo de truncamento JSONL | aprovado | aprovado |
| Posições JSONL testadas | 134 | 134 |
| Todos os eventos anteriores recuperados | aprovado | aprovado |
| Demais testes de lock, falha de I/O e SQLite preservados | aprovado | aprovado |
| 20.000 eventos recuperados em cada backend | aprovado | aprovado |

Artefatos:
- Ubuntu: `native-journal-results-ubuntu`, ID `16543983877`, SHA-256 `c5928733e779941c4c29a1981bcfa266eae0deae983403952fde2a571eb6067f`.
- Windows: `native-journal-results-windows`, ID `16543409518`, SHA-256 `9391fa4a83e554c3d99a490a01919e87f7dafcc4a265a79ed00bbf4f53b2bc70`.

## Método

Para cada formato, o teste cria um primeiro registro completo e depois percorre cada prefixo possível do segundo registro:
- Binário: prefixos de 0 até 51 bytes do segundo frame, cobrindo as 52 posições.
- JSONL: prefixos de 0 até 133 bytes da segunda linha, cobrindo as 134 posições.

Em cada posição, a recuperação deve manter exatamente o primeiro registro completo. Prefixo vazio representa EOF limpo; qualquer prefixo positivo deve ser identificado como cauda danificada/incompleta. O teste falha se a recuperação perder o registro completo anterior, aceitar registro parcial ou classificar incorretamente o EOF limpo.

## Interpretação e limites

O resultado aumenta a cobertura determinística de recuperação de cauda e mostra que os validadores preservam o registro completo anterior para todas as posições testadas, nos dois runners. Não equivale a desligamento físico, perda de energia, defeito de mídia, falha real de cache/controlador ou teste de todos os filesystems. Também não demonstra atomicidade de lote, durabilidade universal, nem comportamento em SMB/NFS.

A matriz continua limitada a Linux/Ubuntu x64 e Windows x64 em runners GitHub Actions. Windows 7 SP1, x86, hardware antigo da EGT, disco cheio real, falha real de sincronização e integração Runtime/Supervisor ainda não foram validados.

## Decisão

**Nenhum backend foi escolhido.** SQLite permanece forte em transações e menor volume; binário permanece compacto, mas exige mais engenharia de formato/recuperação; JSONL permanece mais inspecionável, com maior volume. A decisão depende de testes no ambiente-alvo, footprint, recursos, compatibilidade e requisitos operacionais do Runtime.

Próximas lacunas prioritárias: interrupção realista em diferentes pontos de gravação/commit, recuperação após reinício e reconciliação Runtime–Supervisor; depois x86/Windows 7 SP1 e medições de CPU, RAM, tamanho e latência em hardware representativo da EGT.
