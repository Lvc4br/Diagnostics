# Relatório de avanço — Supervisor e Manager MVP

**Data:** 11/12/2026  
**Repositório:** `Lvc4br/Diagnostics`  
**Branch:** `feature/supervisor-manager-mvp`  
**PR:** [#6 — Supervisor and Manager MVP prototypes](https://github.com/Lvc4br/Diagnostics/pull/6) — Draft  
**Base:** `feature/reusable-sdk-package`

## 1. Resumo executivo

O projeto avançou além do Runtime. Foram adicionados dois componentes separados no repositório Diagnostics: um protótipo nativo de Supervisor para Windows e um núcleo offline do Manager. O objetivo desta etapa foi transformar a arquitetura documentada em componentes executáveis e testáveis, sem declarar o produto pronto para produção.

**Estado validado:** o pacote Windows Runtime + Supervisor foi inspecionado no CI [48849066708](https://github.com/Lvc4br/Diagnostics/actions/runs/48849066708); a integração Runtime → Supervisor v1 passou no E2E Windows x64. O protocolo v2 com identidade persistente, high-water mark e replay passou no E2E Windows x64, incluindo reinício do Runtime/Supervisor e preservação dos dois eventos sem duplicação ([run 48854585593](https://github.com/Lvc4br/Diagnostics/actions/runs/48854585593)). O Manager v2 importer passou em 6/6 combinações Windows/Ubuntu × Python 3.11/3.12/3.13 no run [48855540979](https://github.com/Lvc4br/Diagnostics/actions/runs/48855540979).

O piloto CIO está fechado no CI: o executável empacotado contém a DLL, executou em modo headless e o Inspector confirmou exatamente os eventos de início e encerramento nos workflows [48845717947](https://github.com/Lvc4br/ponte/actions/runs/48845717947) e [48845717965](https://github.com/Lvc4br/ponte/actions/runs/48845717965). Teste interativo em estação EGT e medições de recursos ainda estão pendentes.

## 2. Supervisor — implementação realizada

Arquivos principais:
- `supervisor/src/supervisor.cpp` — processo independente e servidor Named Pipe;
- `supervisor/tests/supervisor_smoke.cpp` — cliente de teste que inicia o Supervisor e exercita o protocolo;
- `supervisor/README.md` — limites e instruções;
- `docs/SUPERVISOR_MVP_SPEC.md` — especificação e estado atualizado.

Comportamento implementado:
1. Processo independente, sem GUI e sem controlar o processo hospedeiro.
2. Named Pipe local no namespace Diagnostics; clientes remotos são rejeitados.
3. DACL restrita ao SID do usuário Windows que executa o Supervisor.
4. SID do processo cliente comparado ao SID do Supervisor por meio da identidade do processo associado ao pipe.
5. Frames binários fixos e versionados com IDs de instância/sessão, sequência, ID do evento, códigos allowlisted e CRC32.
6. Journal separado `supervisor-events.bin`.
7. ACK emitido somente depois de `WriteFile` e `FlushFileBuffers` retornarem sucesso.
8. Smoke test realiza HELLO, envia um evento, recebe ACK e confirma a gravação do journal.

### Validação

Workflow [Runtime native POC — run 48845303480](https://github.com/Lvc4br/Diagnostics/actions/runs/48845303480): **success** em Windows x64 e Ubuntu x64. No job Windows, compilação, CTest (incluindo `supervisor_named_pipe_smoke` e `runtime_smoke`), instalação, smoke test do pacote instalado, consumidor CMake externo, ZIP e upload do artefato foram concluídos.

A ponte Runtime → Supervisor está implementada. O Runtime mantém identidade aleatória estável em `runtime-instance.bin`, usa a sequência persistente do journal e consulta no HELLO_ACK o high-water mark reconstruído pelo Supervisor. O worker reenvia registros pendentes em sequência, um por vez, sem carregar o histórico inteiro em memória. O protocolo v2 e o novo E2E de reinicialização passaram no CI Windows x64 no run [48855540832](https://github.com/Lvc4br/Diagnostics/actions/runs/48855540832). A falha encontrada foi corrigida abrindo o journal com acesso append-only, impedindo sobrescrita do primeiro evento ao reiniciar o Supervisor.

Limites: autenticação atual verifica SID do mesmo usuário; ainda não existe segredo criptográfico/MAC por sessão. Deduplicação persistente verifica a última sequência comprometida; não existe índice histórico geral. CRC32 detecta corrupção acidental, não adulteração maliciosa. Quotas, reconciliação completa, recuperação de cauda corrompida, testes de queda de energia e medições em hardware EGT continuam pendentes.

## 3. Manager — núcleo offline implementado

Arquivos principais:
- `manager/manager_core.py` — validação, armazenamento e autorização;
- `manager/tests/test_manager_core.py` — testes automatizados;
- `manager/README.md` — limites do protótipo;
- `docs/MANAGER_MVP_SPEC.md` — contrato de dados e autorização;
- `.github/workflows/manager-core.yml` — matriz automatizada.

Comportamento implementado:
1. Armazenamento local de metadados em SQLite e arquivos de dossiê separados.
2. Envelope JSON versionado com allowlist estrita e limite de 4 MiB/10.000 eventos.
3. Rejeição de campos desconhecidos, chaves JSON duplicadas, IDs de evento repetidos, códigos não permitidos e valores inválidos.
4. Cópia de entrada e backup independentes.
5. Verificação SHA-256 do pacote, cópia armazenada e backup.
6. Autorização HMAC-SHA256 individual, vinculada ao ID/hash do pacote, versão do schema, backup ID e estados de validação/backup.
7. Na verificação do token, o Manager revalida o estado no banco, a cópia recebida e o backup atual.
8. O Manager nunca exclui arquivos. O chamador só pode considerar a exclusão do pacote exato se o token for válido e a verificação atual passar.

### Validação

Workflow [Manager core tests — run 48845303644](https://github.com/Lvc4br/Diagnostics/actions/runs/48845303644): **success** nas seis combinações de sistema e Python: Windows/Ubuntu × Python 3.11, 3.12 e 3.13. A matriz executa seis casos de teste por combinação, incluindo autorização de pacote, rejeição de campos extras, duplicidade, código não permitido, backup adulterado e chaves JSON duplicadas.

Correções encontradas durante os testes: conexões SQLite precisavam ser explicitamente fechadas para permitir limpeza de diretórios no Windows; isso foi corrigido e a matriz completa passou. Também foram adicionadas verificações para impedir autorização se o backup ou a cópia armazenada tiver sido alterada.

Limites: o Manager ainda é apenas um núcleo local/offline. Não há listener HTTP, TLS, transporte remoto, autenticação multiusuário, RBAC, interface administrativa, repositório visual de projetos/dispositivos, catálogo de classificação, política de retenção, restauração testada ou trilha de auditoria exportável. A chave HMAC local ainda precisa de ACLs e ciclo de vida de produção. HMAC não cifra os dossiês.

## 4. Correções do piloto CIO

Repositório: `Lvc4br/ponte`, branch `feature/cio-diagnostics-pilot`, [PR #17](https://github.com/Lvc4br/ponte/pull/17).

Correções feitas:
- argumentos `--add-binary` do PyInstaller agora mantêm o caminho entre aspas, inclusive quando contém espaços;
- verificação da DLL usa busca literal por `diagnostics_runtime.dll`, evitando erro de escape na expressão regular;
- etapa de smoke usa `Start-Process -Wait -PassThru` para capturar o código de saída do executável GUI.

Workflows [48845717947](https://github.com/Lvc4br/ponte/actions/runs/48845717947) e [48845717965](https://github.com/Lvc4br/ponte/actions/runs/48845717965) passaram. A DLL foi confirmada dentro do bundle PyInstaller; o CIO.exe empacotado foi executado em modo headless; o Inspector validou exatamente dois eventos (início e encerramento); os testes automatizados passaram em seis combinações Windows/Ubuntu × Python 3.11/3.12/3.13. O artefato foi publicado. Permanecem pendentes teste interativo em estação EGT e medições de CPU, RAM e latência.

## 5. Estrutura atual no repositório Diagnostics

| Componente | Situação |
|---|---|
| Runtime SDK | Experimental; CI aprovado em Windows x64 e Ubuntu x64 |
| Supervisor Windows | Protótipo de Named Pipe/journal; smoke CI aprovado |
| Ponte Runtime → Supervisor | Protocolo v2 e replay após reinício aprovados no E2E Windows x64 ([48854585593](https://github.com/Lvc4br/Diagnostics/actions/runs/48854585593)) |
| Manager core offline | Projetos/dispositivos, fila, CLI e importador Supervisor v2; 6/6 CI aprovadas no run 48852929794 |
| Manager remoto/TLS | Pendente |
| UI administrativa do Manager | Pendente |
| Dossiê diário/emergência completo | Parcial/documentado; integração pendente |
| Criptografia de conteúdo e assinatura | Pendente |
| Autorização central de exclusão com backup/restore operacional | Protótipo local; integração final pendente |
| Windows 7, x86 e hardware EGT | Não validados |

## 6. Riscos e decisões que não devem ser confundidos

- Um ACK do Supervisor confirma somente a persistência que o protótipo conseguiu executar no journal local; não significa backup central.
- O Manager atual gera autorização com chave local. Não representa ainda uma identidade central remota nem substitui o processo de backup corporativo.
- SHA-256 verifica integridade; HMAC autentica a autorização relativa à chave local; nenhum dos dois cifra o conteúdo.
- `FlushFileBuffers` é usado como primitiva de persistência, mas não prova sobrevivência a toda falha física, cache de controlador ou perda de energia.
- A execução em runner Windows x64 não prova compatibilidade com Windows 7, x86, servidores EGT ou computadores antigos.
- O Diagnostics deve continuar passivo: não reiniciar, corrigir, encerrar ou controlar aplicações.
- A exclusão local permanece bloqueada sem autorização específica e verificação das cópias centrais.

## 7. Próximas etapas técnicas

1. Implementar replay durável dos eventos locais não confirmados ao Supervisor após reconexão/reinício, com ACK persistente, deduplicação e reconciliação sem perda.
2. Substituir a autenticação IPC provisória por segredo de sessão, MAC e proteção anti-replay; revisar ACLs e ciclo de vida de chaves.
3. Implementar primeiro a autenticação IPC v3 entre Runtime e Supervisor com handoff seguro de segredo, HMAC-SHA-256, desafio/resposta e anti-replay; seguir o [projeto de autenticação](SUPERVISOR_IPC_AUTH_DESIGN.md). Depois, criar transporte Manager ← Supervisor/arquivo.
4. Desenvolver a interface administrativa do Manager com projetos como repositórios, áreas Normal/Backup/Recorrentes, dispositivos, filtros e fila de prioridade.
5. Acrescentar trilha de auditoria das mudanças de estado, política de retenção e teste real de restauração; validar autorização de exclusão ponta a ponta.
6. Completar dossiês diários e de emergência, incluindo contexto permitido antes/durante/depois, sem conteúdo de engenharia ou dados pessoais.
7. Medir CPU, memória, latência, tamanho e impacto em computadores representativos da EGT.
8. Validar Windows 7 SP1, x86 e Windows Server como gates separados; não assumir compatibilidade a partir dos runners x64.
9. Testar manualmente o CIO.exe em estação EGT, incluindo ausência/falha do Runtime e interação normal do aplicativo.

## 8. Conclusão

O Diagnostics já não é apenas Runtime: há um primeiro Supervisor independente funcional em CI e um núcleo Manager offline com validação, backup e autorização verificável. A arquitetura de três componentes começou a se materializar em código, com separação de responsabilidades e testes reproduzíveis.

Ainda não existe fluxo integrado Runtime → Supervisor → Manager. A etapa seguinte deve priorizar a ponte e os controles de segurança/reconciliação antes de ampliar coleta ou transmitir dados. O produto permanece experimental e não deve ser implantado em produção.

**PR de implementação:** [Diagnostics #6](https://github.com/Lvc4br/Diagnostics/pull/6) — Draft, sem merge.  
**PR do piloto CIO:** [ponte #17](https://github.com/Lvc4br/ponte/pull/17) — Draft, sem merge.

## 9. Addendum — Runtime/Supervisor bridge and Manager journal import

**Updated:** 11/12/2026, later CI runs.

### Runtime → Supervisor
- Added the additive C ABI function `diag_supervisor_configure`; the caller supplies a local Diagnostics Named Pipe before emitting events.
- Runtime persists the event locally first. Its worker then attempts a bounded Named Pipe exchange; the host caller does not perform IPC.
- One short-lived session is used per event in this MVP. GUIDs identify Runtime instance, session and event. A valid ACK is required before `diag_status.supervisor_state` becomes NORMAL; connection/ACK failure marks it DEGRADED.
- `diag_flush` continues to mean Runtime-local persistence only, not Supervisor ACK.
- Added `supervisor/tests/runtime_supervisor_smoke.cpp`, which launches the real Supervisor, configures the Runtime, emits an event, waits for ACK, shuts down and verifies the independent 104-byte Supervisor frame.
- CI run [48846637142](https://github.com/Lvc4br/Diagnostics/actions/runs/48846637142) passed Windows x64 and Ubuntu x64. The Windows job ran the Runtime → Supervisor end-to-end CTest; Ubuntu validated the portable Runtime build/tests, installation, consumer, ZIP and artifact. The Supervisor executable itself is Windows-only in this MVP. The Windows Test step passed with the end-to-end target registered.
- The dedicated Manager importer matrix [48847051430](https://github.com/Lvc4br/Diagnostics/actions/runs/48847051430) passed all six combinations: Windows and Ubuntu with Python 3.11, 3.12 and 3.13.

Limitations: one session per event is inefficient; no durable replay of unacknowledged prior events after process restart, no cryptographic session secret/MAC, no persistent anti-replay/deduplication, no journal reconciliation, and no Manager network transport. CRC32 is not cryptographic authentication. Windows 7/x86 and EGT hardware are not validated by this x64 test.

### Supervisor → Manager offline ingestion
- Added `manager/supervisor_import.py` and `DiagnosticsManager.ingest_supervisor_journal(...)`.
- The importer parses exact 104-byte v1 EVENT frames and validates frame headers, CRC32, Runtime-instance consistency, unique session/event IDs, sequence, timestamps and allowlisted fields.
- The caller must provide the configured anonymous installation UUID; the importer does not infer identity from hardware or machine/account data.
- It sets protection state to UNKNOWN because the Supervisor wire frame does not carry a complete end-to-end protection snapshot.
- Successful import enters the existing Manager validation, SQLite metadata, separate backup and SHA-256 verification path. The source journal is never deleted.
- Added tests for successful import, truncated/corrupted frames, duplicate sessions, mixed Runtime instances, disallowed codes and Manager backup creation.
- This is offline file ingestion, not live network delivery. It does not prove cryptographic authenticity of the Supervisor journal.

### CIO pilot closure
- CIO build workflow [48845717947](https://github.com/Lvc4br/ponte/actions/runs/48845717947) passed all steps: DLL inside PyInstaller bundle, packaged executable headless self-test, Inspector validation and artifact publication.
- Automated CIO tests [48845717965](https://github.com/Lvc4br/ponte/actions/runs/48845717965) passed all six OS/Python combinations.
- Published artifact ID: `16557071386`, name `CIO-Windows-Python313`, ZIP size 110,870,353 bytes. Downloaded and inspected ZIP contains `CIO.exe` (111,615,619 bytes), SHA-256 `a59c650e67193fd2abbd9eb553e4612ed480f61b52671bbbf6f2cd7ca9e4b60b`. The CI smoke validated the embedded DLL and two lifecycle events using the Inspector.
- This closes the packaged CI smoke test, not a manual interactive test on an EGT workstation. The executable remains larger than the historical 100 MB goal; the base CIO already exceeds that target.


## 10. Manager repository model — implementation added, CI pending

The offline Manager core has been extended beyond package storage:

- **Projects:** registration/listing by random UUID, unique short key and display name.
- **Devices:** registration/listing by configured anonymous UUID, assigned to one active project. Identity is not inferred from hardware, username or hostname.
- **Project-bound ingestion:** a package associated with a project is rejected unless its device is already registered to that project. Unassigned inbox ingestion remains available.
- **Versioned event catalogue:** initial v1 labels for lifecycle, operation, warning, error and fatal event codes.
- **Occurrence queue:** one occurrence per accepted event, linked to package/device/project, with priority derived from severity and states NEW, ACKNOWLEDGED, IN_PROGRESS and RESOLVED. The queue sorts by priority and event time.
- **Administrative boundary:** occurrence state changes are Manager metadata only; no command is sent to the monitored application.
- **Failure cleanup:** package and backup files created during ingestion are removed if the database transaction fails; partial files are removed if fsync fails.
- **Local CLI:** `python -m manager.cli` supports initialization, project/device registration and listing, dossier/Supervisor import, prioritized queue listing, occurrence-state updates and package-specific deletion authorization (token only; no deletion).

New/expanded tests cover project/device registration and listing, project-bound ingestion, priority sorting, catalogue labels, occurrence state changes, duplicate-event rollback cleanup and partial-file cleanup after a simulated fsync failure.

The latest Manager CI run [48849066616](https://github.com/Lvc4br/Diagnostics/actions/runs/48849066616) completed **success** in all six combinations: Windows and Ubuntu with Python 3.11, 3.12 and 3.13. This matrix includes the project/device registry, multiple-project association, occurrence priority queue, event catalogue labels, CLI, strict type/UUID validation and ingestion rollback tests. Do not mark this latest repository/queue increment as CI-approved until all six Windows/Ubuntu × Python 3.11/3.12/3.13 jobs complete successfully.

Still pending: visual Manager UI, branch-like areas (Normal/Backup/Recurring), user roles, audit history for state changes, central multi-installation device registry, retention/restore policy and live authenticated network transport.


## 11. Portable Windows SDK package with Supervisor companion — packaging CI pending

A Windows x64 Runtime package built after the Runtime → Supervisor bridge implementation passed CI run [48848202051](https://github.com/Lvc4br/Diagnostics/actions/runs/48848202051). The Windows and Ubuntu jobs completed build, tests, install, consumer and ZIP upload; the Windows end-to-end bridge test passed. The generated Windows ZIP was downloaded and inspected:
- outer Actions artifact ZIP: 353,192 bytes; SHA-256 `ec70b0637b2ea18f51f029cbbcb61c8c7c1e054f8b13dd95ebc78d3ff90797c1`;
- inner CPack ZIP: 356,486 bytes; SHA-256 `b1614405dc909a93fc94eeb178235306d4a93f077c9e72b12f88df133ff6c6b9`;
- Runtime DLL: 254,976 bytes; SHA-256 `1b57bc359fff110ca9c5c8ddc6632bb9c5738d2320659ca1892e3ba8483e8b9f`.

That inspected artifact contains the new Runtime bridge API but predates the latest CMake install change that adds `diagnostics_supervisor.exe` and bridge documentation to the Windows package. CMake and the Runtime workflow were then updated to install and explicitly verify the Supervisor binary and docs. The new package CI run [48849066708](https://github.com/Lvc4br/Diagnostics/actions/runs/48849066708) completed **success** on Windows x64 and Ubuntu x64. The Windows job passed build, CTest (including Runtime → Supervisor E2E), installation, explicit checks for the installed Supervisor executable/docs, external CMake consumer, CPack ZIP and artifact upload. Ubuntu passed the portable Runtime build/tests, installation, consumer, ZIP and upload.


### Final Windows Runtime + Supervisor package inspection

- Actions artifact: [diagnostics-runtime-beta-windows](https://github.com/Lvc4br/Diagnostics/actions/runs/48849066708/artifacts/16557084990), ID `16557084990`, 468,678 bytes.
- Outer artifact ZIP: SHA-256 `8a0b53eb4df67afe3ed0856afdb83d005f73f0a148715f76f15e99d9e23f4151`.
- Inner CPack ZIP: 473,131 bytes; SHA-256 `cd8b1edb37465b06cb711c4a2b6068c269d6190415e5ad7e4d90a0fd3aa4c6c6`.
- Contents inspected: Runtime DLL (254,976 bytes), Supervisor EXE (233,984 bytes), Inspector, C example, C ABI header, CMake package metadata and Supervisor/bridge documentation.
- Runtime DLL SHA-256: `95f8154c490152ae5dd9b691fe51a42efd5e734430aa9a227a7d10d13680f309`.
- Supervisor EXE SHA-256: `e806367e91d5bc74ecfb36679bdefe2ec898af0c8e84152dcbbf731c0a8295d1`.

The inner package was downloaded, extracted and inspected. It now contains both Runtime and Supervisor. This validates package composition and CI integration, not manual installation on EGT machines or Windows 7/x86 compatibility.


## 12. Durable Runtime → Supervisor replay — protocol v2 implementation in progress

The previous bridge sent only newly emitted events and created a new random Runtime identity on every process start. That was insufficient for restart recovery. This increment changes the wire protocol and persistence behavior:

- Runtime stores a random 128-bit installation identity in `runtime-instance.bin`, created once and reused after process restart. Invalid/truncated identity files fail closed; identity is not derived from hardware, user, hostname or network.
- The persistent sequence in the Runtime journal is now the IPC sequence. Event identity is stable for the installation/sequence pair.
- Protocol version was bumped from v1 to v2. HELLO_ACK returns the Supervisor journal's durable high-water sequence.
- Supervisor scans its existing journal at startup, validates frame version/CRC, one Runtime identity and contiguous sequences, and reconstructs the high-water mark. It rejects gaps and can re-ACK an identical duplicate of its latest committed sequence without appending another copy.
- Runtime worker streams local journal events one at a time after the Supervisor-reported high-water mark. It does not load the full history into memory. Supervisor outage leaves local events intact; retries use bounded one-second backoff. Host event submission does not perform IPC.
- Manager's offline importer was upgraded to protocol v2, requiring contiguous sequences and stable event identities.
- The end-to-end smoke test now covers an event confirmed by Supervisor, a second event persisted while Supervisor is offline, Runtime shutdown/reopen, Supervisor restart and replay of the pending event. It verifies the Supervisor journal has exactly two ordered records.

### CI status for this increment

- Ubuntu Runtime build, tests, install, external CMake consumer and ZIP passed in [run 48852198574](https://github.com/Lvc4br/Diagnostics/actions/runs/48852198574).
- The first Windows build exposed a malformed assertion in the new replay smoke test; the assertion was corrected to compare fixed-size identities with `memcmp`.
- The corrected Runtime workflow [48854903739](https://github.com/Lvc4br/Diagnostics/actions/runs/48854903739) passed Windows x64 build, CTest, installed-package smoke test, external CMake consumer, ZIP creation and artifact upload. Ubuntu x64 passed build, tests, install, consumer, ZIP and upload. The Windows replay E2E test step passed.
- Manager v2 importer and expanded Manager tests passed all six Windows/Ubuntu × Python 3.11/3.12/3.13 combinations in [run 48852929794](https://github.com/Lvc4br/Diagnostics/actions/runs/48852929794).
- Protocol and acceptance design: [durable replay design](DURABLE_SUPERVISOR_REPLAY_DESIGN.md).

### Remaining limitations

- Supervisor high-water mark is authoritative; Runtime does not maintain a separate durable ACK watermark. If Supervisor is unavailable, Runtime retains all local events and waits for a later HELLO handshake.
- Current duplicate verification covers the latest committed sequence only. General historical deduplication index and multi-Runtime Supervisor journal multiplexing are not implemented.
- IPC still relies on same-user SID checks and CRC32; no cryptographic session secret, MAC, AEAD or cryptographic anti-replay.
- Supervisor journal corruption/truncated tail fails closed; automatic quarantine/recovery is not yet integrated.
- Existing v1 Supervisor journals are not silently migrated to v2. Preserve them and use a fresh versioned journal or a separately reviewed migration.
- Windows 7, x86, Windows Server and EGT hardware remain unvalidated.


### Artifact v2 inspecionado — 11/12/2026

- Actions artifact: [diagnostics-runtime-beta-windows](https://github.com/Lvc4br/Diagnostics/actions/runs/48855540832/artifacts/16559839467), ID `16559839467`, 486.667 bytes.
- ZIP interno Runtime + Supervisor: 491.097 bytes; SHA-256 `2b0f087b30e70cda81d6fa18a7f7acd4756da07483cff7e5fdb660036410de34`.
- Runtime DLL: 258.560 bytes; SHA-256 `f2ed61221e7479019aad4b16fabfb4c62427d3ffb491a679dbd82c8443aa503f`.
- Supervisor EXE: 267.776 bytes; SHA-256 `3b3f35ed0c0a13a15e53843ab4bc8de7e48a836c1435de0e744879207db8b5b4`.
- Inspector EXE: 281.600 bytes; SHA-256 `302588490a62e88fc590d2300f714d0c3c3677dae466639bd8bb104480e25ab5`.
- O pacote foi baixado, extraído e inspecionado; contém Runtime, Supervisor, Inspector, exemplo, header C ABI, CMake exports e documentação.
- O pacote Linux deste workflow continua Runtime-only; o Supervisor é Windows-only nesta versão.


## 13. Correção da semântica de sessão e ingestão E2E no Manager — 14/12/2026

Durante a revisão do importador v2 foi identificado um erro de validação: a implementação anterior exigia que cada frame EVENT tivesse um session ID exclusivo. O protocolo identifica uma conexão IPC com o session ID; portanto, vários eventos sequenciais podem e normalmente devem compartilhar o mesmo ID durante uma sessão. A exigência anterior poderia rejeitar journals válidos produzidos por uma conexão Runtime–Supervisor real.

Correção aplicada:
- O importador continua exigindo session ID não vazio em cada frame.
- A repetição do mesmo session ID entre eventos passou a ser permitida.
- Permanecem obrigatórios: uma única identidade Runtime por journal, sequência contínua, IDs de evento estáveis e únicos, cabeçalho/versionamento/tamanho válidos, CRC32 válido e códigos/severidades allowlisted.
- Os testes agora constroem três eventos consecutivos dentro da mesma sessão IPC, além de manter a rejeição de mistura de Runtime e lacunas de sequência.
- O README do Manager foi corrigido para descrever a semântica real do protocolo.

Também foi acrescentada uma verificação de integração do Manager:
- importa journal de três eventos com sessão compartilhada;
- verifica que o arquivo de origem permanece byte a byte inalterado;
- confere SHA-256 da cópia recebida e do backup independente;
- confere sequência/códigos importados e mantém proteção como UNKNOWN quando o frame não prova o estado;
- verifica a autorização de exclusão sem executar exclusão;
- rejeita journal inválido sem deixar pacote ou backup órfão.

**CI:** [Manager core tests — run 49293253709](https://github.com/Lvc4br/Diagnostics/actions/runs/49293253709) — seis de seis jobs aprovados: Windows e Ubuntu × Python 3.11, 3.12 e 3.13.

Esta validação usa frames binários v2 gerados pelo teste, não uma captura de estação EGT. Confirma a semântica do parser e o pipeline offline de ingestão/backup; não comprova autenticidade criptográfica, transporte em rede, resistência a falha física nem implantação produtiva.


## 14. Integração nativa Runtime → Supervisor → Manager — 14/12/2026

Foi criado o workflow `.github/workflows/supervisor-manager-e2e.yml` para eliminar a lacuna entre fixtures Python e a cadeia nativa.

Execução aprovada: [Supervisor to Manager end-to-end — run 49294482991](https://github.com/Lvc4br/Diagnostics/actions/runs/49294482991).

O workflow:
1. configura e compila Runtime DLL, Supervisor EXE e teste nativo com MSVC x64;
2. executa o processo real Runtime → Supervisor, incluindo indisponibilidade/reinício e replay já coberto pelo smoke test;
3. usa o journal binário efetivamente escrito pelo processo Supervisor, sem reconstruí-lo em Python;
4. importa esse arquivo no Manager offline;
5. confirma que o journal de origem continua byte a byte intacto;
6. confere SHA-256 do pacote recebido e do backup independente;
7. verifica que o Manager converte os dois eventos esperados e mantém o estado de proteção como UNKNOWN, pois o journal não comprova estado mais forte;
8. verifica a autorização de exclusão sem executar qualquer exclusão;
9. publica artefato de CI com journal e evidências recebidas/backup. Artefato: [supervisor-manager-e2e-windows](https://github.com/Lvc4br/Diagnostics/actions/runs/49294482991/artifacts/16755715855), 1.190 bytes, SHA-256 do ZIP `98b2a6bf275e4f15d147169de1720b9973ab149a6d537a638c6d092855063179`.

**Resultado:** todos os passos do job Windows x64 concluíram com sucesso. A primeira execução falhou apenas na impressão de um caractere Unicode não representável na página de código cp1252 do console Windows; a mensagem foi alterada para ASCII e a segunda execução passou integralmente.

Também foram adicionados testes para troca de session ID após reconexão do Runtime e rejeição de session ID vazio. Matriz Manager aprovada: [run 49294165185](https://github.com/Lvc4br/Diagnostics/actions/runs/49294165185), seis jobs Windows/Ubuntu × Python 3.11/3.12/3.13.

**Escopo da evidência:** demonstra integração funcional em Windows x64 controlado com journal produzido pelo binário C++ real. Não demonstra Win7, x86, estações EGT, perda física de energia/disco, autenticação criptográfica de sessão, transporte remoto, nem recuperação automática de corrupção.


## 15. Contrato de implementação IPC v3 — autenticação criptográfica — 14/12/2026

Foi adicionada a especificação [SUPERVISOR_IPC_V3_IMPLEMENTATION_CONTRACT.md](SUPERVISOR_IPC_V3_IMPLEMENTATION_CONTRACT.md), que transforma a proposta de autenticação em critérios verificáveis de implementação.

Decisões formalizadas:
- segredo aleatório de 256 bits por inicialização do Supervisor, compartilhado pelo bootstrap confiável do aplicativo com Runtime em memória e Supervisor por handle herdado protegido;
- proibição explícita de segredo em linha de comando, variáveis de ambiente, arquivos comuns, logs ou journals;
- CNG para geração aleatória e HMAC-SHA-256; HKDF-SHA-256 conforme RFC 5869 para derivação de chaves direcionais;
- handshake mútuo com provas distintas e transcript completo;
- codificação de wire frame explícita, independente de padding/layout de structs C++;
- chaves direcionais Runtime→Supervisor e Supervisor→Runtime, MAC por frame e contadores IPC por direção;
- separação entre contador de transporte por sessão e sequência persistente de eventos;
- rejeição de downgrade para v2 e ausência de fallback silencioso;
- exigência de deduplicação histórica antes de considerar a reconexão/replay completa;
- testes vetoriais independentes, tampering, replay, reflexão, handoff truncado, falhas em cada fronteira de persistência e limites de recursos.

A revisão também deixa explícito um requisito de arquitetura: não basta entregar o segredo ao processo Supervisor; o bootstrap confiável do host precisa provisionar a mesma chave ao Runtime em memória. Se a integração não puder oferecer esse bootstrap, o Runtime permanece operante com journal local, mas o canal Supervisor não pode declarar proteção NORMAL.

**Estado:** especificação e critérios de saída documentados; implementação criptográfica ainda não iniciada. O protocolo v2 atual continua usando SID + CRC32 e não deve ser descrito como autenticado criptograficamente.

**Compatibilidade:** STARTUPINFOEX/PROC_THREAD_ATTRIBUTE_HANDLE_LIST, APIs CNG, Windows 7 SP1, x86 e versões Windows Server permanecem gates de validação. Nenhuma compatibilidade foi inferida apenas por macros de compilação.


## 16. Primeiro módulo criptográfico isolado — HMAC/HKDF CNG — 14/12/2026

Foi criado um módulo C++ experimental separado do protocolo v2:
- interface interna em `supervisor/src/ipc_crypto.h`;
- implementação CNG em `supervisor/src/ipc_crypto.cpp`;
- testes independentes em `supervisor/tests/ipc_crypto_tests.cpp`;
- alvo estático `diagnostics_ipc_crypto` e teste CTest `ipc_crypto_known_answer_tests`, ativados somente no Windows.

Escopo implementado:
- HMAC-SHA-256 usando Windows CNG;
- HKDF-SHA-256 conforme RFC 5869, com limite de saída de 255 blocos SHA-256;
- validação de ponteiros/tamanhos e falha fechada;
- limpeza de buffers temporários e saída em falha;
- vetores conhecidos HMAC RFC 4231 e HKDF RFC 5869, além de testes de limites.

### Evidência CI e correção

Execução [Runtime native POC — run 49295945247](https://github.com/Lvc4br/Diagnostics/actions/runs/49295945247):
- Windows x64 compilou o módulo, o Supervisor e os executáveis de teste.
- Os três testes preexistentes passaram: Named Pipe smoke, Runtime→Supervisor E2E e Runtime smoke.
- O novo teste criptográfico passou pelos vetores HMAC RFC 4231 e HKDF RFC 5869, mas falhou no caso de entrada inválida porque a função HMAC retornava antes de zerar o buffer de saída.
- Ubuntu x64 concluiu build, testes, instalação e consumer externo com sucesso; o módulo CNG é Windows-only.

Correção aplicada depois dessa execução:
- saída HMAC agora é zerada quando a função recebe ponteiro/tamanho inválido (quando o próprio buffer de saída existe);
- buffer de expansão HKDF agora é limpo também no caminho de exceção.

**Estado da validação:** a correção foi commitada, mas ainda não há execução CI posterior confirmando o teste corrigido. A execução acima permanece registrada como falha do novo teste; não declarar o módulo aprovado até uma nova execução passar.

O módulo ainda não está ligado ao Runtime ou Supervisor, não realiza handshake, não recebe/transporta o segredo e não autentica frames. É uma etapa isolada para validar primitivas criptográficas antes de alterar o protocolo. A implementação CNG precisa passar por revisão independente e testes adicionais, inclusive comportamento em sistemas Windows suportados.


## 17. Expansão das primitivas CNG e CI — 14/12/2026

O módulo isolado foi ampliado sem conectá-lo ao protocolo IPC:
- `random_bytes`: geração com `BCryptGenRandom` e `BCRYPT_USE_SYSTEM_PREFERRED_RNG`;
- `constant_time_equal`: comparação de bytes com acumulador volátil e sem saída antecipada dependente do conteúdo;
- HKDF agora zera a saída em falhas de validação quando o tamanho declarado está dentro do limite e o buffer de saída foi fornecido;
- testes para API RNG, comparação igual/diferente (diferença no primeiro e último byte), ponteiros inválidos, limites e zeragem em falha.

**CI Runtime native POC:** [49296859965](https://github.com/Lvc4br/Diagnostics/actions/runs/49296859965) — Windows x64 e Ubuntu x64 concluíram com sucesso. No Windows, o alvo CNG compilou e os testes CTest passaram; no Ubuntu, os testes existentes, instalação do pacote e consumidor CMake externo passaram.

**CI Supervisor → Manager E2E:** [49296860040](https://github.com/Lvc4br/Diagnostics/actions/runs/49296860040) — Windows x64 concluiu com sucesso, incluindo compilação nativa, execução real Runtime → Supervisor, importação do journal binário pelo Manager e preservação das evidências.

**CI Manager:** [49296860259](https://github.com/Lvc4br/Diagnostics/actions/runs/49296860259) — 6/6 combinações Windows/Ubuntu × Python 3.11/3.12/3.13 aprovadas.

**CI ABI header smoke:** [49296873387](https://github.com/Lvc4br/Diagnostics/actions/runs/49296873387) — Windows MSVC x64, Windows MSVC x86 e Linux aprovados.

Limites: o teste RNG confirma sucesso da chamada CNG, não a qualidade estatística do provedor; a comparação foi verificada funcionalmente, mas ainda requer revisão de código/assembly e análise de canal lateral nas arquiteturas suportadas. O módulo segue isolado, sem integração com handshake ou MAC de frames. A aprovação CI não comprova compatibilidade Windows 7, x86 do Runtime, máquinas EGT ou resistência a falhas físicas.


## 18. Revisão do bootstrap de segredo — lacuna arquitetural identificada — 14/12/2026

A inspeção do código real identificou que a integração atual não pode simplesmente receber HMAC:
- API pública atual oferece `diag_supervisor_configure`, que conecta a um Supervisor já iniciado;
- Runtime v2 envia frames com CRC32;
- Supervisor recebe nome do pipe e diretório por argumentos de processo;
- `diag_config` não contém caminho do executável Supervisor nem ciclo de vida de segredo;
- não existe launcher confiável que compartilhe um segredo de sessão com os dois lados.

Foi documentada a arquitetura proposta em [SUPERVISOR_V3_BOOTSTRAP_ARCHITECTURE.md](SUPERVISOR_V3_BOOTSTRAP_ARCHITECTURE.md):
- Runtime inicia explicitamente o Supervisor correspondente;
- segredo aleatório de 32 bytes via CNG;
- entrega de uso único por anonymous pipe herdado, com STARTUPINFOEX e PROC_THREAD_ATTRIBUTE_HANDLE_LIST;
- segredo disponibilizado ao filho via standard input, nunca argv/environment/arquivo;
- Named Pipe de eventos continua separado;
- API v3 de start/launch será opt-in, sem alterar semântica v2;
- falha de bootstrap deixa Runtime em journaling local e estado DEGRADED/UNKNOWN, sem fallback silencioso.

**Estado:** revisão arquitetural e proposta de API documentadas; launcher, handoff e handshake ainda não implementados. A proposta exige revisão adicional de segurança de handles/processos e compatibilidade Windows antes da codificação.


## 19. Smoke test de handoff por handle herdado — 14/12/2026

Foi adicionado `supervisor/tests/bootstrap_handoff_smoke.cpp` como teste isolado da primitiva de bootstrap proposta:
- processo pai gera segredo aleatório de 32 bytes com CNG;
- cria anonymous pipe e restringe herança dos handles do pai;
- cria processo filho com `STARTUPINFOEX` e `PROC_THREAD_ATTRIBUTE_HANDLE_LIST`;
- segredo é entregue exclusivamente pelo standard input herdado, não por argv, environment ou arquivo;
- filho calcula HMAC-SHA-256 sobre um transcript de teste e devolve a prova pelo standard output;
- pai compara a prova usando `constant_time_equal`, com timeout limitado;
- standard error do filho é redirecionado para NUL; handles são fechados em todos os caminhos tratados.

O alvo `bootstrap_handoff_smoke` e o teste CTest `supervisor_secret_handoff_smoke` são Windows-only e não fazem parte do pacote instalado do consumidor.

**CI Runtime native POC:** [49297545852](https://github.com/Lvc4br/Diagnostics/actions/runs/49297545852) — Windows x64 e Ubuntu x64 aprovados. No Windows, configuração, compilação, CTest, instalação, teste do pacote e consumidor CMake externo passaram; o novo teste de handoff foi executado pelo CTest. No Ubuntu, build, testes, instalação, consumidor externo e pacote passaram.

**CI Supervisor → Manager E2E:** [49297545755](https://github.com/Lvc4br/Diagnostics/actions/runs/49297545755) — Windows x64 aprovado novamente.

Limites: este smoke prova o mecanismo de handoff por standard input/handle herdado no runner Windows moderno; não é ainda o launcher real do Runtime, não inicia `diagnostics_supervisor.exe`, não prova restrição contra todos os processos do mesmo usuário, não implementa handshake mútuo e não valida Windows 7/x86 ou máquinas EGT. O segredo de teste existe transitoriamente na memória dos processos e não é gravado pelo teste em arquivo/argv/environment.


## 20. Extração do launcher de bootstrap reutilizável — 14/12/2026

O teste de handoff foi refatorado para exercitar um helper reutilizável de produção, em vez de manter a lógica de CreateProcess apenas dentro do executável de teste:

- `supervisor/src/supervisor_bootstrap.h/.cpp` define `launch_child_with_secret`;
- exige caminho absoluto do executável e handles de stdout/stderr válidos e herdáveis;
- gera 32 bytes com CNG;
- cria anonymous pipe para entrada padrão do filho;
- restringe herança por `STARTUPINFOEX` e `PROC_THREAD_ATTRIBUTE_HANDLE_LIST`;
- entrega o segredo somente por standard input; constrói command line com caminho do executável e argumentos não secretos;
- devolve handle do processo ao chamador e mantém o segredo apenas no buffer de saída fornecido pelo Runtime;
- em falha, limpa o segredo, zera o handle de saída, fecha handles e tenta encerrar somente o filho recém-criado.

O smoke `bootstrap_handoff_smoke` agora chama esse helper compartilhado, verifica prova HMAC do mesmo segredo nos dois processos e testa falha fechada para caminho relativo e handle de stderr inválido.

**CI pendente no momento do registro:** Runtime native POC [49298315688](https://github.com/Lvc4br/Diagnostics/actions/runs/49298315688) e Supervisor → Manager E2E [49298315639](https://github.com/Lvc4br/Diagnostics/actions/runs/49298315639). Não declarar o launcher validado até os jobs terminarem.

Limites: helper ainda não foi chamado pelo Runtime real nem inicia o Supervisor de produção com argumentos funcionais; é um componente interno experimental e o smoke valida o caminho de handoff. Não há handshake v3, MAC de frames, job object, verificação de assinatura/hash do executável ou validação Windows 7/x86/EGT. Revisão de segurança independente obrigatória antes de uso real.


### Reforço de ciclo de vida do processo filho

O helper agora também cria um Windows Job Object com `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`, atribui o Supervisor filho ao Job antes de enviar o segredo e devolve ao chamador os handles de processo e Job. O Runtime futuro deverá manter o handle do Job durante toda a sessão e fechá-lo no shutdown; a saída/crash do processo hospedeiro também encerra o filho pelo fechamento do Job. Se a atribuição falhar (por exemplo, restrições de Job Object aninhado), o helper falha fechado em vez de deixar Supervisor órfão.

O smoke verifica que os handles de saída do helper ficam nulos em entradas inválidas e que a inicialização válida retorna os handles de processo/Job. A revisão de compatibilidade com processos hospedeiros já inseridos em Job Objects permanece pendente.

**CI atualizado:** [Runtime native POC — 49298787215](https://github.com/Lvc4br/Diagnostics/actions/runs/49298787215), [Supervisor → Manager E2E — 49298787374](https://github.com/Lvc4br/Diagnostics/actions/runs/49298787374). Ambos estavam pendentes no momento desta atualização; Ubuntu da execução anterior [49298315688](https://github.com/Lvc4br/Diagnostics/actions/runs/49298315688) passou, mas não incluía o último reforço do Job Object.


O helper foi reforçado para criar o processo com `CREATE_SUSPENDED`, atribuí-lo ao Job Object e somente então executar `ResumeThread`. Isso evita que o filho execute código ou tente criar descendentes antes de a contenção por Job estar ativa. A execução CI para esse último ajuste está em andamento; a aprovação anterior do handoff não cobre esta mudança.


## 21. Correções encontradas na primeira compilação do launcher — 14/12/2026

A execução [Runtime native POC 49298650938](https://github.com/Lvc4br/Diagnostics/actions/runs/49298650938) aprovou Ubuntu, mas falhou na compilação Windows do novo launcher. O log apontou:
- header interno usava `std::size_t` sem incluir explicitamente `<cstddef>`;
- um salto para o bloco de cleanup atravessava a inicialização de `job_limits` (erro C2362 do MSVC).

Correções aplicadas:
- inclusão explícita de `<cstddef>` em `supervisor_bootstrap.h`;
- inicialização de `JOBOBJECT_EXTENDED_LIMIT_INFORMATION` antes de qualquer caminho que salte para cleanup;
- criação do processo com `CREATE_SUSPENDED`, atribuição ao Job Object e somente depois `ResumeThread`, evitando execução do filho antes da contenção.

**Nova validação:** [Runtime native POC 49299218167](https://github.com/Lvc4br/Diagnostics/actions/runs/49299218167) — pendente no momento deste registro. A falha anterior permanece documentada; não declarar o launcher aprovado até Windows compilar e executar os testes.


## 22. Contratos de saída e propriedade do Job — 14/12/2026

A API interna do launcher foi endurecida:
- os ponteiros de saída de processo e Job são zerados independentemente quando fornecidos, inclusive se o outro ponteiro de saída for inválido;
- falhas de entrada (caminho relativo, handle de stderr não herdável ou ponteiro de Job ausente) verificam limpeza do segredo e nulidade dos handles;
- header declara explicitamente que o chamador deve manter o Job handle enquanto o filho existir; fechar o Job encerra o filho.

A execução [Runtime native POC 49299451659](https://github.com/Lvc4br/Diagnostics/actions/runs/49299451659) estava na fila no momento deste registro. A validação Windows/Ubuntu permanece pendente; nenhuma aprovação final do launcher deve ser inferida da execução anterior que falhou na compilação.


## 23. Preparação do teste local no VS Code — 14/12/2026

Criado o primeiro kit pré-compilado de teste local para Windows x64, para permitir que o responsável técnico execute testes em seu PC sem instalar CMake, Visual Studio, compilador ou Python.

Arquivos adicionados:
- `scripts/test-local.ps1`: executa testes nativos, registra logs individuais e gera `REPORT.txt` e `summary.json`;
- `docs/LOCAL_TEST_GUIDE.md`: instruções para baixar, extrair, abrir no VS Code e executar via PowerShell;
- workflow `.github/workflows/runtime-poc.yml`: após compilar e executar CTest no runner Windows, reúne DLL/executáveis, script e guia em `diagnostics-local-test-kit-windows-x64.zip` e publica artefato com retenção de 14 dias.

Cobertura prevista do script:
1. vetores e contratos das primitivas criptográficas CNG;
2. handoff do segredo e Job Object;
3. persistência, flush, reabertura e rejeição de journal incompleto no Runtime;
4. detecção de corrupção pelo Inspector e verificação SHA-256 de que o arquivo não foi alterado;
5. Named Pipe e journal independente do Supervisor;
6. replay após reinício de Runtime/Supervisor.

**Estado:** código do kit e workflow adicionados; CI do commit que gera o artefato ainda precisa concluir. O kit é Windows x64 experimental, não valida Windows 7, x86, Server ou hardware EGT. A criptografia CNG e o bootstrap ainda não estão integrados como autenticação das mensagens do protocolo v2. O script não instala serviços nem altera aplicações hospedeiras.


### Diagnóstico da falha Windows no bootstrap

A execução [Runtime native POC 49300933292](https://github.com/Lvc4br/Diagnostics/actions/runs/49300933292) confirmou que a falha do smoke ocorria na inicialização válida do filho, com Win32 error 87 (`ERROR_INVALID_PARAMETER`). Os testes de entradas inválidas passaram; os outros quatro testes nativos também passaram.

Para localizar a chamada exata, o helper agora pode devolver o código Win32 e o estágio de falha sem imprimir dados sensíveis. O smoke registra o nome da operação (por exemplo, configuração de handles, criação do processo ou atribuição ao Job Object). Nova validação: [Runtime native POC 49301291332](https://github.com/Lvc4br/Diagnostics/actions/runs/49301291332), pendente. Não contornar erro de Job Object com processo filho sem contenção.


## 24. Mudança do transporte de bootstrap após falha Win32 87 — 14/12/2026

O smoke mostrou que `CreateProcessW` retornava `ERROR_INVALID_PARAMETER (87)` ao combinar `STARTUPINFOEX` e `PROC_THREAD_ATTRIBUTE_HANDLE_LIST` com os handles padrão de pipe/dispositivo. Não foi adotado fallback de herança irrestrita.

O protótipo foi redesenhado para usar um Named Pipe local exclusivo de bootstrap:
- nome aleatório por sessão, gerado por CNG;
- DACL explícita para o SID do usuário atual;
- `PIPE_REJECT_REMOTE_CLIENTS`;
- Supervisor iniciado suspenso, sem herdar handles;
- atribuição ao Job Object antes de `ResumeThread`;
- Runtime verifica o PID conectado com `GetNamedPipeClientProcessId` contra o PID criado;
- somente depois dessa verificação o segredo de 32 bytes é enviado pelo pipe;
- o segredo não aparece em argv, ambiente ou arquivos.

O smoke foi refeito para o filho conectar ao pipe, receber o segredo, calcular HMAC de prova e devolvê-la pelo mesmo canal. Os testes também verificam falha fechada para argumentos/saídas inválidos.

**Validação pendente:** [Runtime native POC 49302731168](https://github.com/Lvc4br/Diagnostics/actions/runs/49302731168). Ubuntu passou; Windows estava em execução. O helper ainda não é chamado pelo Runtime real e não autentica os frames v2. A decisão final de compatibilidade com Windows 7 e ambientes EGT continua em aberto.


## 25. Primeiro kit Windows x64 validado e publicado — 14/12/2026

A execução [Runtime native POC 49302957351](https://github.com/Lvc4br/Diagnostics/actions/runs/49302957351) concluiu com sucesso:
- Windows x64: build, 5/5 testes CTest, instalação do SDK, teste do pacote, consumidor CMake, montagem e upload do kit;
- Ubuntu x64: build, testes, instalação, consumidor CMake e pacote portátil.

Artefato local publicado:
- [diagnostics-local-test-kit-windows-x64](https://github.com/Lvc4br/Diagnostics/actions/runs/49302957351/artifacts/16760064236)
- ID: `16760064236`
- Tamanho: 1,052,612 bytes
- SHA-256 do ZIP: `6aa22927651649340c897d0eb19a411fe1be386ced94b47323ae2c25fafeba9d`
- Expiração indicada pelo GitHub: 28/12/2026.

O kit contém Runtime DLL, Supervisor, Inspector e executáveis de teste; script PowerShell e guia do VS Code. O smoke do bootstrap agora usa Named Pipe com ACL e validação de PID; o segredo não é transmitido por argv, ambiente ou arquivo.

Uma revisão adicional do script para verificar automaticamente o manifesto SHA-256 antes de executar os binários está sendo construída em [Runtime native POC 49303113904](https://github.com/Lvc4br/Diagnostics/actions/runs/49303113904). O artefato acima já permite teste manual pelo VS Code, mas não contém ainda essa verificação automática mais recente.


### Versão atualizada do kit com verificação de integridade

A execução [Runtime native POC 49303113904](https://github.com/Lvc4br/Diagnostics/actions/runs/49303113904) também passou em Windows x64 e Ubuntu x64, incluindo a montagem e publicação do kit com verificação automática do manifesto SHA-256 antes de executar qualquer binário.

- [Kit atualizado](https://github.com/Lvc4br/Diagnostics/actions/runs/49303113904/artifacts/16757454694)
- ID: `16757454694`
- Tamanho: 1,052,911 bytes
- SHA-256 do ZIP: `821fedad5232e802a1e37cf9b05f6ba224abc4156451dbc1b86e20e6727f9716`
- Expiração indicada: 28/12/2026.

A próxima melhoria de CI é executar o próprio `test-local.ps1` dentro do diretório já montado, antes de publicar o artefato, para validar o fluxo completo do kit e não apenas os executáveis individuais.


### Integração de um clique com VS Code

Adicionado `.vscode/tasks.json` ao kit. Após abrir a pasta extraída, o usuário pode executar **Terminal → Run Task → Diagnostics: executar testes locais**, sem digitar o comando PowerShell. O workflow também foi ampliado para executar o próprio `test-local.ps1` dentro do pacote montado, depois da verificação SHA-256, antes do upload do artefato.

**Validação pendente:** [Runtime native POC 49303639616](https://github.com/Lvc4br/Diagnostics/actions/runs/49303639616). Essa execução deve confirmar tanto a montagem do ZIP quanto o funcionamento do runner distribuído.


## 26. Falha encontrada pelo runner empacotado: Inspector e cauda truncada — 14/12/2026

A primeira execução integral do script extraído do ZIP [49303793075](https://github.com/Lvc4br/Diagnostics/actions/runs/49303793075) passou em integridade SHA-256, crypto, bootstrap, Runtime, Supervisor e replay, mas falhou no teste do Inspector.

Causa: `diag_inspect` validava registros completos, porém aceitava silenciosamente bytes residuais no fim do arquivo porque o loop terminava com EOF e não verificava `gcount()`. O Runtime já rejeitava a mesma cauda truncada.

Correção commitada em `runtime/tools/diag_inspect.cpp`: se a última leitura termina com quantidade parcial de bytes, o Inspector retorna erro 4 e informa que a cauda está truncada, sem alterar o arquivo. Isso permite que o runner confirme também o hash SHA-256 antes/depois.

Nova validação de build, CTest e execução do ZIP extraído pendente após commit `5cfc3ede`.


### Ajuste do runner PowerShell para códigos de saída esperados

A execução do pacote mostrou que PowerShell 7 pode transformar o código não zero esperado do Inspector em erro terminante antes de o script capturar `$LASTEXITCODE`. O runner e o teste de pacote agora definem explicitamente `$PSNativeCommandUseErrorActionPreference = $false`, para comparar o código de saída sem interromper o fluxo. Nova CI: [Runtime native POC 49304769554](https://github.com/Lvc4br/Diagnostics/actions/runs/49304769554), pendente.


## 27. Kit local aprovado de ponta a ponta — 14/12/2026

A execução [Runtime native POC 49305725174](https://github.com/Lvc4br/Diagnostics/actions/runs/49305725174) concluiu com sucesso em Windows x64 e Ubuntu x64. No Windows, passaram build, CTest, instalação, inspeção de cauda truncada, montagem do ZIP, extração do ZIP e execução do próprio script distribuído.

Artefatos:
- [Kit local Windows x64](https://github.com/Lvc4br/Diagnostics/actions/runs/49305725174/artifacts/16760348881), 1,053,558 bytes, SHA-256 `624b902bb9ecb695044eba47756ec4a0726cb7225b521d47f34fde16fc499b5c`.
- [Runtime beta Windows](https://github.com/Lvc4br/Diagnostics/actions/runs/49305725174/artifacts/16762295825), 1,540,254 bytes, SHA-256 `1b33ced80203a1f0ee2154b563080391a5c80ab8c8bf8092163d83c6428420a6`.

O kit agora inclui a tarefa VS Code **Terminal → Run Task → Diagnostics: executar testes locais**. O guia atualizado está em `docs/LOCAL_TEST_GUIDE.md`.

A matriz de Manager Core [49305734530](https://github.com/Lvc4br/Diagnostics/actions/runs/49305734530), ABI smoke [49305734329](https://github.com/Lvc4br/Diagnostics/actions/runs/49305734329) e Supervisor → Manager E2E [49305725161](https://github.com/Lvc4br/Diagnostics/actions/runs/49305725161) também concluiu com sucesso.

**Próximo gate:** execução manual pelo usuário em Windows x64/VS Code; depois teste do Runtime no CIO. Nenhuma aprovação de produção, Windows 7/x86 ou hardware EGT decorre destes resultados.
