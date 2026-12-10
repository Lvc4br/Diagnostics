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
