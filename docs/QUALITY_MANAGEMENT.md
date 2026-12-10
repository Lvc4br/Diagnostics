# Gestão da qualidade — Diagnostics

**Data:** 10/12/2026  
**Estado:** diretriz de projeto aprovada conceitualmente; análise formal de conformidade pendente.

## 1. Objetivo

A qualidade deve fazer parte de todo o ciclo de vida do Diagnostics: requisitos, arquitetura, implementação, integração, testes, distribuição, operação, manutenção e melhoria.

O projeto buscará alinhamento com os requisitos aplicáveis da ABNT NBR ISO 9001, utilizando a edição vigente e uma cópia oficial controlada como referência. A edição, eventuais transições e aplicabilidade deverão ser confirmadas documentalmente antes de qualquer declaração formal de conformidade.

Esta diretriz não significa que o produto ou a organização estejam certificados. A ISO 9001 trata de sistema de gestão da qualidade; não substitui normas específicas de segurança de software, criptografia, privacidade ou engenharia de confiabilidade.

## 2. Princípios de qualidade do produto

- Requisitos rastreáveis e aprovados.
- Riscos identificados e tratados durante todo o desenvolvimento.
- Mudanças controladas e justificadas.
- Verificação e validação independentes sempre que possível.
- Evidências reproduzíveis de testes e benchmarks.
- Tratamento de não conformidades e prevenção de recorrência.
- Proteção de dados e segurança desde a concepção.
- Compatibilidade e desempenho comprovados, não presumidos.
- Comunicação transparente de limitações e riscos residuais.

## 3. Ciclo de vida controlado

Cada requisito relevante deve seguir:
1. identificação e origem;
2. especificação verificável;
3. análise de risco;
4. decisão de arquitetura;
5. implementação controlada;
6. revisão;
7. verificação por testes;
8. validação em ambiente representativo;
9. registro de evidências;
10. aprovação de versão ou registro de não conformidade.

## 4. Rastreabilidade

Manter ligação entre:
- requisito;
- risco relacionado;
- decisão arquitetural;
- componente afetado;
- alteração/commit;
- teste;
- resultado;
- evidência;
- versão liberada.

Uma funcionalidade sem critério de aceite verificável não deve ser considerada concluída.

## 5. Testes e validação

A estratégia deverá incluir, conforme aplicável:
- testes unitários, integração e sistema;
- testes de falha induzida;
- testes de carga e limites de recursos;
- compatibilidade Windows x86/x64;
- testes em máquinas fracas e discos lentos;
- testes de privacidade, allowlist e sanitização;
- integridade, autenticação e criptografia;
- recuperação após interrupção;
- validação de backup e restauração;
- testes de regressão;
- testes de instalação, atualização e remoção.

A validação deve demonstrar que o produto atende ao uso pretendido sem efeitos operacionais inaceitáveis. Resultados devem incluir ambiente, versão, procedimento, dados de teste, resultado esperado, resultado observado e limitações.

## 6. Controle de documentos e versões

Documentos devem possuir nome, escopo, estado (proposta, aprovado conceitualmente, aprovado para implementação, implementado, verificado), data e histórico de alterações. Uma proposta não pode ser apresentada como decisão final. Catálogos e esquemas devem ser versionados e compatíveis com registros históricos.

## 7. Não conformidades e melhoria

Falhas de produto, desvios de requisito, testes reprovados e incidentes devem ser registrados. A análise deve distinguir causa confirmada de hipótese, definir contenção, correção, ação corretiva, responsável e evidência de eficácia.

## 8. Critérios para liberação

Não liberar uma versão se:
- houver risco crítico sem tratamento ou aceitação explícita;
- testes essenciais estiverem ausentes ou reprovados;
- compatibilidade declarada não tiver evidência;
- houver vazamento de dados proibidos;
- a aplicação monitorada puder ser derrubada por falha do Diagnostics;
- a exclusão local puder ocorrer sem backup central verificável;
- documentação e artefatos não corresponderem à versão testada.

## 9. Pendências para formalização

- confirmar edição vigente e requisitos aplicáveis na cópia oficial da ABNT NBR ISO 9001;
- definir escopo organizacional do sistema de gestão da qualidade, caso se busque certificação;
- definir responsáveis, aprovadores e autoridade de liberação;
- definir escalas de risco, objetivos e métricas;
- definir processo de auditoria e retenção de evidências;
- mapear requisitos da norma a processos e documentos do projeto.

**Regra:** não declarar “certificado”, “conforme” ou “atende integralmente” sem avaliação formal e evidências apropriadas.
