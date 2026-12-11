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
6. **Pacote SDK portátil reutilizável**, com Runtime, header C ABI, export CMake, exemplo C, Inspector e ZIP, sem exigir instalação administrativa quando tecnicamente possível, acompanhado de instruções, limitações conhecidas e hashes dos artefatos.
7. **Piloto CIO**, primeiro consumidor real via adaptador `ctypes`, com eventos de ciclo de vida e comportamento degradado seguro quando o Runtime não estiver presente.

### Fora do escopo desta entrega

- Manager central multiaplicação/multidispositivo.
- Transmissão para servidor, nuvem ou telemetria externa.
- Interface administrativa completa.
- Integrações de produção com GED, Ponte e outros executáveis. O piloto inicial do CIO é permitido, mas não será considerado integração de produção.
- Garantia de compatibilidade com toda versão do Windows, x86 e x64 simultaneamente, ou com todos os PCs antigos antes dos testes em hardware representativo.
- Certificação ISO 9001 ou alegação de conformidade/certificação.

## 2. Critérios objetivos de aceite

A beta só será considerada utilizável se:

- Uma aplicação de exemplo integrar o header e carregar o Runtime sem depender do ambiente de desenvolvimento.
- O Runtime aceitar apenas eventos da allowlist, sem capturar texto livre, caminhos, documentos, dados de engenharia ou dados pessoais.
- A emissão de evento não bloquear indefinidamente a aplicação hospedeira.
- Eventos aceitos forem distinguíveis de eventos gravados/sincronizados; a confirmação independente do Supervisor será apresentada separadamente e só será exigida quando a integração do Supervisor estiver ativa.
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

- O ABI permanece experimental. Já existe uma primeira DLL Runtime e aplicação de exemplo; a revisão mais recente ainda está aguardando CI Windows/Ubuntu.
- O benchmark de journal continua sendo comparação experimental; a persistência inicial do Runtime é um journal binário próprio provisório, ainda sem decisão definitiva de backend.
- Os testes atuais de rotação usam falhas controladas e filesystem local de CI; não provam perda real de energia, disco cheio, SMB/NFS ou hardware antigo.
- O Supervisor e a primeira ponte Runtime → Supervisor já foram implementados e passaram pelo teste ponta a ponta em CI Windows x64 e Ubuntu x64. O replay durável v2 passou no E2E Windows x64 CI ([run 48854585593](https://github.com/Lvc4br/Diagnostics/actions/runs/48854585593)); autenticação criptográfica por sessão, anti-replay criptográfico, índice geral de deduplicação, reconciliação completa e validação em hardware EGT permanecem pendentes. A beta deve identificar explicitamente quando a proteção independente ainda não estiver disponível.
- Windows 7, x86 e PCs antigos da EGT ainda precisam de validação específica.
- A meta de tamanho do Runtime e do pacote deve ser medida com binários reais, não estimada pelo benchmark.

## 6. Regra de comunicação do progresso

Cada marco será reportado como **implementado**, **CI aprovado**, **artefato inspecionado** ou **testado em máquina real** — sem misturar esses estados. Uma etapa só será considerada concluída quando houver evidência compatível com o critério correspondente.

## 7. Estado atualizado em 11/12

- POC nativa de journal: testes automatizados aprovados em Ubuntu x64 e Windows x64 para truncamento exaustivo, locking multiprocesso, recuperação, quarentena, idempotência, colisão e falha na criação do novo segmento.
- Runtime nativo inicial: implementação criada com ABI C, fila limitada, thread de persistência, journal binário com sequência/timestamp/CRC32, flush, status e recuperação após reinício.
- Aplicação C de smoke test: cobre inicialização, rejeição de eventos inválidos, emissão, flush, status, shutdown, reabertura e recusa de journal com cauda incompleta sem modificar o arquivo.
- Uma rodada anterior do Runtime compilou e passou smoke test em Windows x64 e Ubuntu x64. Revisões posteriores adicionaram timestamp, allowlist explícita e Inspector; CI correspondente está pendente.
- Artefatos da primeira rodada do Runtime: DLL Windows 61.440 bytes e executável C 12.288 bytes; biblioteca Linux 38.712 bytes e exemplo 16.392 bytes. São medidas preliminares daquela revisão, não tamanho final do pacote.
- Inspector: utilitário CLI somente leitura criado para validar e listar metadados do journal; aguardando CI.
- Limitações ainda abertas: Runtime não tem Supervisor/IPC, rotação/quarentena integrada, criptografia, Manager, política de retenção nem teste em Windows 7/x86/hardware EGT.
- Pacote portátil de beta e teste em máquina limpa: ainda não entregues.


## 8. Atualização — pacote reutilizável e piloto CIO

- Criada branch `feature/reusable-sdk-package` e PR draft #5 para o Diagnostics.
- O CMake instala/exporta o alvo `Diagnostics::Runtime`, header C ABI e metadados `find_package`; consumidor C externo foi adicionado para validar descoberta e link.
- CI foi ampliado para validar instalação, smoke test do pacote, consumidor CMake externo e ZIP em Windows/Ubuntu. A primeira rodada identificou ajustes necessários no workflow/CPack; a rodada corrigida ainda está em execução.
- Criada branch `feature/cio-diagnostics-pilot` e PR draft #17 no CIO.
- O CIO tem adaptador opcional `ctypes`, valida versão ABI, registra início/encerramento e não falha quando a DLL não existe. O build inclui a DLL quando fornecida em `vendor/diagnostics/diagnostics_runtime.dll`.
- O pacote nativo ainda não foi inspecionado como ZIP final nem executado dentro do CIO. A integração efetiva permanece pendente de CI verde, artefato disponível e teste ponta a ponta.
- A compatibilidade para servidores é pela biblioteca carregada dentro de cada processo e diretório de dados independente; o pacote atual não instala um serviço/daemon e não substitui o Supervisor, ainda pendente.


## 9. Atualização de validação — 11/12/2026 (substitui o estado provisório da seção 8)

- O pacote SDK 0.1.0 passou no workflow [48836710127](https://github.com/Lvc4br/Diagnostics/actions/runs/48836710127), com jobs Windows x64 e Ubuntu x64 aprovados.
- Nas duas plataformas passaram build, CTest, instalação, smoke test do pacote instalado, Inspector, consumidor CMake externo, geração ZIP e upload do artefato.
- Os ZIPs de Actions foram baixados e inspecionados. O ZIP interno Windows tem 352.636 bytes; o ZIP interno Ubuntu tem 31.433 bytes. A DLL Runtime Windows tem 248.320 bytes e a biblioteca Linux 43.144 bytes. Hashes completos no [relatório SDK + CIO](REPORT_2026-12-11_SDK_CIO_STATUS.md).
- Os artefatos de Actions têm expiração prevista para 25/12/2026; arquivar antes dessa data se necessário.
- O CIO passou no workflow de testes [48836756402](https://github.com/Lvc4br/ponte/actions/runs/48836756402): Windows e Ubuntu, Python 3.11, 3.12 e 3.13.
- O workflow de build [48836756405](https://github.com/Lvc4br/ponte/actions/runs/48836756405) já havia concluído instalação, sintaxe e testes, mas o passo de geração do executável estava em execução na última consulta. Não declarar o CIO empacotado até o workflow concluir.
- A DLL real ainda não foi incorporada e testada dentro do CIO.exe; isso é o próximo teste ponta a ponta.
- Supervisor/IPC, Manager, criptografia, transmissão, retenção, Windows 7, x86 e validação em hardware EGT continuam pendentes.


### Aditivo — build CIO concluído

- Workflow [48836756405](https://github.com/Lvc4br/ponte/actions/runs/48836756405) terminou com sucesso.
- Artefato [CIO-Windows-Python313](https://github.com/Lvc4br/ponte/actions/runs/48836756405/artifacts/16552710307) publicado e inspecionado: contém `CIO.exe` de 111.495.036 bytes.
- SHA-256 do executável: `3c2b325293e7f3c79c8e5e9c2a282742a1cb026c5035cf58132fb355256984df`.
- Esse build foi feito sem `vendor/diagnostics/diagnostics_runtime.dll`; portanto, o CIO com Diagnostics nativo continua pendente.
- Próximo critério de aceite do piloto: incorporar a DLL oficial, reconstruir o CIO, executar o executável e validar journal via Inspector. A existência do EXE e o sucesso do build não substituem o teste de execução em máquina Windows.


## 10. Aditivo — pacote CIO com DLL e próximo marco Supervisor (11/12/2026)

- Diagnostics prerelease [runtime-v0.1.0-experimental-ci2](https://github.com/Lvc4br/Diagnostics/releases/tag/runtime-v0.1.0-experimental-ci2) publicada com DLL, Inspector, header C ABI e checksum.
- CIO baixou SDK versionado e validou os hashes no CI.
- Testes CIO [48839192471](https://github.com/Lvc4br/ponte/actions/runs/48839192471): 6/6 jobs aprovados; DLL real carregada nos três jobs Windows; journal com eventos 1 e 6 validado pelo Inspector.
- Build CIO [48839192516](https://github.com/Lvc4br/ponte/actions/runs/48839192516): sucesso; DLL incluída estruturalmente no bundle PyInstaller; CIO.exe 111.613.691 bytes, SHA-256 `db8d2c931bd9dbbb22026e82ec62c05f3cae3665978c36e5beeedf4c9a5e6d05`.
- Um modo headless `--diagnostics-self-test` e passos de CI foram adicionados para inspecionar o bundle, executar o CIO.exe empacotado e validar o journal com Inspector. Run [48840802971](https://github.com/Lvc4br/ponte/actions/runs/48840802971) em andamento na última consulta; não declarar smoke test empacotado aprovado antes do sucesso.
- Nova especificação [SUPERVISOR_MVP_SPEC.md](SUPERVISOR_MVP_SPEC.md) define processo independente por instância no MVP, named pipe local, handshake, ACK após persistência durável independente, reconexão idempotente, limites de recursos e testes de falha. É especificação, ainda não implementação.
- Próximo desenvolvimento após o smoke test: implementar named pipe e Supervisor mínimo Windows x64, com journal independente e ACK pós-persistência. Sem Manager, serviço Windows, rede ou controle do aplicativo nesta etapa.


## 10. Atualização de implementação — 11/12/2026

- Runtime: ABI C nativa e journal local continuam validados em Windows x64 e Ubuntu x64.
- Supervisor: processo independente Windows x64 com Named Pipe local, validação do SID do processo cliente, journal independente e ACK após gravação/flush.
- Ponte Runtime → Supervisor: API C ABI aditiva para configurar pipe; worker do Runtime encaminha eventos após persistência local, com espera limitada e estado NORMAL/DEGRADED. O teste ponta a ponta que inicia Supervisor real, emite um evento no Runtime e verifica ACK/journal passou em CI Windows x64 e Ubuntu x64 (run [48846637142](https://github.com/Lvc4br/Diagnostics/actions/runs/48846637142)).
- Manager: importação offline de journals binários do Supervisor com validação de frames/CRC32 e entrada no mesmo pipeline de validação, backup e SHA-256. Foi adicionada estrutura local de projetos, dispositivos, catálogo de eventos, fila de ocorrências priorizadas e CLI; a matriz CI passou em 6/6 combinações Windows/Ubuntu × Python 3.11/3.12/3.13 ([run 48849066616](https://github.com/Lvc4br/Diagnostics/actions/runs/48849066616)).
- CIO: teste do executável empacotado com DLL incluída passou no CI; Inspector validou os dois eventos de ciclo de vida. Build e testes [48845717947](https://github.com/Lvc4br/ponte/actions/runs/48845717947) e [48845717965](https://github.com/Lvc4br/ponte/actions/runs/48845717965).
- Limites: o Manager ainda não tem interface visual, listener remoto/TLS, multiusuário, retenção ou restauração operacional. A ponte Runtime/Supervisor ainda não reenvia eventos antigos após reinício e não usa MAC/segredo criptográfico de sessão. Windows 7, x86 Runtime e PCs EGT antigos não estão validados.
