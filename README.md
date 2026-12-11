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

Fundação documental, ABI C experimental e Runtime nativo inicial implementados em branches de trabalho. O Runtime já possui fila limitada, journal local, flush/status/shutdown, Inspector e pacote ZIP/CMake em validação CI Windows x64 e Ubuntu x64. O SDK permite integração por ABI C, mas continua experimental; o Supervisor/IPC, Manager, criptografia, retenção e validação em Windows 7/x86 ainda não estão concluídos. O CIO foi iniciado como primeiro piloto por adaptador opcional `ctypes`; o binário nativo ainda depende da validação e distribuição do pacote.

## Relatório consolidado

- [Relatório consolidado — objetivo, problemas, arquitetura, linguagem, tamanho e benefícios](docs/REPORT_2026-12-10_CONSOLIDATED.md)

### Atualização de linguagem e tamanho

O Runtime utilizará **C e C++**, mantendo ABI C pública. A meta atual é trabalhar para que a biblioteca Runtime tenha até **10 MB**, sujeita a builds e medições. Toolchain, runtime C/C++, bibliotecas e orçamento final do pacote completo continuam em avaliação.
