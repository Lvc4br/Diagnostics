# Diagnostics

Sistema independente de diagnóstico, rastreabilidade e preservação de falhas em aplicações.

O objetivo é reconstruir tecnicamente o que aconteceu durante a execução de uma aplicação: tarefas, atividades, operações, dependências, eventos, falhas, consequências e recuperação.

## Componentes

- **Diagnostics Runtime:** primeira etapa. Componente leve, local e sem interface, incorporado ou distribuído junto aos executáveis monitorados.
- **Diagnostics Manager:** etapa futura. Ferramenta para importar, analisar e reconstruir relatórios produzidos pelo Runtime.

Os dois componentes pertencem a este único repositório e produto.

## Princípios

- Funcionamento local e offline.
- Sem telemetria ou envio automático.
- Captura seletiva e baixo impacto na aplicação.
- Privacidade por padrão e coleta mínima.
- Registro correlacionado de tarefas, operações, dependências e eventos.
- Preservação prioritária de ocorrências fatais.
- Armazenamento local com retenção configurável.
- Formato de relatório independente da linguagem de implementação.
- Compatibilidade-alvo Windows 7 ou posterior, x86 e x64.

## Limites iniciais de distribuição

- Runtime incorporado: meta de até 5 MB.
- Pacote completo Diagnostics (Runtime + Supervisor + dependências próprias): teto de 10 MB.
- Acréscimo no executável/pacote consumidor: medido separadamente em cada integração.

Os limites ainda precisam ser comprovados por builds e benchmarks nas arquiteturas e sistemas-alvo. Consulte a especificação e o registro de decisões para detalhes e pendências.

## Estado do projeto

Fundação documental e decisões iniciais de plataforma/tamanho registradas. A implementação ainda não foi iniciada; a próxima etapa é realizar provas técnicas comparáveis antes de fixar a arquitetura de implementação.

## Documentação

- [Relatório de trabalho — 2026-12-10](docs/REPORT_2026-12-10.md)
- [Especificação](docs/SPECIFICATION.md)
- [Arquitetura](docs/ARCHITECTURE.md)
- [Registro de decisões](docs/DECISIONS.md)
- [Plano de desenvolvimento](docs/ROADMAP.md)
- [Segurança e privacidade](SECURITY.md)


## Atualização arquitetural — 2026-12-10

A nomenclatura e o fluxo foram esclarecidos:

- **Diagnostics Runtime:** componente local distribuído com o executável monitorado; registra, persiste, compacta e gerencia pendências.
- **Diagnostics Supervisor:** processo independente; recebe eventos continuamente, mantém cópia persistida e detecta encerramentos inesperados.
- **Diagnostics Manager (Server):** são o mesmo componente central, planejado para etapa futura e administrado pelo responsável do produto. “Server” descreve a função central do Manager; não é um quarto componente.

O Runtime e o Supervisor devem funcionar sem depender da disponibilidade do Manager. Ocorrências graves terão prioridade de encaminhamento quando o Manager estiver configurado e disponível. Os registros locais serão fechados em segmentos diários e compactados; a ideia atual é enviar os pacotes diários em lote mensal. Arquivos locais só poderão ser removidos após confirmação verificável de que o Manager validou e armazenou os dados.

A arquitetura adota persistência redundante Runtime/Supervisor, integridade, reconciliação e recuperação. O Supervisor terá proteção essencial ativa no modo completo e comportamento adaptativo para reduzir trabalho secundário quando ocioso. Formato, protocolo, autenticação, autorização, retenção e benchmarks continuam pendentes.

O teto de 10 MB refere-se ao pacote distribuído Runtime + Supervisor + dependências próprias, não aos arquivos de log e pacotes ZIP gerados durante a execução.


**Precedência documental:** esta atualização substitui a formulação anterior de “sem envio automático”. O produto não fará telemetria para terceiros; a entrega de diagnósticos ao Manager configurado seguirá a política de transmissão, autorização e segurança que ainda será definida.


## Regra de exclusão após backup confirmado

Dossiês de emergência e pacotes locais **não podem ser excluídos apenas porque foram enviados ou recebidos**. A exclusão só é autorizada após o Diagnostics Manager confirmar explicitamente, para cada dossiê/pacote, que:

1. recebeu e validou o conteúdo e sua integridade;
2. persistiu os dados no armazenamento central; e
3. concluiu um backup válido e verificável, com capacidade de recuperação.

A autorização deve ser verificável e vinculada ao ID e hash exatos do conteúdo, além da identificação do backup. Sem confirmação válida — inclusive em caso de Manager offline, falha, resposta perdida, divergência ou backup incompleto — a cópia local permanece preservada. Um recibo mínimo de entrega pode permanecer após a exclusão do conteúdo para evitar reenvios e permitir auditoria.
