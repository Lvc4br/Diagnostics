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

- [Contrato experimental da ABI C v0.1](docs/ABI_C.md)
- [Pacote SDK reutilizável](docs/SDK_PACKAGE.md)
- [Relatório de estado SDK + piloto CIO — 2026-12-11](docs/REPORT_2026-12-11_SDK_CIO_STATUS.md)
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

## Estado do projeto

O SDK Runtime experimental 0.1.0 foi gerado e passou no CI em Windows x64 e Ubuntu x64: build, CTest, instalação, smoke test instalado, Inspector, consumidor CMake externo e geração dos ZIPs. Os ZIPs foram baixados e inspecionados; os hashes e tamanhos estão no [relatório de estado de 11/12/2026](docs/REPORT_2026-12-11_SDK_CIO_STATUS.md). O CIO possui adaptador opcional `ctypes` no branch piloto; os testes passaram em Windows/Ubuntu com Python 3.11, 3.12 e 3.13. O CIO.exe foi gerado e publicado como artefato de CI (111.495.036 bytes; SHA-256 `3c2b325293e7f3c79c8e5e9c2a282742a1cb026c5035cf58132fb355256984df`), mas esse build ainda não inclui a DLL Diagnostics. O teste ponta a ponta com a DLL incorporada permanece pendente. O produto continua experimental; Supervisor/IPC, Manager, criptografia, retenção, Windows 7, x86 e hardware legado não estão concluídos.

## Relatório consolidado

- [Relatório consolidado — objetivo, problemas, arquitetura, linguagem, tamanho e benefícios](docs/REPORT_2026-12-10_CONSOLIDATED.md)

### Atualização de linguagem e tamanho

O Runtime utilizará **C e C++**, mantendo ABI C pública. A meta atual é trabalhar para que a biblioteca Runtime tenha até **10 MB**, sujeita a builds e medições. Toolchain, runtime C/C++, bibliotecas e orçamento final do pacote completo continuam em avaliação.
