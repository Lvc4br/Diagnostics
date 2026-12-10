# Diagnostics Supervisor — arquitetura e requisitos

**Data:** 10/12/2026  
**Estado:** diretrizes conceituais aceitas; implementação e parâmetros quantitativos pendentes.  
**Escopo:** processo independente de proteção local entre Runtime e Manager.

## 1. Papel do Supervisor

O Supervisor é um processo independente do processo da aplicação monitorada. Sua função é receber eventos do Runtime, manter uma cópia persistida independente, acompanhar a saúde dos componentes, detectar interrupções e apoiar a recuperação.

O Supervisor observa e preserva. Não controla, corrige, encerra ou modifica a aplicação monitorada, seus arquivos de engenharia ou seu fluxo de negócio.

## 2. Regra fundamental: falha isolada

A falha do Supervisor não pode, por si só, derrubar, bloquear ou impedir a aplicação monitorada de continuar funcionando.

Requisitos:
- Runtime e Supervisor executam em processos separados.
- O Runtime mantém persistência local própria; o Supervisor nunca é a única cópia.
- A comunicação Runtime–Supervisor não pode bloquear indefinidamente o caminho principal da aplicação.
- Toda operação de IPC deve ter timeout, fila limitada e tratamento de desconexão.
- A indisponibilidade do Supervisor muda o estado de proteção para degradado/desconhecido, mas não interrompe a aplicação.
- O Runtime continua registrando localmente enquanto houver capacidade de armazenamento.
- Reinicializações do Supervisor devem ser limitadas, com backoff e prevenção de ciclos infinitos.
- A falha de qualquer componente do Diagnostics deve ser isolada e registrada quando houver capacidade de registro.

A proteção é de melhor esforço dentro dos limites físicos e operacionais. Não existe garantia absoluta contra perda de energia, falha física do disco, falha do sistema operacional ou destruição simultânea das cópias.

## 3. Inicialização e ciclo de vida

Direção aceita: Supervisor como processo independente iniciado junto com a aplicação monitorada, sem exigir instalação como serviço permanente do Windows na primeira versão.

O Supervisor deve possuir identidade de sessão, versão, estado próprio e mecanismo controlado de inicialização/encerramento. A falha ao iniciar precisa ser detectável. O Runtime continua em modo local degradado se o Supervisor não estiver disponível.

**Pendente:** definir se haverá uma instância por aplicação ou um Supervisor compartilhado por múltiplas aplicações. A escolha dependerá de isolamento, consumo agregado, complexidade e testes.

## 4. Monitoramento de saúde e estado de proteção

O Supervisor e o Runtime realizam verificações cruzadas. A saúde não pode ser inferida apenas pela existência do processo ou pela conexão IPC.

Verificações relevantes:
- processo e atividade do Runtime;
- processo e atividade do Supervisor;
- comunicação IPC recente e válida;
- persistência local do Runtime;
- persistência independente do Supervisor;
- continuidade de sequência e integridade;
- fila pendente e capacidade de armazenamento;
- Manager configurado, alcançável e funcional;
- estado da transmissão, validação e backup central, quando aplicável.

Estados gerais:
- **NORMAL:** funções essenciais verificadas e operacionais.
- **DEGRADADO:** parte da proteção indisponível, mas coleta/preservação local ainda possível.
- **CRÍTICO:** função essencial de coleta ou preservação comprometida.
- **DESCONHECIDO:** evidência insuficiente para afirmar saúde.

Cada estado deve incluir instante da verificação, última evidência válida, componentes afetados, motivo e transições anteriores. “Conectado” não significa “protegido”: persistência e integridade também precisam ser verificadas.

## 5. Proteção contra impacto no computador

A recuperação e reconciliação devem operar em segundo plano, sem exigir interação do usuário e sem competir agressivamente com a aplicação.

Controles necessários:
- limites configuráveis de CPU, memória, filas, buffers, disco e rede;
- operações secundárias interrompíveis e retomáveis;
- prioridade inferior para compactação, reconciliação extensa e transmissão;
- suspensão/adiamento sob pressão de recursos;
- ausência de espera indefinida em chamadas do Runtime;
- nenhuma recuperação na thread principal da aplicação;
- nenhuma alteração em arquivos da aplicação monitorada;
- retomada idempotente após reinício.

O objetivo verificável é impacto operacional mínimo dentro de limites medidos. “Impacto zero” não será prometido sem evidência, e o produto deve expor a degradação quando não conseguir preservar.

## 6. Persistência independente e confirmação

O Runtime persiste primeiro em sua área local e encaminha eventos ao Supervisor. O Supervisor valida e persiste sua cópia independente. A confirmação ao Runtime só ocorre depois da persistência durável definida e testada, nunca apenas após receber a mensagem em memória.

Eventos devem possuir IDs únicos, sequência, referência à sessão e mecanismo de integridade. O protocolo deve detectar duplicação, lacuna, truncamento, corrupção e reordenação.

## 7. Recuperação e reconciliação silenciosas

A reconciliação compara as cópias, sequências, manifestos e hashes; identifica eventos ausentes, duplicados ou divergentes; recupera apenas o que pode ser comprovado; e registra lacunas sem inventar dados.

A recuperação:
- ocorre fora do caminho principal;
- é limitada por recursos;
- pode ser pausada e retomada;
- é idempotente;
- não bloqueia a inicialização da aplicação;
- não altera dados de negócio;
- não apaga fonte original antes de validar a cópia recuperada.

## 8. Armazenamento inteligente

O Supervisor deve monitorar cotas, espaço disponível, volume das filas e crescimento dos dados. A política deve diferenciar eventos comuns, recorrentes, graves, fatais, dossiês e recibos.

Compactação, deduplicação e rotação são operações secundárias e não podem destruir a fonte incremental antes da validação do pacote. Dados críticos não podem ser descartados silenciosamente. Cotas, reserva de emergência, retenção e comportamento exato sob disco cheio permanecem pendentes de benchmark e aprovação.

## 9. Autodiagnóstico e verificação cruzada

O Supervisor registra sua inicialização, versão, atividade, persistência, falhas internas, tentativas de recuperação e encerramento quando possível. O Runtime verifica a disponibilidade do Supervisor; o Supervisor verifica o Runtime; o Manager valida os pacotes recebidos.

O autodiagnóstico não é infalível. Se uma verificação não puder ser concluída, o resultado deve ser DESCONHECIDO, não NORMAL. Testes não devem ser destrutivos nem modificar dados de produção.

## 10. Segurança local

Requisitos direcionais:
- autenticação mútua entre Runtime e Supervisor;
- IPC restrito a identidades e permissões autorizadas;
- validação de esquema, tamanho, sequência e integridade;
- proteção contra replay e mensagens duplicadas;
- menor privilégio e ACLs adequadas;
- proteção dos arquivos e chaves;
- ausência de segredos, dados pessoais e conteúdo de engenharia nos identificadores e metadados não autorizados.

Mecanismos criptográficos, gestão de chaves, rotação, recuperação e compatibilidade com Windows 7+ precisam ser definidos e testados antes da implementação final.

## 11. Critérios de validação

A aprovação do Supervisor exige testes reproduzíveis de:
- encerramento forçado e travamento do Runtime;
- encerramento, travamento e reinicialização do Supervisor;
- perda e restauração do IPC;
- mensagens duplicadas, fora de ordem e inválidas;
- disco cheio, falha de gravação e corrupção;
- falta de memória e pressão de CPU/disco;
- recuperação interrompida e retomada;
- Manager offline, envio interrompido e confirmação perdida;
- prova de que falha do Supervisor não encerra nem bloqueia a aplicação;
- medições em máquinas antigas e nas arquiteturas Windows x86/x64 suportadas.

Nenhuma garantia de desempenho, compatibilidade ou preservação será declarada antes das evidências correspondentes.
