# Registro de decisões — Diagnostics

Este documento diferencia requisitos confirmados, direções preferidas e decisões ainda pendentes. Uma proposta não se torna decisão apenas por aparecer nesta lista.

## 1. Requisitos confirmados pelo responsável do produto

| Tema | Diretriz confirmada |
|---|---|
| Nome | Diagnostics |
| Repositório | Um único repositório/produto |
| Primeira entrega | Runtime |
| Etapa futura | Manager, no mesmo repositório |
| Objetivo | Diagnóstico e reconstrução do processo, não apenas mensagens de erro |
| Histórico | Pelo menos cinco eventos relevantes anteriores à falha, sem limitar o histórico total |
| Eventos posteriores | Registrar recuperação, cancelamento, limpeza e encerramento quando disponíveis |
| Privacidade | Não coletar dados pessoais, credenciais ou conteúdo de engenharia |
| Rede | Offline, sem telemetria e sem envio automático |
| Encaminhamento | Manual, por canal escolhido pelo responsável, como Slack ou pasta de servidor |
| Retenção inicial | 30 dias ou política configurada |
| Diagnóstico preventivo | Permitido se leve e sem coleta de dados pessoais |
| Falhas fatais | Prioridade máxima de preservação |
| Instrumentação | Seletiva; Runtime observa e não controla a aplicação |

## 2. Direções preferidas, ainda sujeitas à validação

### Arquitetura híbrida

Core incorporado + Supervisor independente foi considerado o melhor equilíbrio preliminar para preservar eventos após encerramento inesperado do aplicativo. Ainda falta decidir se o Supervisor será obrigatório ou opcional.

### Persistência

JSONL por sessão é a hipótese inicial para Runtime; SQLite pode ser avaliado para Manager. Não aprovado.

### Linguagens

Python para Core e Rust para Supervisor são possibilidades. C#/.NET Native AOT também foi levantado. Nenhuma combinação está aprovada.

### IPC

Named Pipes é a primeira opção a investigar. TCP localhost, arquivos de sinalização e memória compartilhada são alternativas com trade-offs.

## 3. Decisões pendentes que bloqueiam a implementação definitiva

| ID | Questão | Opções / impacto |
|---|---|---|
| D-001 | Windows mínimo | Windows 7, 8.1, 10 ou 11; afeta linguagem, APIs, build e testes |
| D-002 | Arquiteturas | x64 apenas ou x86 + x64; afeta distribuição e tamanho |
| D-003 | Limite de 10 MB | Definir se mede biblioteca, Runtime + Supervisor, instalador ou incremento do pacote final |
| D-004 | Supervisor | Obrigatório ou opcional; impacto direto na detecção de falhas fatais e no consumo |
| D-005 | Linguagens | Python, Rust, C#/.NET AOT ou combinação; requer protótipos comparáveis |
| D-006 | Persistência Runtime | JSONL, SQLite ou outra; avaliar integridade, recuperação e desempenho |
| D-007 | IPC | Named Pipes, TCP localhost, arquivos ou memória compartilhada |
| D-008 | Criptografia em repouso | DPAPI do Windows ou criptografia independente com gestão de chaves |
| D-009 | Notificação humana | Definir canal e comportamento futuro; Runtime inicial não terá GUI |
| D-010 | Compatibilidade do identificador | Definir ciclo de vida, reinstalação, cópia de perfil e rotação do ID anônimo |

## 4. Processo de decisão

Para cada questão pendente:
1. apresentar alternativas;
2. comparar vantagens, desvantagens, impacto, compatibilidade e custo;
3. executar protótipo ou benchmark quando necessário;
4. registrar decisão e justificativa;
5. só então implementar a parte dependente.

Não alterar este registro para “aprovado” sem decisão explícita do responsável.
