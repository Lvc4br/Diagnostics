# Diagnostics Runtime — contrato da ABI C v0.1

**Estado:** proposta experimental para prova de conceito. Não congelada e não representa compatibilidade binária garantida antes de revisão, compilação e testes x86/x64.

## 1. Objetivo e fronteira

A ABI C é a fronteira pública entre o Runtime e aplicações hospedeiras. A implementação interna pode usar C e C++, mas nenhuma classe, template, tipo de biblioteca C++, exceção ou mecanismo C++ atravessa a interface. Funções usam convenção C explícita; tipos numéricos têm largura fixa; estruturas começam com struct_size; strings são UTF-8 com tamanho em bytes; memória de entrada pertence ao chamador e é emprestada somente durante a chamada; handles são opacos.

A ABI não oferece controle sobre a aplicação hospedeira.

## 2. Operações v0.1

| Função | Finalidade | Garantia |
|---|---|---|
| diag_get_abi_version | Descobrir versão ABI | Não inicializa Runtime |
| diag_initialize | Criar sessão/handle | Handle válido somente em sucesso |
| diag_emit_event | Validar e enfileirar evento | Copia campos antes de retornar; sucesso significa aceitação, não persistência |
| diag_flush | Aguardar persistência local | Tempo máximo explícito; timeout não descarta dados |
| diag_get_status | Obter snapshot de saúde | Não espera por I/O |
| diag_shutdown | Parar e tentar flush final | Tempo limitado; handle invalidado ao retornar |

diag_flush foi incluída porque sem ela o integrador não teria meio explícito de solicitar e aguardar persistência local. Não deve ser chamada na thread principal/UI.

## 3. Concorrência

- diag_get_abi_version não depende de handle.
- diag_initialize deve ser chamado antes de publicar o handle para outras threads.
- diag_emit_event, diag_flush e diag_get_status no mesmo handle devem ser thread-safe.
- O integrador deve serializar diag_shutdown contra todas as demais chamadas e impedir que novas chamadas comecem durante o encerramento.
- Não é permitido usar o handle depois que diag_shutdown retornar DIAG_OK.
- Se diag_shutdown retornar DIAG_E_TIMEOUT, o handle permanece válido em estado STOPPING; o integrador pode consultar status e tentar diag_shutdown novamente. Novos eventos são rejeitados nesse estado.
- diag_emit_event valida, copia e enfileira em tempo limitado; não faz escrita síncrona em disco.
- Filas são limitadas. Sem capacidade, retorna DIAG_E_QUEUE_FULL; nunca cresce sem limite.
- Não há ordenação total entre threads concorrentes. Runtime atribui IDs/sequência na ordem de aceitação.
- diag_flush captura um watermark dos eventos aceitos no início da chamada e aguarda a persistência até esse watermark; eventos aceitos depois podem permanecer pendentes.
- diag_flush e diag_shutdown não devem ser chamados na thread de interface do PySide6.
- A implementação documentará estados transitórios observáveis por diag_get_status.

## 4. Aceitação e persistência

Os estados são distintos:
1. Recebido: chamada em processamento.
2. Aceito: evento validado e copiado para fila limitada (DIAG_S_ACCEPTED).
3. Persistido: evento gravado no journal local e confirmado pelo mecanismo de persistência.
4. Reconciliado: estado futuro do protocolo Runtime–Supervisor; não integra a garantia pública v0.1.

A ABI v0.1 não afirma que evento aceito sobreviverá a uma queda abrupta antes da persistência. diag_flush aguarda persistência local dos eventos aceitos antes da chamada, respeitando timeout. Timeout significa resultado não confirmado, não descarte nem falha definitiva.

Supervisor ainda não integra a ABI pública v0.1. Sua conexão é interna ao Runtime e não altera a semântica das chamadas.

## 5. Falhas e isolamento

- Nenhuma exceção C++ atravessa a ABI. Fronteiras públicas capturam exceções e convertem para diag_result.
- Nenhum callback da aplicação é chamado pelo Runtime na v0.1.
- Erros do Runtime não são propagados como exceções para Python/C++.
- Política exata de inicialização sob diretório indisponível/sem espaço permanece pendente.
- Runtime nunca encerra, reinicia, corrige ou controla a aplicação.
- Impacto zero não é prometido; latência, memória, CPU, disco e pressão serão medidos.

## 6. Privacidade e allowlist

O evento não contém texto livre. Aceita somente código de evento versionado, severidade enumerada, código de operação allowlisted, código numérico de resultado, duração e identificador de correlação opaco opcional.

Não registrar conteúdo de planilhas, células, tabelas, arquivos de engenharia, credenciais, dados pessoais, caminhos locais, nomes de usuários ou mensagens arbitrárias. application_id deve ser identificador técnico aprovado, não nome de pessoa ou máquina.

## 7. Estruturas e evolução

- Chamador preenche struct_size com sizeof da estrutura.
- Biblioteca valida tamanho mínimo conhecido antes de ler campos.
- Campos reservados devem ser zero.
- Bits desconhecidos em flags são rejeitados na v0.1.
- Não usar pragma pack; layout natural da ABI da plataforma.
- x86 e x64 são binários distintos e testados separadamente.
- ABI é versionada separadamente do Runtime interno e da aplicação.
- Mudanças incompatíveis exigem nova versão principal; campos novos devem ser adicionados de forma compatível e protegidos por struct_size.
- Implementação terá testes de sizeof, offsetof e layout em cada arquitetura.

## 8. Códigos de retorno

| Código | Significado |
|---|---|
| DIAG_OK | Operação concluída |
| DIAG_S_ACCEPTED | Evento aceito na fila, ainda não necessariamente persistido |
| DIAG_S_ALREADY_STOPPING | Encerramento já iniciado |
| DIAG_E_INVALID_ARGUMENT | Ponteiro, tamanho, enum ou campo inválido |
| DIAG_E_ABI_MISMATCH | Versão ABI incompatível |
| DIAG_E_NOT_INITIALIZED | Handle ausente/inválido |
| DIAG_E_QUEUE_FULL | Fila limitada sem capacidade |
| DIAG_E_STORAGE_UNAVAILABLE | Persistência indisponível |
| DIAG_E_TIMEOUT | Limite atingido; estado pode continuar pendente |
| DIAG_E_BUFFER_TOO_SMALL | Estrutura de saída menor que o mínimo |
| DIAG_E_UNSUPPORTED_VERSION | Versão/campo não suportado |
| DIAG_E_INTERNAL | Falha interna sem detalhes sensíveis |

Códigos negativos são erros; zero é sucesso completo da operação; positivos são resultados informativos.

## 9. Decisões pendentes antes de congelar

- Política de inicialização se diretório estiver indisponível ou sem espaço.
- Compartilhamento de diretório por múltiplos handles/processos e prevenção de colisões.
- Definição de persistência durável por plataforma e limites conhecidos.
- Política de eventos FATAL quando a fila estiver cheia.
- Limites máximos de timeout e frequência de diag_flush.
- Catálogo de eventos e operações aceitos.
- Identidade e autorização do processo Supervisor.
- Layout medido e validado em compiladores/targets x86 e x64.

## 10. Plano de validação

1. Compilar header em C e C++.
2. Validar exports e convenção de chamada em x86/x64.
3. Testar struct_size, campos reservados, ponteiros nulos e UTF-8 inválido.
4. Testar concorrência e fila cheia.
5. Testar flush normal, lento, falho e timeout.
6. Testar shutdown e coordenação de chamadas concorrentes.
7. Provar que exceções C++ nunca atravessam ABI.
8. Testar integração Python via ctypes sem PySide6 primeiro.
9. Provar que payload livre/conteúdo de engenharia não entra pelo contrato.
10. Medir latência, CPU, memória, tamanho e impacto em máquina antiga.

## 11. Uso no CIO

CIO/PONTE é o primeiro consumidor-piloto. O adaptador Python usará a ABI por ctypes, com códigos allowlisted e integração opcional. Se DLL não carregar ou Runtime estiver indisponível, CIO continua funcionando. O adaptador não envia valores de células, nomes/caminhos de arquivos, conteúdo de planilhas ou documentos.

A integração no CIO começa somente após a prova de conceito ABI passar nos testes C/C++, Python e comportamento degradado.
