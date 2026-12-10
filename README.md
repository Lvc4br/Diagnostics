# Diagnostics

Sistema independente de diagnóstico, rastreabilidade e preservação de falhas em aplicações.

O objetivo é reconstruir tecnicamente o que aconteceu durante a execução de uma aplicação: tarefas, atividades, operações, dependências, eventos, falhas, consequências e recuperação.

## Componentes

- **Diagnostics Runtime:** componente local distribuído com a aplicação monitorada. Registra eventos, aplica allowlist/sanitização e mantém persistência local.
- **Diagnostics Supervisor:** processo independente que recebe eventos por IPC, mantém cópia persistida, monitora saúde e apoia recuperação/reconciliação.
- **Diagnostics Manager (Server):** componente central futuro para recepção, validação, armazenamento, backup, organização, correlação e análise. Manager e Server são o mesmo componente.

Runtime e Supervisor devem operar localmente sem depender da disponibilidade do Manager. A falha do Supervisor não deve bloquear nem encerrar a aplicação monitorada; o Runtime mantém persistência própria e o estado de proteção passa a refletir a degradação.

## Princípios

- Funcionamento local e offline-capable.
- Sem telemetria para terceiros.
- Transmissão futura somente ao Manager configurado/autorizado, sob protocolo e política ainda pendentes.
- Captura seletiva, allowlist, sanitização e baixo impacto.
- Privacidade por padrão; não coletar dados pessoais, credenciais ou conteúdo de engenharia.
- Rastreabilidade de tarefas, operações, dependências, eventos, falhas e recuperação.
- Preservação prioritária de ocorrências graves/fatais.
- Recuperação em segundo plano, limitada por recursos e sem bloquear a aplicação.
- Estado de proteção baseado em evidências, com NORMAL, DEGRADADO, CRÍTICO e DESCONHECIDO.
- Dossiês diários e de emergência são fluxos diferentes e correlacionados.
- Exclusão local somente após autorização verificável do Manager confirmando persistência e backup central íntegro/recuperável.

## Limites iniciais de distribuição

- Runtime incorporado: meta de até 5 MB.
- Pacote completo Diagnostics (Runtime + Supervisor + dependências próprias): teto de 10 MB.
- Acréscimo no consumidor medido separadamente.
- Windows 7+ e x86/x64 são alvos definidos, ainda sujeitos a validação em ambientes reais.

Os limites precisam ser comprovados por builds e benchmarks. Logs, dossiês e dados gerados em execução ficam fora do teto de 10 MB e precisam de cotas próprias.

## Qualidade

O desenvolvimento deverá manter rastreabilidade entre requisitos, riscos, decisões, alterações, testes e evidências, buscando alinhamento aos requisitos aplicáveis da ABNT NBR ISO 9001. A edição vigente e sua aplicabilidade devem ser confirmadas por documentação oficial. Não se declara certificação ou conformidade integral nesta etapa.

## Documentação

- [Relatório inicial — 2026-12-10](docs/REPORT_2026-12-10.md)
- [Relatório Supervisor, dossiês e qualidade — 2026-12-10](docs/REPORT_2026-12-10_SUPERVISOR.md)
- [Arquitetura do Supervisor](docs/SUPERVISOR.md)
- [Formato dos dossiês binários](docs/DOSSIER_FORMAT.md)
- [Registro de riscos](docs/RISK_REGISTER.md)
- [Gestão da qualidade](docs/QUALITY_MANAGEMENT.md)
- [Plano de identificação do Manager](docs/MANAGER_IDENTIFICATION.md)
- [Segurança e privacidade](SECURITY.md)

## Estado do projeto

Fundação documental em evolução. Runtime, Supervisor e Manager ainda não foram implementados. As decisões técnicas pendentes devem ser validadas por provas de conceito, benchmarks e testes de falha antes de serem tratadas como decisões de implementação.
