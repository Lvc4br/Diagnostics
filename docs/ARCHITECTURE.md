# Arquitetura do Diagnostics

**Status:** arquitetura conceitual em avaliação; não representa implementação aprovada.

## 1. Princípio

O Diagnostics observa e registra. Não decide o fluxo de negócio, não corrige operações e não assume o controle da aplicação monitorada.

## 2. Componentes conceituais

### 2.1 Core / Runtime incorporado

Responsável por API, IDs, validação, allowlist, sanitização, correlação, fila limitada, classificação de eventos e integração com o armazenamento. Deve ser pequeno e retornar rapidamente às chamadas da aplicação.

### 2.2 Gravador

Executa persistência fora do caminho crítico da aplicação, consumindo uma fila limitada. Deve tratar falhas de disco, rotação, arquivo incompleto e pressão de fila sem travar indefinidamente o executável.

### 2.3 Supervisor independente — em avaliação

Processo auxiliar sem GUI e sem lógica de negócio. Recebe eventos do Core por IPC local, mantém a capacidade de preservar eventos já recebidos se o executável encerrar e observa encerramento inesperado.

O Supervisor não garante sobrevivência a perda de energia, falha do sistema operacional ou encerramento de todos os processos. Sua própria falha também precisa ser considerada; nenhum componente pode garantir a captura da própria morte.

### 2.4 Contrato de relatório

Formato versionado e independente da linguagem. Deve permitir ao Manager futuro ler relatórios produzidos por diferentes versões do Runtime. Campos devem ser tipados, identificados e documentados; dados livres precisam passar por allowlist e sanitização.

## 3. Alternativas arquiteturais

| Modelo | Vantagens | Desvantagens |
|---|---|---|
| Biblioteca no mesmo processo | Menor consumo, distribuição simples, integração direta | Morre com a aplicação; não observa a própria falha fatal depois do encerramento |
| Processo auxiliar | Isolamento e capacidade de preservar dados já recebidos após falha do app | Consumo adicional, IPC, instalação, supervisão e testes mais complexos |
| Híbrido: Core + Supervisor | Caminho normal leve e preservação externa para eventos recebidos | Dois componentes, protocolo IPC, mais cenários de falha e distribuição |

A alternativa híbrida parece a mais alinhada ao requisito de falhas fatais, mas precisa ser medida. A obrigatoriedade do Supervisor ainda não foi aprovada.

## 4. Comunicação entre processos

Named Pipes do Windows é a opção inicial a investigar para IPC local.

- **Named Pipes:** integração local, sem abrir porta de rede; requer protocolo, permissões e tratamento de desconexão.
- **TCP localhost:** conhecido e portátil, mas adiciona superfície de rede e configuração de portas.
- **Arquivos de sinalização:** simples, porém com detecção menos imediata e concorrência/limpeza mais delicadas.
- **Memória compartilhada:** potencialmente eficiente, mas aumenta a complexidade de sincronização e recuperação.

Não deve haver conexão externa. A decisão depende de benchmark, compatibilidade com o Windows mínimo e modelo de permissões.

## 5. Persistência

Opções em avaliação:
- JSONL por sessão: simples, append incremental, inspecionável; exige cuidado com corrupção parcial, tamanho e concorrência.
- SQLite: transações e consultas estruturadas; adiciona dependência e pode ser mais complexo para recuperação de emergência.

Hipótese inicial: JSONL no Runtime e possível SQLite no Manager. Não aprovado.

## 6. Linguagens e empacotamento

Alternativas levantadas:
- Python para Core: integração fácil com aplicações Python e testes; maior footprint e dependência do runtime.
- Rust para Supervisor: binário nativo e controle de recursos; toolchain e compatibilidade Windows precisam ser validadas.
- C#/.NET Native AOT: alternativa nativa; requer avaliar tamanho, toolchain, compatibilidade e limitações AOT.

Não foi escolhida uma combinação definitiva. Deve-se medir o incremento no pacote real, sem empacotar uma segunda cópia do Python quando o aplicativo hospedeiro já o inclui.

## 7. Fluxo de evento

1. Aplicação chama a API do Runtime.
2. Core valida esquema e allowlist.
3. Sanitização remove ou transforma campos não permitidos.
4. IDs e relações de contexto são associados.
5. Evento entra na fila limitada.
6. Gravador persiste localmente.
7. Se habilitado, Supervisor recebe os eventos necessários por IPC.
8. No encerramento normal, Runtime solicita flush e fecha a sessão.
9. Em falha fatal, tenta preservar o registro mínimo e sinalizar o Supervisor.

A falha do gravador, do IPC ou do Supervisor não pode causar bloqueio infinito nem derrubar a aplicação monitorada.

## 8. Degradação e isolamento

- timeout curto e limites de fila;
- nenhuma espera indefinida na thread principal;
- política de descarte explícita para eventos não críticos;
- prioridade máxima para registro mínimo fatal;
- falhas internas do Diagnostics não devem propagar exceções não tratadas à aplicação;
- diagnóstico preventivo de hardware somente se for leve, local e não identificar pessoas ou máquinas;
- sem coleta indiscriminada de métricas ou dados pessoais.

## 9. Segurança

Aplicar menor privilégio, ACLs adequadas no armazenamento e IPC, sanitização, proteção contra injeção de conteúdo em logs, limites de tamanho e validação de esquema. Criptografia em repouso e gestão de chaves permanecem pendentes.


---

## Atualização de precedência — Supervisor, dossiês e qualidade (10/12/2026)

Esta seção prevalece sobre formulações anteriores deste documento que tratem o Supervisor como ainda não decidido ou que indiquem que sua obrigatoriedade permanece em aberto.

- O Supervisor é um processo independente iniciado junto com a aplicação monitorada na primeira versão, sem exigir serviço permanente do Windows.
- A falha do Supervisor não pode bloquear nem encerrar a aplicação. O Runtime mantém persistência local independente.
- A comunicação deve ser não bloqueante no caminho principal, com timeout, filas limitadas e reconexão controlada.
- Recuperação e reconciliação ocorrem em segundo plano, com limites de CPU, memória, disco e rede, podendo ser adiadas e retomadas.
- O estado de proteção deve refletir evidências de atividade, comunicação, persistência e integridade.
- A decisão entre Supervisor por aplicação e Supervisor compartilhado permanece pendente.
- O formato binário de dossiê, o catálogo de códigos e o modelo híbrido de interpretação estão descritos em DOSSIER_FORMAT.md; algoritmos e formatos finais não foram escolhidos.
- Riscos de ponta a ponta estão catalogados em RISK_REGISTER.md.
- Gestão da qualidade e alinhamento à ABNT NBR ISO 9001 estão descritos em QUALITY_MANAGEMENT.md; não há declaração de certificação ou conformidade integral.

A nova documentação específica prevalece em caso de divergência com trechos conceituais anteriores.
