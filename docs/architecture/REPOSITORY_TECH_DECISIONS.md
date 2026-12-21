# ADR — Papel do Diagnostics no padrão tecnológico EGT

**Status:** Aceito como direção de integração; implementação por produto continua gradual.  
**Relacionado:** EGT-STD-001.

## Contexto
Diagnostics é um projeto independente que fornece capacidades de diagnóstico e supervisão. Não deve absorver regras de negócio dos produtos EGT nem se tornar dependência obrigatória de toda aplicação.

## Decisão
- Manter Diagnostics como SDK/componente transversal, com contratos versionados.
- Produtos consumidores integram apenas as capacidades necessárias e devem continuar operacionais se o diagnóstico estiver indisponível, salvo requisito explícito.
- Registrar eventos técnicos mínimos; não coletar conteúdo de engenharia, planilhas, documentos ou dados pessoais por padrão.
- Distinguir estabilidade de Runtime, ABI, IPC, Supervisor e Manager. Protocolos experimentais devem permanecer identificados como experimentais.
- Antes de promover IPC ou autenticação a produção, exigir revisão de ameaça, autenticação/integridade criptográfica, testes de compatibilidade e documentação do protocolo.
- Distribuição e suporte devem considerar Windows e hardware antigos; não declarar compatibilidade sem testes reais.

## Fora do escopo
Este ADR não aprova mover o código consumidor do CIO para este repositório, não define licença comercial e não declara Manager como GUI ou serviço central.

## Consequências
Os produtos podem compartilhar diagnóstico sem acoplamento de domínio. Cada integração precisa de testes de contrato, falha, recuperação e desligamento seguro.
