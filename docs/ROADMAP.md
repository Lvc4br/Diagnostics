# Plano de desenvolvimento — Diagnostics

**Estado atual:** planejamento e especificação. Nenhuma implementação do Runtime ou Manager foi iniciada.

## Fase 0 — Fundação e especificação

- [x] Criar repositório único Diagnostics.
- [x] Definir Runtime como primeira entrega e Manager como etapa futura.
- [x] Consolidar objetivo, rastreabilidade, privacidade e requisitos de falha fatal.
- [ ] Aprovar Windows mínimo e arquiteturas.
- [ ] Fechar definição mensurável do limite de 10 MB.
- [ ] Decidir política do Supervisor.
- [ ] Decidir linguagens, persistência e IPC.
- [ ] Definir contrato versionado do relatório.
- [ ] Definir matriz de compatibilidade e critérios de aceite.

**Saída:** especificação técnica aprovada, com decisões rastreadas.

## Fase 1 — Provas técnicas (sem integração em produção)

- comparar implementações mínimas de Core;
- medir memória, CPU, latência e tamanho;
- testar fila limitada e persistência incremental;
- simular encerramento do processo, falha de escrita e desconexão IPC;
- testar sanitização e allowlist;
- validar compatibilidade nos sistemas operacionais e arquiteturas aprovados.

**Saída:** relatório comparativo e arquitetura selecionada com evidências.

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

## Fase 4 — Integração piloto no CIO/Ponte

- adapter específico do CIO;
- instrumentar tarefas, atividades, operações e dependências selecionadas;
- validar que nenhuma informação de engenharia ou dado pessoal é registrado;
- comparar desempenho e tamanho do executável com e sem Diagnostics;
- validar comportamento sem internet;
- revisar logs com casos reais anonimizados.

**Saída:** piloto controlado e documentação de integração.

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

Não avançar de fase se os critérios da fase anterior não forem demonstrados. Não integrar ao CIO antes de validar impacto, privacidade, compatibilidade e comportamento de falha.
