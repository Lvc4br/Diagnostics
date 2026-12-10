# Registro de riscos — Diagnostics

**Data:** 10/12/2026  
**Estado:** catálogo inicial de riscos de arquitetura; avaliações quantitativas e controles implementados pendentes.

## 1. Objetivo e uso

Este registro acompanha riscos desde a instrumentação da aplicação até a persistência, comunicação, recepção, backup e autorização de exclusão no Manager. Deve ser atualizado quando requisitos, arquitetura, dependências, testes ou incidentes mudarem.

A lista é abrangente para a arquitetura conceitual atual, mas não é uma afirmação de que todos os riscos possíveis foram identificados. Riscos novos devem ser adicionados, sem apagar o histórico.

## 2. Princípios

- O Diagnostics não pode se tornar causa de indisponibilidade da aplicação.
- Falhas de um componente devem ser isoladas sempre que possível.
- O Runtime mantém persistência local independente do Supervisor.
- Nenhuma cópia local protegida é apagada sem autorização verificável após backup central íntegro e recuperável.
- Recuperação e transmissão são limitadas por recursos.
- Estado não verificado é DESCONHECIDO, nunca NORMAL.
- Não registrar conteúdo proibido para tentar explicar uma falha.
- Riscos residuais e limitações devem ser comunicados.

## 3. Escala de avaliação a definir

Probabilidade, impacto, detectabilidade, criticidade e risco residual ainda precisam de escalas formais e critérios de aceitação. Até lá, esta matriz lista cenário, consequência e controle previsto sem atribuir pontuação artificial.

## 4. Catálogo inicial de riscos

### 4.1 Aplicação e Runtime

| ID | Cenário | Consequência | Controle previsto |
|---|---|---|---|
| R-APP-001 | Aplicação encerrada forçadamente | Evento final pode não ser emitido | Persistência incremental e detecção externa |
| R-APP-002 | Aplicação encerra inesperadamente | Sessão incompleta | Supervisor detecta término e reconcilia |
| R-APP-003 | Aplicação trava | Eventos posteriores não são produzidos | Heartbeat/atividade com tolerância a PCs lentos |
| R-RT-001 | Runtime não inicia | Sem coleta | Estado degradado e aplicação continua |
| R-RT-002 | Runtime trava ou encerra | Interrupção da coleta | Supervisor detecta ausência; isolamento |
| R-RT-003 | Exceção interna escapa do Runtime | Risco de afetar aplicação | Fronteira de falha e tratamento defensivo |
| R-RT-004 | Fila/buffer cresce sem limite | Pressão de memória | Limites, backpressure e política explícita |
| R-RT-005 | Escrita local falha | Perda de eventos | Verificação de persistência e estado crítico |
| R-RT-006 | Sanitização/allowlist incorreta | Vazamento de informação | Testes negativos e revisão de campos |
| R-RT-007 | ID ou sequência duplicada | Correlação incorreta | IDs únicos, sequência e idempotência |

### 4.2 Comunicação Runtime–Supervisor

| ID | Cenário | Consequência | Controle previsto |
|---|---|---|---|
| R-IPC-001 | Supervisor não inicia | Sem segunda cópia | Runtime persiste localmente |
| R-IPC-002 | Supervisor encerra/trava | Redundância temporariamente perdida | Reconexão e reinício limitado |
| R-IPC-003 | IPC cai ou fica lento | Eventos não chegam a tempo | Timeout, fila pendente e retry |
| R-IPC-004 | Mensagem duplicada | Registros repetidos | Idempotência por event_id |
| R-IPC-005 | Mensagem fora de ordem | Linha temporal incorreta | Sequência e reconciliação |
| R-IPC-006 | Mensagem truncada/adulterada | Dados inválidos | Validação de tamanho e integridade |
| R-IPC-007 | Mensagem forjada/replay | Evidência falsa | Autenticação e proteção anti-replay |
| R-IPC-008 | IPC bloqueia thread crítica | Lentidão da aplicação | Comunicação não bloqueante e timeout |

### 4.3 Supervisor

| ID | Cenário | Consequência | Controle previsto |
|---|---|---|---|
| R-SUP-001 | Supervisor não inicia | Proteção degradada | Estado explícito e Runtime autônomo |
| R-SUP-002 | Supervisor cai | Perda temporária da cópia independente | Isolamento e persistência Runtime |
| R-SUP-003 | Loop de reinicialização | Consumo excessivo | Backoff e limite de tentativas |
| R-SUP-004 | Consumo excessivo de CPU/memória | PC ou aplicação lentos | Limites e comportamento adaptativo |
| R-SUP-005 | Escrita/compactação intensa | Saturação ou desgaste de disco | Cotas, agrupamento e adiamento |
| R-SUP-006 | Autodiagnóstico falha | Estado falso de saúde | Verificação cruzada e estado DESCONHECIDO |
| R-SUP-007 | Supervisor corrompe a própria base | Segunda cópia inválida | Checksums, formato recuperável e cópia Runtime |
| R-SUP-008 | Recuperação entra em loop | Consumo de recursos | Retomada idempotente e tentativas limitadas |

### 4.4 Armazenamento e recuperação

| ID | Cenário | Consequência | Controle previsto |
|---|---|---|---|
| R-STO-001 | Disco cheio | Impossibilidade de persistir | Cotas, reserva e estado crítico |
| R-STO-002 | Falha física do disco | Perda simultânea das cópias locais | Manager/backup externo; limite documentado |
| R-STO-003 | Arquivo truncado/corrompido | Histórico incompleto | Manifesto, hashes e recuperação |
| R-STO-004 | Compactação interrompida | Pacote inválido | Arquivo temporário e publicação atômica |
| R-STO-005 | Deduplicação incorreta | Evidência eliminada | Deduplicação apenas por identidade/conteúdo comprovados |
| R-STO-006 | Exclusão prematura | Perda de evidência | Luz verde verificável do Manager |
| R-STO-007 | Reconciliação pesada | Interferência no PC | Baixa prioridade, limites e adiamento |
| R-STO-008 | Relógio civil muda | Ordenação temporal incorreta | Tempo monotônico + timestamp civil |

### 4.5 Manager e transmissão

| ID | Cenário | Consequência | Controle previsto |
|---|---|---|---|
| R-MGR-001 | Manager ausente/offline | Dados não chegam | Fila local protegida |
| R-MGR-002 | Conexão cai durante envio | Pacote parcial | Retomada e idempotência |
| R-MGR-003 | Resposta de recebimento perdida | Estado ambíguo | Consulta/reconciliação; não excluir |
| R-MGR-004 | Pacote rejeitado ou esquema incompatível | Não importação | Validação e compatibilidade versionada |
| R-MGR-005 | Manager confirma antes de persistir | Falsa segurança | Confirmação após persistência durável |
| R-MGR-006 | Backup central falha | Risco de perda após limpeza | Não emitir autorização de exclusão |
| R-MGR-007 | Backup existe, mas não restaura | Falsa garantia de recuperação | Verificação e testes de restauração |
| R-MGR-008 | Credencial/chave comprometida | Acesso ou falsificação | Gestão de chaves, revogação e auditoria |
| R-MGR-009 | Catálogo antigo indisponível | Dossiê ilegível | Versões preservadas e metadados essenciais |
| R-MGR-010 | Reenvio cria duplicidade lógica | Histórico incorreto | IDs e idempotência ponta a ponta |

### 4.6 Plataforma, cadeia de fornecimento e operação

| ID | Cenário | Consequência | Controle previsto |
|---|---|---|---|
| R-PLT-001 | API/dependência incompatível com Windows mínimo | Falha de execução | Matriz real de compatibilidade |
| R-PLT-002 | Build x86/x64 diverge | Funções ausentes | Testes de paridade |
| R-PLT-003 | Antivírus bloqueia processo/arquivo | Proteção parcial | Assinatura, documentação e diagnóstico |
| R-PLT-004 | Permissão insuficiente | Sem gravação/IPC | Menor privilégio e teste sem admin |
| R-PLT-005 | Atualização interrompida | Componentes em versões incompatíveis | Atualização atômica e rollback |
| R-PLT-006 | Dependência comprometida | Execução ou vazamento | Inventário, proveniência e verificação |
| R-PLT-007 | Configuração inválida | Comportamento imprevisível | Schema, validação e defaults seguros |
| R-PLT-008 | Malware/admin malicioso | Adulteração/exfiltração | Limites de confiança e controles de acesso |

## 5. Risco residual importante

Runtime e Supervisor no mesmo computador fornecem redundância entre processos, não redundância física. Falha de energia, falha do disco, corrupção do sistema de arquivos, malware com privilégio suficiente ou perda total do equipamento podem afetar ambas as cópias. O Manager e o backup central verificável são camadas complementares, não garantias absolutas.

Também pode haver perda de eventos que ainda não foram persistidos ou entregues antes de uma interrupção abrupta. O projeto deve medir e reduzir essa janela, sem alegar que ela é zero.

## 6. Gestão do registro

Para cada risco, a gestão futura deverá registrar:
- proprietário/responsável;
- causa, evento e consequência;
- probabilidade e impacto conforme escala aprovada;
- controles preventivos, detectivos e de recuperação;
- evidência dos testes;
- risco residual e decisão de aceitação;
- data, versão e histórico de revisão.

## 7. Relação com códigos de falha

Os IDs R-... identificam riscos do projeto. Os códigos numéricos de falha (ex.: 0001) identificam tipos de eventos observados em execução. Não misturar os dois catálogos: um risco pode originar várias falhas, e uma falha pode ter várias causas possíveis.
