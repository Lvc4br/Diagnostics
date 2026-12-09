# Segurança e privacidade — Diagnostics

## Objetivo

Proteger os dados registrados pelo Diagnostics e impedir que a ferramenta se transforme em mecanismo de monitoramento de pessoas ou de conteúdo corporativo.

## Dados que não devem ser coletados

- nomes de funcionários, nomes de contas ou identificadores pessoais;
- nome real do computador, IP e MAC;
- senhas, tokens, chaves ou credenciais;
- conteúdo de documentos, planilhas, projetos e dados de engenharia;
- screenshots, teclas ou cliques indiscriminados;
- arquivos pessoais ou atividade fora da aplicação.

## Identificação

O identificador de instalação deve ser aleatório, persistente e não derivado de hardware, conta Windows ou rede. O identificador não deve ser apresentado como anonimização absoluta: horários, sequência de eventos e contexto operacional podem permitir associação indireta.

## Coleta seletiva

Cada integração deve declarar uma allowlist de campos e eventos. Aplicar sanitização adicional antes de persistir. Campos livres devem ser evitados ou limitados. Dados desconhecidos não devem ser registrados por padrão.

## Armazenamento e acesso

- armazenamento local;
- permissões de acesso restritas;
- limites de tamanho e retenção;
- integridade e recuperação de registros;
- exclusão controlada;
- encaminhamento somente manual e autorizado;
- nenhum envio automático ou conexão externa.

A criptografia em repouso e a gestão de chaves ainda precisam de decisão técnica. Opções iniciais: DPAPI do Windows ou criptografia independente com gestão de chaves.

## Falhas e robustez

O Diagnostics deve falhar de forma isolada, sem propagar exceções não tratadas à aplicação. Filas e arquivos devem ter limites. Falhas fatais recebem prioridade de preservação, respeitando limites físicos e de processo documentados na especificação.

## Revisão de segurança antes de release

- revisar allowlists e sanitização;
- testar vazamento de dados proibidos;
- testar permissões de arquivos e IPC;
- validar limites contra arquivos malformados e excessivos;
- testar corrupção parcial e recuperação;
- verificar dependências e cadeia de build;
- documentar vulnerabilidades e processo de correção.
