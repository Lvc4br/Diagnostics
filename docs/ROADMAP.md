# Plano de desenvolvimento — Diagnostics

**Estado atual:** Fase 0 concluída quanto à definição de escopo, plataforma-alvo e orçamento de tamanho. Implementação do Runtime e Manager ainda não iniciada.

## Fase 0 — Fundação e especificação

- [x] Criar repositório único Diagnostics.
- [x] Definir Runtime como primeira entrega e Manager como etapa futura.
- [x] Consolidar objetivo, rastreabilidade, privacidade e requisitos de falha fatal.
- [x] Aprovar Windows 7 ou posterior como plataforma-alvo.
- [x] Aprovar x86 + x64 com paridade funcional.
- [x] Definir meta de até 5 MB para Runtime e teto de 10 MB para o pacote completo.
- [x] Definir medição separada do acréscimo em cada aplicação consumidora.
- [ ] Decidir política do Supervisor.
- [ ] Decidir linguagens, persistência e IPC.
- [ ] Definir contrato versionado do relatório.
- [ ] Definir matriz de compatibilidade detalhada e critérios quantitativos de aceite.

**Saída:** requisitos-base e limites registrados; decisões de implementação restantes claramente identificadas.

## Fase 1 — Provas técnicas (próxima etapa)

- comparar implementações mínimas de Core;
- medir memória, CPU, latência e tamanho;
- testar fila limitada e persistência incremental;
- simular encerramento do processo, falha de escrita e desconexão IPC;
- testar sanitização e allowlist;
- validar Windows 7+ em x86 e x64, registrando limitações e pré-requisitos;
- medir Runtime isolado, pacote completo e incremento nos consumidores em separado.

**Saída:** relatório comparativo e arquitetura selecionada com evidências, incluindo conformidade ou desvio dos orçamentos de tamanho.

## Fase 2 — Diagnostics Runtime mínimo

- estrutura do repositório e CI;
- esquema versionado de eventos;
- IDs e correlação;
- API pública mínima;
- validação, allowlist e sanitização;
- fila limitada e gravador;
- armazenamento local e rotação;
- encerramento normal e recuperação de arquivo incompleto;
- testes unitários, integração e desempenho.

**Saída:** Runtime funcional em ambiente de teste, ainda sem uso em produção.

## Fase 3 — Resiliência e falhas fatais

- Supervisor, se aprovado;
- IPC e permissões;
- registro mínimo de emergência;
- detecção de encerramento inesperado;
- simulações de falha do Core, Supervisor, disco e aplicação;
- política de degradação e recuperação;
- testes de segurança e compatibilidade.

**Saída:** relatório de limites conhecidos e evidências de preservação.

## Fase 4 — Integração piloto em consumidores

- adapter específico do primeiro consumidor aprovado (CIO/Ponte é o candidato inicial);
- instrumentar tarefas, atividades, operações e dependências selecionadas;
- validar que nenhuma informação de engenharia ou dado pessoal é registrado;
- comparar desempenho e tamanho do executável com e sem Diagnostics;
- validar comportamento sem internet;
- revisar logs com casos reais anonimizados;
- planejar integração independente no GED quando o Runtime estiver validado.

**Saída:** piloto controlado e documentação de integração, sem dependência do código de negócio de um consumidor específico.

## Fase 5 — Estabilização do Runtime

- documentação de API e configuração;
- política de retenção e exportação manual;
- compatibilidade e empacotamento;
- testes de regressão;
- versionamento e changelog;
- release candidata e critérios de suporte.

**Saída:** primeira versão distribuível do Runtime.

## Fase 6 — Diagnostics Manager (futuro)

- importação segura de relatórios;
- validação de versões de esquema;
- reconstrução temporal de tarefas e operações;
- pesquisa de ocorrências e dependências;
- relatórios individuais, mensais e gerais;
- exportação manual e controles de acesso.

**Saída:** Manager compatível com os relatórios do Runtime.

## Regra de avanço

Não avançar de fase se os critérios da fase anterior não forem demonstrados. Não integrar a aplicações de produção antes de validar impacto, privacidade, compatibilidade e comportamento de falha.


## Atualização do roadmap — 2026-12-10

A arquitetura e as fases passam a considerar três componentes: Runtime, Supervisor e Manager. **Diagnostics Manager e Diagnostics Server são o mesmo componente central**, planejado para etapa posterior; não é um quarto componente.

Diretriz aceita conceitualmente: Supervisor iniciado junto com a aplicação no modo completo, com comportamento adaptativo para reduzir trabalho secundário sem desativar recepção e preservação essenciais.

A autoproteção deve incluir persistência incremental no Runtime, cópia independente no Supervisor, confirmação após persistência, integridade, reconciliação, recuperação, filas limitadas e política explícita de falta de espaço.

O fluxo de dados proposto é:
- priorizar o encaminhamento de ocorrências graves/fatais ao Manager quando configurado e disponível;
- fechar e compactar segmentos diariamente (ZIP como hipótese);
- encaminhar os pacotes restantes em lote periódico, inicialmente pensado como mensal;
- manter pendências localmente enquanto Manager estiver indisponível ou não implantado;
- excluir arquivos locais temporários somente após confirmação verificável de validação e armazenamento pelo Manager.

Próximas provas técnicas devem incluir persistência redundante, falha de Runtime/Supervisor, perda de IPC, corrupção/truncamento, compactação interrompida, reenvio idempotente, confirmação perdida e validação de que nenhuma cópia local é apagada antes da confirmação central. Protocolo, autenticação, autorização, criptografia, política de envio e retenção permanecem pendentes.

O teto de 10 MB é do pacote distribuído Runtime + Supervisor + dependências próprias; logs e ZIPs de execução têm orçamento de armazenamento separado.


**Precedência:** esta atualização arquitetural complementa e prevalece sobre itens anteriores que tratem o Supervisor como decisão em aberto ou descrevam o Manager exclusivamente como importador manual. A implementação do Manager continua em fase futura.


## Complemento — proteção contra exclusão prematura

A implementação do fluxo Manager deve incluir como critério obrigatório:
- [ ] validar manifesto, IDs, versão do esquema e hashes antes de persistir;
- [ ] confirmar persistência durável no Manager;
- [ ] executar backup central e verificar sua integridade/recuperabilidade;
- [ ] emitir autorização individual vinculada ao ID e hash exatos somente após as etapas anteriores;
- [ ] Runtime/Supervisor recusarem exclusão sem autorização válida;
- [ ] preservar dados quando Manager estiver indisponível, quando houver falha ou quando a confirmação for ambígua;
- [ ] tornar reenvio e confirmação idempotentes;
- [ ] testar confirmação perdida, backup incompleto, hash divergente e interrupção durante a exclusão;
- [ ] manter recibo mínimo de entrega/exclusão sem o conteúdo diagnóstico, se necessário para auditoria e prevenção de reenvio.

**Critério de aceite:** nenhum dossiê ou pacote pode ser removido localmente antes de o Manager confirmar explicitamente armazenamento durável e backup concluído, íntegro e verificável. A simples recepção ou resposta positiva de upload não é suficiente.


---

## Atualização de estado — Supervisor, dossiês e qualidade (10/12/2026)

A política conceitual do Supervisor foi definida: processo independente iniciado junto com a aplicação, sem exigir serviço permanente do Windows na primeira versão. Sua falha deve ser isolada; o Runtime mantém persistência própria e a aplicação não pode ser bloqueada ou encerrada por falha do Diagnostics.

A recuperação/reconciliação deve ser silenciosa, em segundo plano, limitada por recursos e retomável. O estado de proteção deve ser baseado em evidências e integrar os dossiês.

A direção de dossiês é binária e compacta, com catálogo versionado e interpretação híbrida. Serialização, compactação, criptografia, manifesto e chaves permanecem pendentes de provas técnicas.

O registro de riscos cobre aplicação/Runtime, IPC, Supervisor, armazenamento/recuperação, Manager/transmissão e plataforma. O projeto passa a exigir rastreabilidade de requisitos, riscos, decisões, implementação, testes e evidências, buscando alinhamento à ABNT NBR ISO 9001.

### Próximos trabalhos atualizados

- [x] Definir diretriz conceitual de isolamento do Supervisor.
- [x] Definir recuperação em segundo plano como requisito.
- [x] Criar registro inicial de riscos de ponta a ponta.
- [x] Propor catálogo inicial de códigos de falha.
- [x] Definir direção híbrida de dossiê binário e catálogo.
- [x] Definir estados de proteção e inclusão nos dossiês.
- [x] Estabelecer diretriz de gestão da qualidade.
- [ ] Decidir Supervisor por aplicação ou compartilhado.
- [ ] Selecionar formatos/algoritmos por benchmark e revisão de segurança.
- [ ] Definir escalas e critérios de aceitação de risco.
- [ ] Mapear requisitos da edição vigente da ABNT NBR ISO 9001.
- [ ] Executar provas técnicas, testes de falha e benchmarks reais.

A documentação específica desta atualização prevalece sobre itens anteriores incompatíveis.


## Atualização — definição do Runtime residente (10/12/2026)

### Diretrizes aprovadas
- [x] Definir Diagnostics como sistema técnico de gerenciamento de logs e falhas, administrado pelo responsável técnico, não pelos engenheiros.
- [x] Definir Runtime como biblioteca/SDK incorporável à aplicação, sem GUI própria.
- [x] Definir ABI C como direção de integração e C/C++ como direção inicial da prova de conceito.
- [x] Definir Runtime e Supervisor como componentes invisíveis e sem controles para o usuário final.
- [x] Definir que erros comuns seguem a interface normal da aplicação hospedeira.
- [x] Definir que ocorrências FATAL são preservadas e notificadas automaticamente, sem interação do usuário.
- [x] Reafirmar que o Diagnostics observa e registra, mas não controla, corrige ou gerencia a aplicação.
- [x] Definir a meta de tamanho da biblioteca como até 10 MB, sujeita a medição e reconciliação com o orçamento do pacote completo.

### Próxima etapa — avaliação técnica, ainda não iniciada
- [ ] Comparar C e C++ para implementação e ABI pública.
- [ ] Comparar toolchains, compiladores e suporte real a Windows 7, x86 e x64.
- [ ] Comparar bibliotecas/dependências com impacto de tamanho, licença, manutenção e segurança.
- [ ] Definir fronteira entre biblioteca Runtime e processo Supervisor sem criar um processo Runtime adicional.
- [ ] Definir API pública, ciclo de vida, callbacks e contrato de eventos.
- [ ] Comparar mecanismos IPC e persistência.
- [ ] Reconciliar tamanho do Runtime SDK, acréscimo por aplicação, Supervisor e pacote total.
- [ ] Criar prova de conceito mínima e medir consumo, latência, estabilidade e tamanho.
- [ ] Testar falha fatal, falha do Diagnostics, desconexão do Supervisor e execução sem internet.

Nenhuma linguagem de implementação, biblioteca de terceiros, IPC, formato de armazenamento ou estrutura física de pastas está aprovada nesta etapa.

## Atualização — linguagem, toolchain e orçamento de tamanho (10/12/2026)

### Etapa aprovada conceitualmente
- [x] Adotar C e C++ para o Runtime.
- [x] Manter ABI C pública e versionada.
- [x] Definir até 10 MB como meta atual da biblioteca Runtime, sujeita a medição e reconciliação dos orçamentos.

### Próxima etapa — ainda sem implementação de produção
1. Definir divisão de responsabilidades entre C e C++.
2. Comparar MinGW-w64/GCC, MSVC e Clang/LLVM com a mesma prova de conceito.
3. Avaliar MSVCRT versus UCRT e toolsets compatíveis com Windows 7.
4. Gerar builds x86 e x64 e testar Windows 7, 10 e 11.
5. Medir DLL Runtime, acréscimo real por aplicação, Supervisor e pacote completo.
6. Medir memória, CPU, latência, inicialização, dependências e estabilidade.
7. Só então aprovar compilador, CRT, bibliotecas, linkagem e distribuição.

A proposta GCC como principal, MSVC para validação e Clang como complemento permanece hipótese, não decisão. A meta de tamanho não autoriza retirar funções essenciais de segurança, privacidade ou preservação.


## Atualização — ABI C v0.1 em preparação

- [x] Criar branch isolada para o contrato experimental.
- [x] Especificar ciclo de vida inicial e códigos de retorno.
- [x] Definir semântica distinta para evento aceito e evento persistido.
- [x] Propor concorrência thread-safe com fila limitada e espera de flush limitada.
- [x] Adicionar cabeçalho público C experimental.
- [x] Adicionar smoke tests de compilação C e C++ e workflow Linux/MSVC.
- [x] Executar CI do cabeçalho em Linux/GCC x64, Windows/MSVC x64 e Windows/MSVC x86.
- [ ] Implementar a DLL Runtime mínima.
- [ ] Testar ABI x86 e x64 e layout das estruturas.
- [ ] Testar integração Python via ctypes.
- [ ] Aprovar formalmente e congelar ABI v0.1 após evidências.

**Limite desta entrega:** o cabeçalho e os testes de compilação não representam Runtime funcional nem validam persistência, concorrência real, desempenho, compatibilidade Windows 7 ou segurança. O contrato permanece experimental.


## Atualização — persistência local

- [x] Comparar conceitualmente binário append-only, SQLite e JSONL.
- [x] Documentar requisitos de framing, durabilidade e recuperação.
- [ ] Implementar protótipos equivalentes dos backends.
- [ ] Medir latência, throughput, footprint, consumo e recuperação.
- [ ] Escolher e versionar o formato de journal com base em evidências.

A proposta do journal binário append-only é hipótese para prova de conceito. ZIP continua sendo formato de empacotamento, não journal ativo. A CI do cabeçalho passou em Linux x64, Windows x64 e Windows x86, mas ainda não existe DLL Runtime funcional.


## Resultado — primeira prova comparativa do journal (2026-12-11)

- [x] Implementar protótipo de formato binário append-only, JSONL e SQLite WAL em Python.
- [x] Testar em GitHub Actions Linux e Windows com 10.000 eventos sintéticos.
- [x] Verificar recuperação completa e truncamento da cauda binária.
- [x] Publicar resultados e limitações em docs/REPORT_2026-12-11_JOURNAL_POC.md.
- [ ] Repetir com variações de lote e carga.
- [ ] Implementar os três backends em C/C++ nativo e medir p50/p95/p99, CPU, RAM, tamanho e recuperação.
- [ ] Testar concorrência, disco cheio, corrupção e encerramento abrupto.
- [ ] Validar Windows 7 SP1/10/11 e x86/x64.

**Conclusão atual:** SQLite foi competitivo e apresentou menor tamanho final neste protótipo; binário teve throughput ligeiramente maior no Linux; JSONL teve maior volume e menor throughput. Como o teste foi escrito em Python e executado em runners virtuais diferentes, nenhum resultado seleciona o backend do Runtime.
