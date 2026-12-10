# Relatório de trabalho — Diagnostics: Supervisor, riscos, dossiês e qualidade

**Data:** 10/12/2026  
**Repositório:** Lvc4br/Diagnostics  
**Branch:** main  
**Natureza:** consolidação de requisitos e arquitetura conceitual.  
**Implementação:** não iniciada.

## 1. Objetivo da atualização

Consolidar a discussão sobre proteção do Supervisor, riscos de ponta a ponta, catálogo de falhas, recuperação silenciosa, armazenamento inteligente, estado de proteção, dossiês binários e alinhamento à ISO 9001.

## 2. Diretrizes consolidadas

### 2.1 Falha isolada do Supervisor

- Supervisor é processo independente.
- Sua falha não deve encerrar, bloquear ou impedir a aplicação monitorada de continuar.
- Runtime mantém persistência local própria e não depende do Supervisor para registrar.
- IPC terá timeout, fila limitada e tratamento de desconexão.
- Supervisor indisponível significa proteção degradada/desconhecida, não interrupção automática da aplicação.
- Reinicializações serão limitadas e controladas.
- Não há garantia absoluta contra falhas físicas, energia, sistema operacional ou perda simultânea das cópias.

A direção aprovada é iniciar o Supervisor junto com a aplicação como processo independente, sem exigir serviço permanente do Windows na primeira versão. A decisão entre uma instância por aplicação ou uma instância compartilhada permanece pendente.

### 2.2 Riscos de ponta a ponta

Foi criado um registro de riscos cobrindo aplicação/Runtime, IPC, Supervisor, armazenamento/recuperação, Manager/transmissão e plataforma/cadeia de fornecimento. Os riscos incluem encerramento forçado, travamento, falha de persistência, disco cheio, corrupção, duplicação, perda de sequência, IPC interrompido, Supervisor indisponível, Manager offline, confirmação perdida, backup inválido, incompatibilidade e comprometimento de credenciais.

Os riscos recebem IDs R-... separados dos códigos de falha que aparecerão nos dossiês. Probabilidade, impacto, detectabilidade e risco residual precisam de escala formal.

### 2.3 Catálogo de códigos de falha

Foi proposta uma primeira lista de códigos numéricos por famílias:
- 0001–0007: aplicação;
- 0101–0106: Runtime;
- 0201–0206: Supervisor;
- 0301–0306: comunicação local;
- 0401–0407: armazenamento;
- 0501–0507: Manager/transmissão;
- 0601–0605: recuperação/reconciliação;
- 0701–0705: autodiagnóstico e proteção.

Os códigos são provisórios e identificam tipos, não ocorrências individuais. Cada ocorrência e evento terá IDs próprios. Códigos não devem ser reutilizados para significados diferentes. A detecção de um sintoma não deve ser apresentada como causa confirmada.

### 2.4 Recuperação sem interferência

Reconciliação e recuperação devem ocorrer em segundo plano, com prioridade e cotas de recursos, operações interrompíveis e retomáveis, idempotência e sem bloquear a aplicação ou alterar seus arquivos. Sob pressão de CPU, memória, disco ou rede, tarefas secundárias devem ser adiadas. O objetivo é impacto operacional mínimo mensurável; não prometer impacto zero sem testes.

### 2.5 Estado de proteção nos dossiês

Dossiês de emergência e pacotes diários devem registrar estado de proteção, incluindo Runtime, Supervisor, IPC, persistência, fila, Manager, integridade, última verificação e histórico de transições.

Estados: NORMAL, DEGRADADO, CRÍTICO e DESCONHECIDO. Conexão não basta para declarar proteção saudável; persistência e integridade precisam ser verificadas. Ausência de evidência deve resultar em DESCONHECIDO.

## 3. Dossiês binários

Direção aceita: usar representação binária compacta para transmissão, sem confundir binário com criptografia.

Pipeline conceitual:
1. coleta permitida e sanitização;
2. estruturação de eventos e códigos;
3. serialização binária versionada;
4. compactação;
5. criptografia autenticada moderna;
6. manifesto, hashes e assinatura;
7. transmissão autorizada ao Manager;
8. validação antes de persistência e backup.

A analogia com máquina Enigma foi entendida como representação opaca e compacta. O projeto não criará cifra própria. Serialização, compactação, algoritmos e gestão de chaves dependem de benchmark e revisão de segurança.

Formatos a comparar: CBOR, MessagePack e Protocol Buffers. Zstandard é candidato para compactação. Nenhum foi escolhido definitivamente.

A direção híbrida C para interpretação foi aceita: códigos compactos, versão do catálogo e metadados essenciais acompanham o pacote; Manager mantém o dicionário completo protegido e versionado. Isso permite interpretação futura e evita repetir descrições longas em cada evento.

## 4. Tipos de pacote

- Pacote diário: histórico cronológico dos eventos permitidos.
- Dossiê de emergência: contexto técnico ampliado antes, durante e depois da falha, dentro da allowlist.
- Os fluxos são distintos, correlacionados e não substituem um ao outro.

## 5. Qualidade e ISO 9001

Diretriz aceita: qualidade e rastreabilidade devem abranger o ciclo de vida inteiro, não apenas a revisão final. Requisitos, riscos, decisões, implementação, testes, evidências, não conformidades e liberação devem estar vinculados.

O projeto buscará alinhamento aos requisitos aplicáveis da ABNT NBR ISO 9001, usando a edição vigente confirmada por fonte oficial e cópia controlada. A edição/ano e a aplicabilidade devem ser verificadas antes de declarações formais. Não se afirma certificação ou conformidade integral nesta etapa. A ISO 9001 não substitui padrões específicos de segurança de software.

## 6. Pendências

- definir se Supervisor será por aplicação ou compartilhado;
- escolher serialização, compactação e algoritmos criptográficos;
- definir manifesto, esquema e catálogo final;
- definir escalas de risco e critérios de aceitação;
- definir cotas, reserva de emergência e retenção;
- definir IPC, autenticação, autorização e gestão de chaves;
- confirmar edição e mapear requisitos da ABNT NBR ISO 9001;
- executar provas técnicas, testes de falha e benchmarks Windows x86/x64;
- comprovar limites de tamanho, consumo e compatibilidade.

## 7. Resultado

A documentação conceitual foi ampliada. Nenhum componente foi implementado e nenhuma garantia de ausência de falhas foi declarada. O próximo avanço deve ser a transformação dos requisitos em critérios verificáveis e provas técnicas comparáveis.

## 8. Arquivos desta atualização

- docs/SUPERVISOR.md
- docs/DOSSIER_FORMAT.md
- docs/RISK_REGISTER.md
- docs/QUALITY_MANAGEMENT.md
- docs/REPORT_2026-12-10_SUPERVISOR.md
