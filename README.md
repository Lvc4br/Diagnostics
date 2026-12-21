# Diagnostics

Sistema independente de gerenciamento técnico de logs, rastreabilidade, diagnóstico e preservação de falhas.

O Diagnostics observa eventos autorizados dentro das aplicações, registra evidências e ajuda o responsável técnico a reconstruir tarefas, operações, dependências, falhas e recuperação. **Não controla, corrige ou administra as aplicações.**

Metáfora informal do produto: “um parasita que fica nas aplicações, sem afetá-las e sem cuidar delas”. Em termos técnicos: componente residente de observabilidade passiva, com coleta seletiva, limites e isolamento.

## Componentes

- **Diagnostics Runtime:** biblioteca/SDK incorporável à aplicação, sem interface própria. Captura, classifica, sanitiza, correlaciona e persiste eventos localmente.
- **Diagnostics Supervisor:** processo independente e invisível ao usuário final. Recebe eventos por IPC, mantém cópia persistida, verifica integridade e apoia recuperação.
- **Diagnostics Manager (Server):** central futura de administração e investigação técnica. Manager e Server são o mesmo componente.

Runtime e Supervisor não oferecem GUI, menus, configurações ou controles para funcionários. O Manager é o ambiente de gestão do responsável técnico.

## Interação e notificações

- Erros comuns seguem a interface normal da aplicação hospedeira. Qualquer pergunta ao usuário sobre notificar um erro comum pertence à aplicação, não ao Runtime.
- Ocorrências FATAL são preservadas e notificadas tecnicamente de forma automática, sem depender de intervenção do usuário.
- A automação respeita allowlist, sanitização e privacidade.

## Princípios

- Funcionamento local e offline-capable.
- Sem telemetria para terceiros.
- Transmissão futura apenas ao Manager configurado/autorizado.
- Privacidade por padrão; não coletar dados pessoais, credenciais ou conteúdo de engenharia.
- Instrumentação seletiva; não capturar teclas, cliques, tela ou atividade indiscriminada.
- O Diagnostics observa; não controla, corrige, encerra ou reinicia a aplicação.
- Persistência incremental no Runtime e cópia independente no Supervisor.
- Falha do Diagnostics não deve automaticamente bloquear ou encerrar a aplicação.
- Dossiês diários e de emergência são fluxos diferentes e correlacionados.
- Exclusão local somente após autorização verificável do Manager confirmando persistência e backup central íntegro/recuperável.

## Plataforma e tamanho

- Windows 7+ como alvo, x86 e x64 com paridade funcional, sujeitos a validação real.
- ABI C aprovada como direção de integração do Runtime; C/C++ é a direção inicial da prova de conceito.
- Meta comunicada para a biblioteca Runtime: até 10 MB.
- Metas anteriores de 5 MB para Runtime e 10 MB para o pacote completo precisam ser reconciliadas por medições separadas.
- Acréscimo por aplicação, Supervisor e pacote total serão medidos separadamente.

Tamanho, desempenho e compatibilidade só serão declarados após builds, benchmarks e testes reproduzíveis.

## Documentação

- [Guia de teste local no VS Code (Windows x64)](docs/LOCAL_TEST_GUIDE.md)

- [Contrato experimental da ABI C v0.1](docs/ABI_C.md)
- [Pacote SDK reutilizável](docs/SDK_PACKAGE.md)
- [Especificação MVP do Supervisor](docs/SUPERVISOR_MVP_SPEC.md)
- [Contrato da ponte Runtime → Supervisor](docs/RUNTIME_SUPERVISOR_BRIDGE.md)
- [Projeto de replay durável e recuperação após reinício](docs/DURABLE_SUPERVISOR_REPLAY_DESIGN.md)
- [Projeto de autenticação IPC v3 e anti-replay](docs/SUPERVISOR_IPC_AUTH_DESIGN.md)
- [Especificação MVP do Manager](docs/MANAGER_MVP_SPEC.md)
- [Protótipo do Supervisor (Windows)](supervisor/README.md)
- [Núcleo offline do Manager](manager/README.md)
- [Relatório de estado SDK + piloto CIO — 2026-12-11](docs/REPORT_2026-12-11_SDK_CIO_STATUS.md)
- [Relatório de implementação Supervisor + Manager — 2026-12-11](docs/REPORT_2026-12-11_SUPERVISOR_MANAGER.md)
- [Contrato de integração de aplicações e servidores](docs/INTEGRATION_CONTRACT.md)
- [Avaliação do journal local](docs/LOCAL_JOURNAL.md)
- [Relatório do protótipo comparativo do journal em Python — 2026-12-11](docs/REPORT_2026-12-11_JOURNAL_POC.md)
- [Relatório do protótipo comparativo do journal nativo C++ — 2026-12-11](docs/REPORT_2026-12-11_NATIVE_JOURNAL_POC.md)
- [Cabeçalho público C](include/diagnostics/diagnostics.h)

- [Arquitetura do Runtime](docs/RUNTIME.md)
- [Relatório Runtime — 2026-12-10](docs/REPORT_2026-12-10_RUNTIME.md)
- [Relatório inicial — 2026-12-10](docs/REPORT_2026-12-10.md)
- [Relatório Supervisor, dossiês e qualidade — 2026-12-10](docs/REPORT_2026-12-10_SUPERVISOR.md)
- [Arquitetura do Supervisor](docs/SUPERVISOR.md)
- [Formato dos dossiês binários](docs/DOSSIER_FORMAT.md)
- [Registro de riscos](docs/RISK_REGISTER.md)
- [Gestão da qualidade](docs/QUALITY_MANAGEMENT.md)
- [Plano de identificação do Manager](docs/MANAGER_IDENTIFICATION.md)
- [Decisões](docs/DECISIONS.md)
- [Roadmap](docs/ROADMAP.md)
- [Especificação](docs/SPECIFICATION.md)
- [Segurança e privacidade](SECURITY.md)

## Estado consolidado — 21/12/2026

A implementação integrada de Runtime, Supervisor e Manager foi promovida à branch `main` pela PR [#7](https://github.com/Lvc4br/Diagnostics/pull/7), após aprovação dos workflows de validação.

**O que está implementado e validado em CI:**
- Runtime nativo com ABI C versionada, journal local, persistência e Inspector.
- SDK portátil com instalação CMake e teste de consumidor externo.
- Supervisor Windows x64 com Named Pipe local, ACL restrita, verificação de SID, journal independente e ACK após persistência.
- Replay/recuperação de eventos pendentes após reinício no cenário E2E controlado.
- Núcleo offline do Manager em Python/SQLite, importação de dossiês/journals, backup e verificação SHA-256.
- Kit local Windows x64 com script PowerShell, verificação de manifesto SHA-256 e tarefa VS Code.

**Validações CI recentes (21/12/2026):**
- [Runtime native POC](https://github.com/Lvc4br/Diagnostics/actions/runs/49307061279): Windows x64 e Ubuntu x64 aprovados; build, testes, instalação, consumidor CMake e pacote. O runner Windows também montou e executou o kit local.
- [Supervisor → Manager E2E](https://github.com/Lvc4br/Diagnostics/actions/runs/49307061239): Windows x64 aprovado; Runtime real enviou eventos ao Supervisor, o journal foi importado no Manager e as evidências foram preservadas.
- [Manager core](https://github.com/Lvc4br/Diagnostics/actions/runs/49307061315): Windows e Ubuntu, Python 3.11, 3.12 e 3.13 aprovados.
- [ABI header smoke](https://github.com/Lvc4br/Diagnostics/actions/runs/49307079016): consumidores C e C++ compilados em MSVC x86/x64 e Linux.

**Limites que continuam valendo:**
- O protocolo Runtime ↔ Supervisor implementado continua na versão experimental v2, com CRC32 e verificação local de SID. CRC32 detecta corrupção acidental, mas não autentica mensagens.
- HMAC/HKDF e o bootstrap seguro têm componentes e testes isolados; o handshake autenticado IPC v3 ainda é especificação, não implementação integrada. Não declarar o canal autenticado.
- O Manager é um núcleo offline/CLI, não uma interface administrativa gráfica nem um servidor remoto.
- Windows 7, Runtime x86, Windows Server legado e hardware EGT ainda não foram validados.
- Os testes de CI não substituem testes de campo, queda de energia, restauração operacional ou revisão de segurança independente.
- O SDK e os componentes permanecem experimentais; não estão aprovados para produção.

**Licenciamento:** o repositório ainda não possui arquivo `LICENSE`. A ausência de licença explícita não concede autorização geral de reutilização. Definir a estratégia de licença e distribuição antes de publicar o SDK como produto comercial para terceiros.

Relatório detalhado: [STATUS_2026-12-21.md](docs/STATUS_2026-12-21.md).

---

## Estado do projeto

O Runtime SDK experimental 0.1.0 foi gerado e validado em CI para Windows x64 e Ubuntu x64. O pacote Windows inclui a biblioteca Runtime, `diagnostics_supervisor.exe`, Inspector, header C ABI, metadados CMake e documentação.

O Supervisor Windows x64 usa Named Pipe local, ACL restrita ao usuário, rejeição de clientes remotos, validação do SID do processo cliente, journal independente e ACK após gravação e `FlushFileBuffers`. A ponte Runtime → Supervisor evoluiu para o protocolo experimental v2: identidade aleatória persistente por instalação, sequência contínua no journal local, HELLO_ACK com high-water mark do journal do Supervisor e replay streaming após reinício. O Supervisor reconstrói o high-water mark ao iniciar, rejeita lacunas e evita duplicar o último evento confirmado. O teste E2E reinicia Runtime e Supervisor e verifica a recuperação de eventos pendentes; o workflow [48855540832](https://github.com/Lvc4br/Diagnostics/actions/runs/48855540832) passou no Windows x64 (build, CTest, teste do pacote instalado, consumidor CMake e ZIP) e Ubuntu x64 (build, testes, instalação, consumidor e ZIP). O teste específico de replay após reinício passou no CTest Windows. O Supervisor desta versão continua Windows-only.

O Manager possui importador offline do journal binário do Supervisor, validação de frames/CRC32, armazenamento, backup independente e verificação SHA-256. O importador v2 e os testes ampliados passaram nas seis combinações Windows/Ubuntu × Python 3.11/3.12/3.13 no workflow [48852929794](https://github.com/Lvc4br/Diagnostics/actions/runs/48852929794).

O núcleo offline do Manager foi implementado em Python standard library/SQLite. Valida dossiês com allowlist estrita, importa journals binários do Supervisor, armazena o pacote, gera backup independente, verifica SHA-256 e emite autorização HMAC por pacote. Também possui cadastro local de projetos/dispositivos, catálogo de eventos versionado e fila de ocorrências priorizada por severidade. O importador Supervisor v2 e a expansão de projetos/dispositivos, fila de ocorrências e CLI passaram em Windows e Ubuntu com Python 3.11, 3.12 e 3.13 (6 combinações; run [48852929794](https://github.com/Lvc4br/Diagnostics/actions/runs/48852929794)).

**Limites atuais:** o replay v2 passou no cenário E2E controlado de reinício em Windows x64, mas isso não prova recuperação após queda de energia ou falha física. Ainda não há handshake criptográfico por segredo de sessão/MAC, índice de deduplicação histórica geral, quotas ou reconciliação completa. Manager ainda não possui listener remoto/TLS, interface administrativa, multiusuário, política de retenção ou teste de restauração. Windows 7, x86 e hardware EGT permanecem sem validação. Os componentes são experimentais e não estão prontos para produção.

O piloto CIO passou no CI: DLL confirmada dentro do bundle PyInstaller, CIO.exe empacotado executado em modo headless e Inspector confirmou exatamente dois eventos (início/encerramento) nos workflows [48845717947](https://github.com/Lvc4br/ponte/actions/runs/48845717947) e [48845717965](https://github.com/Lvc4br/ponte/actions/runs/48845717965). Teste interativo em estação EGT e medições de CPU/RAM/latência ainda estão pendentes.

## Relatório consolidado

- [Relatório consolidado — objetivo, problemas, arquitetura, linguagem, tamanho e benefícios](docs/REPORT_2026-12-10_CONSOLIDATED.md)

### Atualização de linguagem e tamanho

O Runtime utilizará **C e C++**, mantendo ABI C pública. A meta atual é trabalhar para que a biblioteca Runtime tenha até **10 MB**, sujeita a builds e medições. Toolchain, runtime C/C++, bibliotecas e orçamento final do pacote completo continuam em avaliação.
