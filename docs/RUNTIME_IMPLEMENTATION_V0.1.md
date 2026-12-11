# Runtime nativo — implementação inicial v0.1

**Estado: protótipo executável em validação CI. Não é release nem contrato congelado.**

## O que esta primeira implementação faz

- Implementa as seis funções da ABI C v0.1.
- Expõe uma biblioteca compartilhada nativa, um exemplo consumidor escrito em C e o utilitário `diag_inspect` para leitura local do journal.
- Valida os tamanhos básicos das estruturas, versão ABI, identificador técnico da aplicação, severidade, flags e catálogo inicial de sete códigos de evento; códigos desconhecidos são rejeitados.
- Não recebe texto livre nem conteúdo de arquivos/documentos/planilhas.
- Usa fila limitada em memória e uma thread de persistência separada da thread chamadora.
- Grava registros binários fixos com sequência, timestamp UTC em milissegundos e CRC32 para detectar corrupção acidental.
- Usa FlushFileBuffers no Windows e fdatasync em POSIX antes de contabilizar o evento como persistido.
- Implementa flush com timeout e status de aceitos/pendentes/persistidos.
- Reabre o journal existente, verifica todos os registros e recupera a sequência antes de aceitar novos eventos.
- Interrompe a inicialização se encontrar segmento com tamanho incompleto, sequência inválida ou checksum incorreto; não trunca nem sobrescreve o arquivo danificado.

## Inspeção local\n\nApós compilar, execute `diag_inspect <caminho>/events.bin`. O utilitário é somente leitura: valida enquadramento, sequência e CRC32, lista metadados técnicos permitidos e encerra com erro ao encontrar registro inválido. Não repara nem modifica o arquivo.\n\n## Construção

Na raiz do repositório:

```sh
cmake -S runtime -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

O workflow `.github/workflows/runtime-poc.yml` executa build e smoke test em Windows x64 e Ubuntu x64.

## Limitações conhecidas

- Journal binário é provisório; backend final ainda depende da comparação e dos testes.
- CRC32 detecta corrupção acidental; não oferece autenticidade, proteção contra adulteração deliberada ou criptografia.
- Não há rotação/quarentena integrada ao Runtime ainda. A recuperação atual valida e recusa abrir journal danificado; preserva o arquivo, mas exige ferramenta/procedimento posterior para recuperação.
- Não há Supervisor, IPC, cópia independente ou confirmação dupla nesta implementação.
- Não há Manager, transmissão, criptografia de pacotes, assinatura digital, retenção ou política de exclusão.
- O catálogo de sete códigos de evento é inicial e ainda precisa ser versionado/revisado; códigos de operação são numéricos limitados a 0–9999, mas o catálogo definitivo de operações ainda não foi aprovado.
- A implementação atual usa um lock exclusivo lateral (`events.bin.lock`) para permitir somente um processo/handle escritor por diretório; a segunda inicialização deve falhar sem tocar no journal. O lock é liberado no encerramento do Runtime.
- O smoke test valida rejeição de evento inválido/desconhecido, recusa de segundo escritor, persistência após reinício e recusa de journal com cauda incompleta sem modificar o arquivo. Ainda não há testes de fila cheia, falha real de disco cheio, perda de energia, x86, Windows 7 ou máquinas antigas da EGT.
- A fila é limitada a 1.024 eventos. O flush persiste eventos aceitos até o watermark capturado no início da chamada.
- Cada evento é sincronizado individualmente; isso favorece clareza de confirmação, mas pode reduzir throughput. A estratégia de batching será medida antes da versão beta.
- A persistência do arquivo é sincronizada; a durabilidade da criação do diretório/entrada de diretório e comportamento em todos os filesystems ainda precisam de validação.
- O limite de tamanho, RAM, CPU e latência ainda não foi medido.

## Semântica importante

- `DIAG_S_ACCEPTED` significa somente que o evento foi validado e copiado para a fila.
- `DIAG_OK` de `diag_flush` significa que todos os eventos aceitos até o watermark foram sincronizados pelo mecanismo de persistência usado nesta plataforma.
- Se ocorrer erro de armazenamento, o Runtime entra em estado CRITICAL e não confirma o evento como persistido.
- O Runtime nunca reinicia, encerra, corrige ou controla a aplicação hospedeira.
- Supervisor aparece como UNKNOWN porque ainda não está conectado.

## Próximos critérios antes de beta

1. Testes negativos de ABI e estruturas inválidas.
2. Testes de falha de escrita/sync e fila cheia.
3. Estratégia de recuperação por quarentena integrada sem sobrescrever evidências.
4. Exclusão mútua ou política explícita para múltiplos processos/diretórios.
5. Integração e isolamento com Supervisor.
6. Testes x86 e avaliação Windows 7/Windows 10/11 em máquinas representativas.
7. Medição de DLL, dependências, RAM, CPU, latência e impacto na aplicação hospedeira.
8. Inspector de leitura e pacote portátil.
