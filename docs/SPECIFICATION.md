# Especificação do Diagnostics

**Status:** requisitos e limites iniciais consolidados; arquitetura e escolhas de implementação ainda dependem de provas técnicas.

## 1. Objetivo

O Diagnostics deve permitir compreender e reconstruir a execução de uma aplicação, não apenas armazenar mensagens de erro. Deve relacionar solicitações, tarefas, atividades, operações, dependências, eventos, resultados, falhas e recuperação.

O primeiro consumidor previsto é o CIO/Ponte. O Diagnostics, porém, deve ser independente do CIO, reutilizável por outras aplicações e comercializável como produto próprio.

## 2. Escopo do produto

### 2.1 Diagnostics Runtime — primeira etapa

Componente sem interface, integrado ou distribuído junto à aplicação monitorada. Responsabilidades:

- receber eventos explicitamente instrumentados pela aplicação;
- atribuir e correlacionar identificadores;
- validar e sanitizar os dados;
- manter uma fila limitada de eventos;
- persistir registros localmente;
- registrar início, conclusão, falha, bloqueio, cancelamento e recuperação;
- produzir um relatório-base ao encerramento normal, mesmo sem erro;
- preservar um registro mínimo de emergência para falhas fatais, quando tecnicamente possível;
- operar offline, sem transmissão de dados.

### 2.2 Diagnostics Manager — etapa futura

Aplicação separada para importar relatórios, pesquisar ocorrências, reconstruir sequências, analisar tendências e gerar relatórios individuais, mensais e gerais. O Runtime deve definir desde o início um contrato de dados estável que permita essa evolução. O Manager não faz parte da primeira entrega.

### 2.3 Fora do escopo

- monitoramento de produtividade ou comportamento do funcionário;
- captura indiscriminada de cliques, teclas, tela ou atividade externa à aplicação;
- leitura de conteúdo de documentos, planilhas ou dados de engenharia;
- controle, correção automática ou orquestração dos processos da aplicação;
- telemetria, conexão externa ou envio automático;
- garantia de captura em qualquer tipo de falha física ou sistêmica.

## 3. Modelo de rastreabilidade

O modelo deve distinguir e correlacionar:

- `machine_id`: identificador aleatório e anônimo da instalação;
- `session_id`: sessão de execução;
- `task_id`: tarefa solicitada;
- `activity_id`: atividade pertencente a uma tarefa;
- `operation_id`: operação executada;
- `event_id`: evento individual;
- `occurrence_id`: ocorrência de erro ou falha;
- `parent_event_id`: relação hierárquica, quando aplicável;
- dependências explícitas entre operações.

Cada evento deve conter, conforme aplicável: versão do esquema, timestamp, identificadores de correlação, tipo/categoria, componente lógico, estado, severidade, resultado e dados contextuais permitidos.

### 3.1 Sequência mínima esperada

1. Solicitação/tarefa iniciada.
2. Atividades iniciadas e concluídas.
3. Operações executadas e dependências utilizadas.
4. Eventos contextuais anteriores.
5. Falha, bloqueio ou resultado.
6. Tentativas de recuperação, cancelamento ou limpeza.
7. Encerramento e estado final.

O Runtime deve preservar pelo menos os cinco eventos relevantes anteriores à falha, sem limitar o histórico total a cinco. Também deve registrar eventos posteriores, quando houver.

### 3.2 Exemplo de dependência

Uma exportação depende do salvamento de uma tabela. Se o salvamento falhar, o relatório deve mostrar a operação de salvamento, sua falha e a dependência que impediu a exportação. Não basta registrar apenas “exportação falhou”.

## 4. Severidade e falhas fatais

Categorias iniciais propostas:

- **INFO:** evento informativo;
- **WARNING:** condição inesperada sem interrupção;
- **ERROR:** operação falhou, mas a aplicação pode continuar;
- **CRITICAL:** risco relevante de perda de funcionalidade ou de dados;
- **FATAL:** encerramento inesperado ou impossibilidade de continuar o processo.

Falhas fatais no executável monitorado ou em qualquer processo do Diagnostics devem receber prioridade máxima de preservação.

A resposta deve separar:
1. detecção;
2. preservação mínima de emergência;
3. comunicação ao componente independente;
4. análise completa posterior.

Registro mínimo de emergência, quando disponível: identificador da ocorrência, aplicação e versão, instalação anônima, horário, processo afetado, severidade FATAL, última operação conhecida, último evento persistido, tipo de falha se identificável, consequência conhecida e estado da tarefa.

**Limite técnico:** uma biblioteca dentro de um processo não consegue executar código depois que o próprio processo foi encerrado abruptamente. Uma thread no mesmo processo também não sobrevive ao encerramento. Um Supervisor separado pode detectar o encerramento inesperado e preservar o que já recebeu, mas não garante captura de perda de energia, falha total do sistema ou evento nunca entregue. Nesses casos, a recuperação pode ocorrer apenas na próxima inicialização.

O Runtime não terá GUI na primeira etapa. “Notificação imediata” significa sinalização local ao Supervisor e preservação de emergência; notificação humana visível e fluxo de análise serão definidos para o Manager ou canal futuro.

## 5. Privacidade e dados proibidos

Não coletar:
- nomes de funcionários ou nomes de contas Windows;
- nome real do computador, IP ou MAC;
- credenciais, tokens ou segredos;
- conteúdo de planilhas, documentos, projetos ou dados de engenharia;
- screenshots, teclas ou cliques indiscriminados;
- arquivos pessoais ou atividade fora da aplicação.

O identificador da instalação deve ser aleatório, persistente e não derivado de hardware, usuário ou rede. A coleta deve usar allowlist por projeto, seguida de sanitização. Horários e padrões de uso ainda podem permitir associação indireta; acesso aos relatórios deve ser restrito.

## 6. Armazenamento e retenção

Requisitos:
- persistência local;
- operação offline;
- escrita incremental;
- recuperação de arquivo incompleto;
- rotação e limites de armazenamento;
- fila limitada e comportamento definido sob pressão;
- retenção inicial proposta de 30 dias;
- possibilidade de preservar ocorrências em investigação por ação manual autorizada;
- exclusão controlada e auditável sem conservar o conteúdo eliminado.

JSONL por sessão é uma opção inicial para avaliação por simplicidade e escrita incremental. SQLite pode ser considerado para o Manager. A escolha final do formato e a política de integridade ainda precisam ser validadas.

## 7. Compatibilidade e tamanho

### 7.1 Plataforma-alvo confirmada

- **Sistema operacional mínimo:** Windows 7; versões posteriores também fazem parte do alvo.
- **Arquiteturas:** x86 e x64.
- **Paridade funcional:** as duas arquiteturas devem ter acesso completo às funcionalidades do Runtime; não está prevista uma edição x86 deliberadamente reduzida.

Essa é a plataforma-alvo do produto, não uma declaração de compatibilidade já comprovada. Dependências, APIs, compiladores, bibliotecas e empacotamento devem ser escolhidos após testes reais em cada combinação suportada. A compatibilidade de versões específicas do Windows e seus pré-requisitos deverá ser documentada com evidências.

### 7.2 Orçamento de tamanho aprovado

- **Runtime incorporado:** meta de até **5 MB**.
- **Pacote completo Diagnostics:** teto de **10 MB**, incluindo Runtime, Supervisor e dependências próprias necessárias à distribuição.
- **Acréscimo por consumidor:** medir separadamente a diferença real no executável/pacote de cada aplicação antes e depois da integração.

O acréscimo por consumidor é uma métrica de integração, não um terceiro pacote a somar aos 10 MB. Dependências já fornecidas pela aplicação hospedeira devem ser identificadas para evitar dupla contagem.

Toda medição deve registrar sistema, arquitetura, configuração de build, método de empacotamento e componentes incluídos. Os limites serão verificados com builds reais; não se presume que estejam atendidos antes dos benchmarks.

### 7.3 Desempenho

O Runtime deve ter baixo consumo de CPU, memória, disco e tempo de inicialização. O caminho rápido deve validar/sanitizar, atribuir IDs, enfileirar e retornar. Escrita em disco, compressão e operações custosas não devem bloquear a thread principal. A fila precisa ser limitada, com política explícita de degradação e descarte controlado.

## 8. API preliminar

Nomes abaixo são propostas, não contrato aprovado:

- `configure()`
- `start_session()`
- `start_task()`
- `start_activity()`
- `start_operation()`
- `record_event()`
- `record_exception()`
- `record_dependency()`
- `report_recovery()`
- `set_occurrence_status()`
- `flush()`
- `shutdown()`

A API deve ser pequena, documentada, estável e não permitir que o Runtime controle a lógica da aplicação.

## 9. Critérios de aceitação da primeira versão

- registra uma sessão completa sem falhas;
- correlaciona tarefa, atividade, operação e eventos;
- registra dependências e bloqueios;
- preserva pelo menos cinco eventos anteriores relevantes;
- registra falha e eventos posteriores disponíveis;
- sanitiza campos e rejeita dados fora da allowlist;
- funciona sem internet;
- não envia dados automaticamente;
- mantém fila e armazenamento limitados;
- recupera arquivos de sessão incompletos;
- não bloqueia o fluxo principal durante persistência normal;
- demonstra comportamento definido em falhas simuladas;
- mede consumo e incremento real de tamanho;
- passa testes de compatibilidade nas versões de Windows e arquiteturas aprovadas.

## 10. Decisões ainda abertas

Ver `DECISIONS.md`. Nenhuma opção técnica listada como pendente deve ser tratada como decisão final.


## 11. Atualização arquitetural — Runtime, Supervisor e Manager

### 11.1 Nomenclatura

Diagnostics Manager e Diagnostics Server são o mesmo componente. “Server” descreve a função central do Manager, planejado para etapa futura e administrado pelo responsável do produto. Não existe um quarto componente separado chamado Server.

### 11.2 Supervisor híbrido e autoproteção

A diretriz arquitetural combina Supervisor iniciado junto com a aplicação no modo completo e comportamento adaptativo para economizar recursos. Recepção, integridade e preservação essenciais permanecem ativas; trabalho secundário pode ser reduzido quando ocioso.

Runtime mantém persistência local incremental e encaminha eventos ao Supervisor, que mantém cópia independente. A confirmação deve representar persistência efetiva, não apenas recebimento em memória. Eventos devem ter IDs/sequência e mecanismos de integridade para detectar lacunas, duplicações, truncamento e corrupção. Deve existir reconciliação e recuperação após reinício. A falha de um componente não deve derrubar automaticamente a aplicação monitorada.

### 11.3 Fluxo de armazenamento e entrega proposto

- Durante a execução, Runtime grava localmente e encaminha continuamente ao Supervisor.
- Ocorrências graves/fatais recebem prioridade de encaminhamento ao Manager quando configurado e disponível.
- Se Manager ainda não existir ou estiver offline, os eventos permanecem em fila local protegida.
- Ao fechar cada dia/segmento, os registros são validados e compactados em pacote diário. ZIP é a proposta inicial, sujeita a benchmark.
- A ideia atual é encaminhar os pacotes diários restantes em lote mensal.
- O pacote deve conter manifesto e hashes/checksums para validar versão do esquema, segmentos e integridade.
- Manager deve validar e persistir o conteúdo antes de devolver confirmação verificável.
- Somente depois dessa confirmação podem ser excluídos os arquivos locais temporários correspondentes.
- Falhas de rede mantêm os pacotes pendentes; reenvio deve ser idempotente.
- O segmento incremental original não pode ser destruído durante a compactação.

O Manager é futuro e não é requisito para operação local. Protocolo, autenticação, criptografia em trânsito, autorização, política de envio automático, confirmação durável e retenção central permanecem pendentes. Não haverá telemetria para terceiros.

### 11.4 Orçamento de distribuição

O teto de 10 MB abrange Runtime, Supervisor e dependências próprias distribuídas. Logs, pacotes ZIP e histórico gerados durante a execução não entram no orçamento do executável; terão cotas e retenção próprias. Segurança e funções essenciais não podem ser removidas apenas para cumprir o limite.


**Precedência:** a seção 11 atualiza e prevalece sobre trechos anteriores que descrevam Manager apenas como importador manual, proíbam qualquer transmissão ou indiquem que o Supervisor ainda está sem diretriz. O Runtime continua offline-capable; transmissão será apenas ao Manager configurado, sob política de segurança e autorização ainda pendente.


## 11.5 Exclusão segura após confirmação de backup pelo Manager

A exclusão local é uma operação condicionada, não uma consequência automática do upload. O Runtime/Supervisor devem preservar o dossiê e os pacotes de origem até receberem do Diagnostics Manager uma autorização explícita e verificável, emitida individualmente para o conteúdo correspondente.

A luz verde só é válida quando o Manager confirmar todos os pontos:
1. recepção integral do conteúdo;
2. validação do manifesto, esquema, contagens e hashes/checksums;
3. persistência durável no armazenamento central;
4. conclusão de backup central;
5. verificação de integridade do backup e evidência de que ele é recuperável.

A autorização deve vincular, no mínimo, identificador do pacote/dossiê, hash do conteúdo, versão do esquema, identificador do backup, estado de validação, estado de persistência, estado de backup, timestamp e identidade autenticável do Manager. Deve ser resistente a repetição indevida e não pode autorizar conteúdo diferente daquele que foi validado e copiado.

**Matriz de decisão:**

| Condição | Ação local |
|---|---|
| Manager indisponível ou sem configuração | Preservar; manter pendente |
| Upload/recepção sem confirmação de persistência | Preservar |
| Persistido, mas backup não concluído | Preservar |
| Backup falhou, está incompleto ou não é verificável | Preservar |
| Hash/ID/manifesto divergente | Preservar e sinalizar inconsistência |
| Confirmação perdida ou resposta ambígua | Preservar; reenviar de forma idempotente |
| Confirmação válida para ID e hash exatos, com backup verificável | Autorizar exclusão somente da cópia correspondente |

A exclusão deve ser auditável e tolerante a interrupções: se o processo parar durante a limpeza, a próxima inicialização deve reconciliar o estado sem apagar conteúdo que não tenha autorização válida. Um recibo mínimo, sem o conteúdo do dossiê, pode permanecer localmente para comprovar a transferência e evitar duplicação lógica.

A política operacional de backup do Manager — destinos, redundância física/lógica, retenção, periodicidade e testes de restauração — permanece pendente. Isso não altera a condição já aprovada: sem backup concluído e verificável, não há autorização de exclusão.

**Precedência:** esta seção prevalece sobre qualquer trecho anterior que trate a confirmação de armazenamento como condição suficiente para apagar a cópia local.


---

## Complemento de requisitos — Supervisor, dossiês e qualidade (10/12/2026)

### Requisitos do Supervisor

- A falha do Supervisor não deve encerrar, bloquear ou impedir a aplicação monitorada de continuar.
- O Runtime mantém persistência local independente do Supervisor.
- IPC não pode bloquear indefinidamente a aplicação; deve haver timeout, fila limitada e tratamento de desconexão.
- A recuperação deve ocorrer em segundo plano, ser limitada por recursos, interrompível e retomável.
- O estado de proteção deve distinguir NORMAL, DEGRADADO, CRÍTICO e DESCONHECIDO e registrar evidências, última verificação e transições.
- O autodiagnóstico deve ser complementado por verificações cruzadas; falta de evidência resulta em DESCONHECIDO.

### Requisitos dos dossiês

- Pacote diário e dossiê de emergência são fluxos distintos, correlacionados e não substituíveis.
- Dossiês podem usar serialização binária compacta, mas binário não é criptografia.
- O catálogo de códigos deve ser versionado e não reutilizar códigos com significados diferentes.
- Cada ocorrência/evento tem ID próprio, além do código que identifica o tipo.
- O dossiê leva versão do esquema/catálogo e metadados essenciais; o Manager mantém o dicionário completo protegido e versionado.
- Estado de proteção e suas transições devem acompanhar os dossiês.
- Manifesto, hashes e assinatura devem permitir validação; algoritmos e formato permanecem pendentes.
- Privacidade, allowlist e sanitização são aplicadas antes da serialização.

### Requisitos de qualidade

Manter rastreabilidade entre requisitos, riscos, decisões, alterações, testes, evidências e versões liberadas. Compatibilidade, desempenho, preservação e ausência de impacto operacional inaceitável devem ser demonstrados por testes, não presumidos. O projeto buscará alinhamento aos requisitos aplicáveis da ABNT NBR ISO 9001, sem alegar certificação ou conformidade integral antes de avaliação formal.

Este complemento prevalece sobre requisitos anteriores incompatíveis; ver documentos específicos de Supervisor, dossiês, riscos e gestão da qualidade.


## 12. Modelo de interação e Runtime como biblioteca (10/12/2026)

O Diagnostics é uma ferramenta de gerenciamento técnico de logs, rastreabilidade e falhas, administrada pelo responsável técnico. Não é uma ferramenta de trabalho dos engenheiros.

Runtime e Supervisor são invisíveis ao usuário final e não oferecem GUI, painel, menu, configurações ou comandos administrativos. O usuário não pode controlá-los ou interagir diretamente com eles.

O Runtime será distribuído como biblioteca/SDK incorporável à aplicação, com ABI C como direção aprovada para a prova de conceito. C/C++ é a direção tecnológica inicial, mas compilador, toolchain, dependências, linguagem de implementação final e detalhes da ABI ainda serão comparados e validados.

A aplicação hospedeira é responsável por suas próprias mensagens. Em erros comuns, a aplicação apresenta a mensagem normal e pode perguntar se o usuário deseja notificar/registrar o erro; essa interação não é uma interface do Diagnostics. Em ocorrências FATAL, o Diagnostics preserva e notifica tecnicamente de forma automática, sem depender de autorização do usuário final, sempre respeitando allowlist e sanitização.

A biblioteca observa e registra; não controla, corrige ou cuida da aplicação. Não altera arquivos de engenharia nem coleta atividade indiscriminada. “Sem afetar” é objetivo de engenharia a ser demonstrado por testes e benchmarks, não garantia absoluta.

A meta comunicada para a biblioteca é até 10 MB. O orçamento anterior de 5 MB para Runtime e o teto de 10 MB para o pacote completo Runtime + Supervisor precisam ser reconciliados na etapa de provas técnicas. O tamanho do SDK, incremento por consumidor, Supervisor e pacote total serão medidos separadamente.

A arquitetura conceitual, nomenclatura, política de interação e direção ABI C estão definidas. Linguagens/toolchain detalhadas, bibliotecas, IPC, persistência e estrutura física do projeto permanecem em aberto.
