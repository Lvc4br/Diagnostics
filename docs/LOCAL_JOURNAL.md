# Diagnostics Runtime — avaliação do journal local

**Estado:** avaliação arquitetural para orientar a primeira implementação. O formato ainda não foi congelado.

## 1. O que o journal precisa fazer

O journal é a primeira camada de persistência do Runtime. Deve:
- aceitar eventos incrementalmente sem depender do Manager ou da rede;
- distinguir evento recebido, enfileirado e persistido;
- permitir flush com limite de tempo e sem bloquear a thread principal da aplicação;
- sobreviver a encerramentos inesperados na medida permitida pelo sistema operacional e pelo hardware;
- detectar registros incompletos, truncados, duplicados ou corrompidos;
- permitir recuperação sem inventar eventos ausentes;
- suportar versões de esquema e catálogo;
- operar com footprint pequeno em Windows x86/x64;
- preservar a privacidade: somente campos allowlisted, sem texto livre ou payload da aplicação.

Journal local não é o ZIP diário nem o dossiê de emergência. É o registro operacional primário do qual os pacotes podem ser construídos depois.

## 2. Alternativas

| Alternativa | Vantagens | Desvantagens | Adequação |
|---|---|---|---|
| Arquivo binário append-only próprio | Escrita sequencial, footprint pequeno, controle do framing, recuperação por varredura, formato compacto | Exige projetar framing, versão, integridade, concorrência, recuperação e ferramentas de inspeção; risco de bugs no formato próprio | Forte candidato para Runtime incorporado |
| SQLite | Transações maduras, índices e consultas, recuperação conhecida, ferramentas de inspeção | Biblioteca adicional, WAL/SHM, política de checkpoint, locking e custo maior que gravação sequencial simples; footprint e I/O precisam ser medidos | Bom para consulta/Manager ou armazenamento local com requisitos relacionais |
| JSONL | Fácil inspeção e depuração, interoperável, append simples | Maior volume, parsing, risco de registros parciais e escaping, menos eficiente para grande volume | Útil em exportação/debug controlado, não preferido como journal primário |
| MessagePack/CBOR/Protobuf em arquivo | Serialização binária padronizada ou schema-driven, menor payload que JSON | Ainda precisa definir framing, append, recuperação, integridade e durabilidade; dependência/geração de código | Candidatos para payload, não resolvem o journal por si só |

ZIP é formato de empacotamento, não journal ativo: não deve ser reescrito a cada evento.

## 3. Direção recomendada para protótipo

Testar primeiro um **journal binário append-only, com framing versionado e registros independentes**, sem criar criptografia própria e sem comprimir cada evento individualmente.

Estrutura lógica sugerida para cada frame:
1. magic/assinatura do formato;
2. versão do formato e tipo de registro;
3. tamanho total e tamanho do cabeçalho;
4. sequência monotônica por sessão;
5. event_id/occurrence_id opacos;
6. timestamp UTC e severidade;
7. código de evento/operação e campos numéricos allowlisted;
8. checksum ou hash de integridade do frame.

A representação exata, larguras, endianness, algoritmo de integridade e política de sincronização ainda precisam ser especificados e testados. Não gravar strings arbitrárias nem conteúdo da aplicação.

## 4. Durabilidade e flush

- diag_emit_event valida e copia para fila limitada; não promete persistência.
- diag_flush captura um watermark no início e espera até que todos os eventos aceitos até aquele ponto estejam persistidos ou o timeout expire.
- Persistido significa que o Runtime concluiu a escrita do frame e executou a primitiva de sincronização durável da plataforma definida para o backend.
- No Windows, a implementação deve avaliar FlushFileBuffers; em POSIX, fsync/fdatasync. A garantia final continua limitada por filesystem, driver, cache do dispositivo e hardware.
- A implementação deve registrar falhas de flush e nunca reportar sucesso durável quando apenas escreveu em buffer de usuário.
- Não chamar flush na thread UI. A política de batching deve equilibrar latência, custo de I/O e janela de perda e será medida.

## 5. Recuperação de arquivo

Na inicialização:
- validar cabeçalho e versão;
- percorrer frames em sequência;
- validar tamanho, limites, checksum e sequência;
- aceitar somente frames completos e válidos;
- identificar o primeiro frame incompleto/corrompido;
- preservar evidência da cauda inválida para análise, sem sobrescrever silenciosamente;
- registrar lacunas e corrupção como ocorrências Diagnostics;
- não reconstruir eventos cujo conteúdo não esteja comprovado.

A recuperação precisa ser idempotente e testada com truncamento em cada fronteira relevante, corrupção de bytes, disco cheio, falha de escrita e encerramento durante flush.

## 6. Comparação de custo e riscos

| Critério | Binário append-only | SQLite | JSONL |
|---|---|---|---|
| Escrita sequencial | Muito boa em princípio | Boa, mas transacional | Boa |
| Consulta ad hoc | Fraca sem indexador | Muito boa | Limitada |
| Footprint | Potencialmente menor; precisa medir | Dependência maior | Código simples, dados maiores |
| Recuperação | Responsabilidade do projeto | Recursos maduros, ainda exige testes | Varredura simples, sem transação |
| Interoperabilidade | Exige especificação | Alta | Alta |
| Risco de implementação | Alto | Médio | Médio |
| Uso sugerido | Runtime | Manager/consulta local | Exportação diagnóstica controlada |

## 7. Plano de prova de conceito

Implementar o mesmo workload nos três candidatos onde for comparável:
- eventos de tamanho e frequência controlados;
- append sequencial;
- flush por evento e por lote;
- encerramento abrupto em diferentes pontos;
- truncamento/corrupção;
- disco cheio e erro de I/O;
- recuperação e contagem de eventos válidos;
- concorrência de múltiplas threads;
- consumo de CPU, memória, latência p50/p95/p99, bytes/evento e tempo de recuperação;
- tamanho da DLL/dependências em x86 e x64.

Não usar resultados simulados como medições. Registrar versão do compilador, flags, sistema operacional, filesystem, hardware e parâmetros do teste.

## 8. Decisão pendente

A direção binária append-only é uma recomendação para protótipo, não uma escolha final. A decisão depende de prova de conceito real e comparação com SQLite e JSONL. O formato final deve ser versionado, documentado e ter testes de compatibilidade e recuperação antes de armazenar dados operacionais reais.


## Resultado inicial

A primeira comparação Python foi executada em GitHub Actions Linux e Windows com 10.000 eventos e lote 100. Os três formatos recuperaram todos os eventos. SQLite teve menor tamanho final no protótipo (29,08 bytes/evento), binário ficou próximo em throughput e JSONL foi maior/lento. Esses números não representam Runtime nativo e não determinam a escolha. Ver [relatório completo](REPORT_2026-12-11_JOURNAL_POC.md).
