# Dossiês Diagnostics — estrutura binária, códigos e proteção

**Data:** 10/12/2026  
**Estado:** direção conceitual aceita; formato, algoritmos e parâmetros ainda não escolhidos.

## 1. Objetivo

O Diagnostics produzirá dois fluxos relacionados, mas diferentes:

1. **Pacote diário:** histórico cronológico de eventos permitidos, operações, dependências, avisos, erros comuns, recuperações e encerramento. É voltado à reconstrução do funcionamento ao longo do tempo.
2. **Dossiê de emergência:** contexto técnico ampliado de uma ocorrência grave/fatal, incluindo o que se sabe antes, durante e depois da falha, além do estado de proteção do próprio Diagnostics.

Um fluxo não substitui o outro. O envio de um dossiê de emergência não autoriza reduzir ou omitir o histórico diário. Ambos devem ser correlacionáveis por IDs de sessão, evento e ocorrência.

“Completo” significa completo dentro da allowlist, sanitização e regras de privacidade. Não significa coletar indiscriminadamente documentos, dados pessoais, credenciais, telas ou conteúdo de engenharia.

## 2. Formato binário: conceitos distintos

A intenção é transmitir dossiês compactos em formato binário. É necessário separar:
- **representação binária/serialização:** estrutura os campos em bytes;
- **codificação:** representa valores e identificadores;
- **compactação:** reduz o volume;
- **criptografia:** protege a confidencialidade;
- **integridade:** detecta alteração ou corrupção;
- **assinatura digital:** permite verificar autenticidade e integridade do conteúdo assinado.

Um arquivo binário não é automaticamente criptografado. Um catálogo de códigos ou uma substituição semelhante a uma cifra histórica não substitui criptografia moderna. A analogia com a máquina Enigma descreve a intenção de uma representação opaca, mas o projeto não deve criar algoritmo criptográfico próprio.

## 3. Pipeline conceitual do dossiê

1. Coletar apenas campos permitidos e sanitizados.
2. Estruturar eventos, relações, códigos, tempos e estado de proteção.
3. Serializar em formato binário versionado.
4. Compactar sem remover informação necessária.
5. Criptografar com mecanismo autenticado moderno, quando o pacote exigir confidencialidade.
6. Gerar manifesto com IDs, versão do esquema, contagens, tamanhos e hashes.
7. Assinar manifesto/pacote conforme a cadeia de confiança definida.
8. Transmitir ao Manager configurado e autorizado.
9. Validar no Manager antes de persistir ou emitir qualquer autorização de exclusão.

O pipeline e os algoritmos exatos dependem de provas de tamanho, desempenho, compatibilidade e segurança.

## 4. Formatos e ferramentas em avaliação

| Opção | Vantagens | Custos/limitações |
|---|---|---|
| CBOR | Binário compacto, estrutura tipada e ecossistema padronizado | Exige esquema e disciplina de compatibilidade |
| MessagePack | Binário compacto e simples de serializar | Contrato e evolução de esquema precisam ser definidos |
| Protocol Buffers | Esquema explícito e evolução controlada | Geração de código/runtime e footprint devem ser medidos |
| JSONL | Fácil inspeção e escrita incremental | Mais verboso; não é o formato final compacto pretendido para transporte |
| SQLite | Consultas e transações locais | Não é por si só um formato de transporte criptografado; concorrência e empacotamento exigem cuidado |

Para compactação, Zstandard é candidato a benchmark, não escolha final. Para confidencialidade, avaliar criptografia autenticada moderna e gestão de chaves adequada. Não implementar cifra própria.

## 5. Catálogo de códigos de evento/falha

O catálogo identifica **tipos** de eventos ou falhas. Cada ocorrência concreta também terá um occurrence_id aleatório e cada evento um event_id próprio. O código de tipo não identifica uma ocorrência individual.

Códigos iniciais propostos:

| Código | Significado |
|---|---|
| 0001 | Encerramento forçado da aplicação |
| 0002 | Encerramento inesperado da aplicação |
| 0003 | Travamento da aplicação |
| 0004 | Exceção não tratada |
| 0005 | Falha fatal da aplicação |
| 0006 | Falha de inicialização da aplicação |
| 0007 | Falha durante encerramento |
| 0101 | Runtime não iniciou |
| 0102 | Runtime encerrado inesperadamente |
| 0103 | Runtime travado |
| 0104 | Falha interna do Runtime |
| 0105 | Falha de persistência do Runtime |
| 0106 | Corrupção de dados do Runtime |
| 0201 | Supervisor não iniciou |
| 0202 | Supervisor encerrado inesperadamente |
| 0203 | Supervisor travado |
| 0204 | Falha interna do Supervisor |
| 0205 | Supervisor não confirmou persistência |
| 0206 | Falha de recuperação do Supervisor |
| 0301 | Falha de comunicação Runtime–Supervisor |
| 0302 | IPC interrompido |
| 0303 | Mensagem inválida |
| 0304 | Mensagem duplicada |
| 0305 | Sequência inconsistente |
| 0306 | Falha de autenticação local |
| 0401 | Armazenamento indisponível |
| 0402 | Espaço insuficiente |
| 0403 | Falha de gravação |
| 0404 | Arquivo corrompido |
| 0405 | Falha de compactação |
| 0406 | Falha de integridade |
| 0407 | Cota de armazenamento atingida |
| 0501 | Manager indisponível |
| 0502 | Falha de conexão com Manager |
| 0503 | Envio interrompido |
| 0504 | Pacote rejeitado |
| 0505 | Falha de validação central |
| 0506 | Backup central não confirmado |
| 0507 | Autorização de exclusão inválida |
| 0601 | Falha de recuperação |
| 0602 | Divergência entre cópias |
| 0603 | Eventos ausentes |
| 0604 | Eventos fora de ordem |
| 0605 | Sessão incompleta |
| 0701 | Falha de autodiagnóstico |
| 0702 | Integridade do Diagnostics comprometida |
| 0703 | Configuração inválida |
| 0704 | Versão incompatível |
| 0705 | Proteção degradada |

Esta lista é provisória. Os códigos devem ser permanentes: não reutilizar um código para outro significado. Correções de descrição devem ser versionadas e preservar a interpretação histórica.

O catálogo precisa definir para cada código: significado, componente, condição de detecção, severidade, evidência mínima, possíveis causas, consequências, ação de preservação e limitações. O código não pode afirmar uma causa que o sistema não conseguiu comprovar. Exemplo: detectar encerramento forçado não prova, sozinho, quem ou o que o provocou.

## 6. Dicionário do Manager e interpretação híbrida

Direção aceita: o Manager mantém um catálogo/dicionário de tradução protegido e versionado. O pacote leva códigos compactos, versão do catálogo e metadados essenciais para que possa ser identificado e validado mesmo sem consulta imediata ao Manager.

O modelo híbrido evita repetir descrições longas em cada evento e preserva a capacidade de interpretar o pacote no futuro. A versão do catálogo nunca pode ser omitida. O Manager deve preservar versões antigas e impedir que mudanças de legenda reescrevam o significado histórico.

**Decisão conceitual:** opção híbrida (C) — códigos compactos + versão do catálogo + metadados essenciais.  
**Pendente:** campos exatos, formato do dicionário, política de compatibilidade e mecanismo de atualização/cache.

## 7. Estado de proteção incorporado

Os dossiês de emergência e pacotes diários devem registrar o estado de proteção relevante. Não basta um estado final: é necessário preservar as transições antes, durante e depois da ocorrência.

Campos conceituais:
- estado geral: NORMAL, DEGRADADO, CRÍTICO ou DESCONHECIDO;
- estado do Runtime e Supervisor;
- última comunicação IPC válida;
- última persistência confirmada de cada componente;
- estado e tamanho da fila pendente;
- estado do Manager e da transmissão;
- resultado das verificações de integridade;
- recuperação em andamento/concluída/pendente;
- timestamp e evidência da última verificação;
- histórico de transições e motivo da degradação.

Conexão não equivale a proteção. Um componente pode estar conectado e incapaz de persistir dados. Se não houver evidência suficiente, registrar DESCONHECIDO em vez de NORMAL.

## 8. Manifesto e integridade

O manifesto deverá permitir validar, no mínimo:
- ID único do pacote e tipo (diário/emergência);
- IDs de sessão, evento e ocorrência relacionados;
- versão do esquema e catálogo;
- componente/versão produtora;
- contagens e intervalos de sequência;
- tamanhos e hashes dos segmentos;
- estado de proteção incluído;
- metadados de criptografia/assinatura necessários à validação.

A estrutura final, algoritmos, campos e serialização ainda serão definidos. Hash não prova autoria; assinatura digital não substitui criptografia.

## 9. Privacidade

O binário não é mecanismo de anonimização. Os mesmos controles de privacidade aplicam-se antes da serialização e depois da descriptografia:
- allowlist e minimização;
- sanitização;
- nenhum segredo, credencial ou conteúdo de engenharia;
- nenhum nome real de usuário/máquina ou caminho pessoal;
- identificadores aleatórios sem derivação de hardware;
- controle de acesso e retenção.

## 10. Exclusão após backup

O pacote original e seus segmentos locais permanecem preservados até o Manager emitir autorização verificável, individual e vinculada ao ID/hash exatos, confirmando recepção integral, validação, persistência durável, backup concluído e integridade/recuperabilidade do backup. Envio, recebimento ou resposta HTTP positiva não bastam. Falha, resposta ambígua, hash divergente ou backup incompleto mantêm a cópia local.

## 11. Pendências técnicas

- escolher serialização binária após benchmark;
- escolher compactação após benchmark;
- definir criptografia, assinatura e gestão de chaves;
- definir esquema/manifesto versionado;
- fechar catálogo, severidade e evidência por código;
- definir limites e cotas;
- definir cache e compatibilidade dos dicionários antigos;
- validar x86/x64 e Windows mínimo;
- testar truncamento, corrupção, replay, duplicação, interrupção e recuperação.
