# Plano de entrega utilizável — Diagnostics — 24/12/2026

**Objetivo:** entregar até 24/12/2026 uma versão beta local, instalável e demonstrável do Diagnostics, que registre eventos permitidos de uma aplicação de teste, preserve os registros no disco, detecte falhas de integridade/cauda incompleta e permita consultar o estado e os eventos preservados.

Este plano é um compromisso de escopo para uma primeira entrega utilizável. Não declara o produto completo, compatibilidade universal nem prontidão para produção.

## 1. O que será entregue em 24/12

### Pacote beta local

1. **Runtime nativo x64 para Windows**, distribuído como DLL e header C ABI versionado.
2. **Supervisor local mínimo**, processo independente que recebe cópias/confirmacões do Runtime e registra seu próprio estado. Se o Supervisor estiver indisponível, o Runtime continua com persistência local e informa proteção degradada.
3. **Persistência local**, com eventos permitidos, sequência, integridade e recuperação segura de segmento danificado. O backend será escolhido após a rodada final de comparação e testes; SQLite é candidato forte, não decisão antecipada.
4. **Diagnostics Inspector**, utilitário simples para consultar sessões, eventos, falhas, integridade e estado de proteção. Não será o Manager central completo.
5. **Aplicação de exemplo**, com integração C/C++ demonstrando inicialização, emissão de evento, flush, consulta de status e encerramento.
6. **Pacote portátil de teste**, sem exigir instalação administrativa quando tecnicamente possível, acompanhado de instruções, limitações conhecidas e hashes dos artefatos.

### Fora do escopo desta entrega

- Manager central multiaplicação/multidispositivo.
- Transmissão para servidor, nuvem ou telemetria externa.
- Interface administrativa completa.
- Integração automática com CIO, GED, Ponte ou outros executáveis reais.
- Garantia de compatibilidade com toda versão do Windows, x86 e x64 simultaneamente, ou com todos os PCs antigos antes dos testes em hardware representativo.
- Certificação ISO 9001 ou alegação de conformidade/certificação.

## 2. Critérios objetivos de aceite

A beta só será considerada utilizável se:

- Uma aplicação de exemplo integrar o header e carregar o Runtime sem depender do ambiente de desenvolvimento.
- O Runtime aceitar apenas eventos da allowlist, sem capturar texto livre, caminhos, documentos, dados de engenharia ou dados pessoais.
- A emissão de evento não bloquear indefinidamente a aplicação hospedeira.
- Eventos aceitos forem distinguíveis de eventos gravados, sincronizados e confirmados pelo Supervisor.
- Reiniciar a aplicação permitir recuperar os eventos confirmados e identificar cauda/segmento danificado sem sobrescrever evidências.
- O Supervisor puder ser encerrado inesperadamente sem derrubar a aplicação hospedeira; o estado deve passar a degradado/desconhecido.
- O Inspector conseguir ler a base local e apresentar falhas e estados sem alterar os dados originais.
- O pacote funcionar em uma instalação limpa do Windows alvo declarado, sem ferramentas de desenvolvimento instaladas.
- CI validar build e testes automatizados em Windows e Ubuntu; testes Windows em x86/Windows 7 serão declarados separadamente e não presumidos.
- O pacote, dependências, consumo de RAM/CPU e incremento de tamanho forem medidos e publicados.

## 3. Sequência até a data-limite

| Período | Entrega verificável | Condição para avançar |
|---|---|---|
| 11–13/12 | Fechar testes de recuperação/rotação e falhas; fechar contrato mínimo Runtime/ABI e decisão provisória do journal | CI Windows + Ubuntu verde e limites documentados |
| 14–16/12 | Implementar esqueleto nativo do Runtime: init, emit, flush, status, shutdown; fila limitada e filtro de eventos | Aplicação de exemplo compila, integra e executa |
| 17–19/12 | Persistência local real, sequência, integridade, recuperação e reconciliação mínima com Supervisor | Reinício recupera dados e falhas não derrubam a aplicação |
| 20–21/12 | Supervisor mínimo e Inspector de leitura; pacote portátil | Teste ponta a ponta sem IDE/toolchain no computador de execução |
| 22/12 | Testes de falha, privacidade, recursos e instalação limpa | Nenhuma falha crítica aberta; limitações explícitas |
| 23/12 | Correções, documentação, hashes e Release Candidate | Checklist de aceite integral ou bloqueios identificados |
| 24/12 | Publicar beta utilizável e relatório de validação | Artefatos reproduzíveis e instruções de teste |

As datas são metas de execução, não resultados já alcançados. Se uma etapa crítica falhar, reduzir escopo de forma explícita em vez de ocultar a falha.

## 4. Ordem de prioridade

1. Não prejudicar nem controlar a aplicação hospedeira.
2. Preservar evidências e não declarar persistência sem confirmação.
3. Privacidade por allowlist e sanitização.
4. Executar em Windows sem toolchain instalada.
5. Medir impacto, tamanho e recursos.
6. Ergonomia e interface visual.

Não remover segurança, privacidade ou integridade apenas para atingir tamanho ou prazo.

## 5. Riscos que podem afetar 24/12

- O ABI atual é experimental e os testes atuais validam compilação do header, não uma DLL Runtime real.
- O benchmark de journal é uma comparação experimental; ainda não é a persistência do Runtime.
- Os testes atuais de rotação usam falhas controladas e filesystem local de CI; não provam perda real de energia, disco cheio, SMB/NFS ou hardware antigo.
- Supervisor/IPC ainda precisa de implementação e testes ponta a ponta.
- Windows 7, x86 e PCs antigos da EGT ainda precisam de validação específica.
- A meta de tamanho do Runtime e do pacote deve ser medida com binários reais, não estimada pelo benchmark.

## 6. Regra de comunicação do progresso

Cada marco será reportado como **implementado**, **CI aprovado**, **artefato inspecionado** ou **testado em máquina real** — sem misturar esses estados. Uma etapa só será considerada concluída quando houver evidência compatível com o critério correspondente.

## 7. Estado inicial em 11/12

- POC nativa de journal: testes automatizados aprovados em Ubuntu x64 e Windows x64 para truncamento exaustivo, locking multiprocesso, recuperação, quarentena e idempotência.
- Testes de colisão de quarentena e falha na criação do novo segmento: adicionados ao código e aguardando CI.
- Runtime nativo, Supervisor funcional, Inspector e pacote beta: ainda não entregues.
