# Contrato de integração de aplicações

## Princípio

Diagnostics observa e preserva evidência técnica. Não administra o ciclo de vida do produto hospedeiro e não participa das decisões de negócio.

## Responsabilidades do consumidor

- Fornecer um identificador estável e não pessoal da aplicação.
- Definir um diretório de dados local gravável e protegido por ACL.
- Emitir somente códigos do catálogo público.
- Usar códigos de operação previamente definidos; não inserir nomes livres.
- Executar flush e shutdown fora da thread principal/UI.
- Tratar ausência/falha do Runtime como proteção degradada, sem bloquear a função principal da aplicação.
- Não compartilhar journal entre processos.

## Estados que não podem ser confundidos

- **Accepted:** evento validado e colocado na fila de memória.
- **Persisted:** evento gravado e sincronizado no journal local.
- **Supervisor-confirmed:** ainda não implementado nesta versão; não pode ser inferido a partir de Persisted.
- **Manager-confirmed/backup-confirmed:** fora do escopo do Runtime atual.

## Servidores

Uma instância de Runtime por processo/instância de aplicação, diretório de dados separado e permissões mínimas. Não instalar como serviço privilegiado nem transmitir dados até que a identidade do serviço, ACL, protocolo IPC, autenticação e política de retenção tenham sido implementados e testados.

## Compatibilidade e versionamento

O consumidor deve consultar `diag_get_abi_version`, comparar com a versão esperada e recusar incompatibilidade sem derrubar o hospedeiro. O header e a biblioteca devem ser distribuídos como um conjunto da mesma versão. A ABI permanece experimental.
