# Registro de decisões — Diagnostics

Este documento diferencia requisitos confirmados, direções preferidas e decisões ainda pendentes. Uma proposta não se torna decisão apenas por aparecer nesta lista.

## 1. Requisitos confirmados pelo responsável do produto

| Tema | Diretriz confirmada |
|---|---|
| Nome | Diagnostics |
| Repositório | Um único repositório/produto |
| Primeira entrega | Runtime |
| Etapa futura | Manager, no mesmo repositório |
| Objetivo | Diagnóstico e reconstrução do processo, não apenas mensagens de erro |
| Histórico | Pelo menos cinco eventos relevantes anteriores à falha, sem limitar o histórico total |
| Eventos posteriores | Registrar recuperação, cancelamento, limpeza e encerramento quando disponíveis |
| Privacidade | Não coletar dados pessoais, credenciais ou conteúdo de engenharia |
| Rede | Offline, sem telemetria e sem envio automático |
| Encaminhamento | Manual, por canal escolhido pelo responsável, como Slack ou pasta de servidor |
| Retenção inicial | 30 dias ou política configurada |
| Diagnóstico preventivo | Permitido se leve e sem coleta de dados pessoais |
| Falhas fatais | Prioridade máxima de preservação |
| Instrumentação | Seletiva; Runtime observa e não controla a aplicação |
| Windows mínimo | Windows 7 em diante |
| Arquiteturas | x86 e x64, ambas com acesso completo às funcionalidades |
| Meta de tamanho do Runtime | Até 5 MB |
| Teto do pacote Diagnostics | Até 10 MB para Runtime + Supervisor + dependências próprias |
| Medição por consumidor | Registrar separadamente o acréscimo real no executável/pacote de cada aplicação integrada |

### 1.1 Interpretação dos limites de tamanho

Os limites são critérios de engenharia a validar por builds e benchmarks, não uma garantia antecipada:

- **Runtime incorporado:** meta de até 5 MB.
- **Pacote completo do Diagnostics:** teto de 10 MB, considerando Runtime, Supervisor e dependências próprias necessárias à distribuição.
- **Acréscimo no consumidor:** medido separadamente antes/depois da integração em cada aplicação (por exemplo, CIO e GED). Não deve ser somado novamente ao pacote do Diagnostics nem mascarado por dependências que a aplicação já distribui.
- Os relatórios de medição devem declarar plataforma, arquitetura, configuração de build, compressão/empacotamento e o que foi incluído no cálculo.
- Caso um protótipo ultrapasse os limites, registrar a diferença e investigar otimizações; não declarar conformidade sem medição reproduzível.

## 2. Direções preferidas, ainda sujeitas à validação

### Arquitetura híbrida

Core incorporado + Supervisor independente foi considerado o melhor equilíbrio preliminar para preservar eventos após encerramento inesperado do aplicativo. Ainda falta decidir se o Supervisor será obrigatório ou opcional.

### Persistência

JSONL por sessão é a hipótese inicial para Runtime; SQLite pode ser avaliado para Manager. Não aprovado.

### Linguagens

Python para Core e Rust para Supervisor são possibilidades. C#/.NET Native AOT também foi levantado. Nenhuma combinação está aprovada.

### IPC

Named Pipes é a primeira opção a investigar. TCP localhost, arquivos de sinalização e memória compartilhada são alternativas com trade-offs.

## 3. Decisões pendentes que bloqueiam a implementação definitiva

| ID | Questão | Opções / impacto |
|---|---|---|
| D-004 | Supervisor | Obrigatório ou opcional; impacto direto na detecção de falhas fatais e no consumo |
| D-005 | Linguagens | Python, Rust, C#/.NET AOT ou combinação; requer protótipos comparáveis |
| D-006 | Persistência Runtime | JSONL, SQLite ou outra; avaliar integridade, recuperação e desempenho |
| D-007 | IPC | Named Pipes, TCP localhost, arquivos ou memória compartilhada |
| D-008 | Criptografia em repouso | DPAPI do Windows ou criptografia independente com gestão de chaves |
| D-009 | Notificação humana | Definir canal e comportamento futuro; Runtime inicial não terá GUI |
| D-010 | Compatibilidade do identificador | Definir ciclo de vida, reinstalação, cópia de perfil e rotação do ID anônimo |

## 4. Processo de decisão

Para cada questão pendente:
1. apresentar alternativas;
2. comparar vantagens, desvantagens, impacto, compatibilidade e custo;
3. executar protótipo ou benchmark quando necessário;
4. registrar decisão e justificativa;
5. só então implementar a parte dependente.

Não alterar este registro para “aprovado” sem decisão explícita do responsável.

## 5. Histórico

- **2026-12-10:** aprovados Windows 7 ou posterior, x86 + x64 com funcionalidades completas, meta de até 5 MB para Runtime, teto de 10 MB para o pacote completo e medição separada do acréscimo em cada aplicação consumidora.


## 8. Atualização arquitetural — 2026-12-10

### 8.1 Nomenclatura definitiva dos componentes

Fica esclarecido que **Diagnostics Server e Diagnostics Manager são o mesmo componente**. Server é a função central do Manager, não um quarto componente.

- Runtime: componente local incorporado/distribuído com a aplicação.
- Supervisor: processo independente para recepção, persistência redundante e detecção de encerramento inesperado.
- Manager (Server): componente central futuro, administrado pelo responsável do produto, para receber, armazenar, organizar, correlacionar e analisar os diagnósticos.

### 8.2 Supervisor híbrido

Diretriz arquitetural aceita conceitualmente: combinar a proteção padrão da alternativa A com a otimização adaptativa da alternativa C. No modo completo, o Supervisor inicia junto com a aplicação e mantém recepção/preservação essenciais ativas. Quando ocioso, reduz trabalho secundário para economizar recursos. Se não iniciar ou falhar, a proteção degradada deve ser identificada; o Runtime continua persistindo localmente e a falha do Diagnostics não deve derrubar a aplicação monitorada.

A implementação, o IPC, os custos e a compatibilidade ainda exigem provas técnicas.

### 8.3 Autoproteção e persistência redundante

Diretriz: o Runtime persiste eventos localmente e os encaminha continuamente ao Supervisor, que mantém cópia independente. Eventos críticos recebem prioridade. A confirmação de recebimento deve ocorrer somente após persistência, conforme mecanismo a validar. Identificadores únicos, sequência e checksums/hashes devem ajudar a detectar lacunas, duplicações, truncamento e corrupção. Deve haver reconciliação e recuperação após reinício, filas limitadas e política explícita de falta de espaço.

Redundância entre processos não equivale a redundância física de disco e não protege contra toda falha de energia ou sistema.

### 8.4 Fluxo diário e mensal de dados

Direção proposta:
1. Runtime registra localmente durante a execução.
2. Ocorrências graves/fatais são priorizadas para envio ao Manager quando configurado e disponível.
3. Supervisor recebe e persiste independentemente.
4. Segmentos fechados diariamente são validados e compactados em pacotes ZIP (formato ainda sujeito a benchmark).
5. Pacotes diários são enviados periodicamente; a ideia inicial é um lote mensal.
6. Manager valida e persiste antes de emitir confirmação verificável.
7. Arquivos locais temporários correspondentes só podem ser excluídos após essa confirmação.
8. Falhas de transmissão mantêm os dados em fila; reenvios devem ser idempotentes.

Runtime e Supervisor não dependem da disponibilidade do Manager. Enquanto o Manager não existir ou estiver inacessível, as pendências permanecem localmente.

A comunicação será restrita ao Manager configurado, sem telemetria a terceiros. Protocolo, autenticação, criptografia em trânsito, política de envio automático/autorização, confirmação durável e retenção ainda precisam ser decididos.

### 8.5 Orçamento de tamanho

O teto de 10 MB continua aplicável ao pacote executável Diagnostics (Runtime + Supervisor + dependências próprias). Logs, ZIPs e dados de execução são armazenamento variável e ficam fora desse orçamento. Nenhuma camada essencial de segurança ou preservação deve ser removida apenas para atingir o limite.


**Precedência:** as seções 8.1–8.5 deste registro atualizam e substituem formulações anteriores conflitantes, inclusive o status anterior de D-004 e a regra de encaminhamento exclusivamente manual. A transmissão ao Manager é uma direção de produto aceita; seus mecanismos e autorização continuam pendentes.


## 8.6 Exclusão local condicionada a backup central confirmado — decisão aprovada

**Decisão:** nenhum dossiê de emergência, pacote ZIP ou segmento local correspondente pode ser excluído somente por ter sido transmitido, recebido ou importado. A exclusão exige uma autorização explícita, verificável e individual do Diagnostics Manager, confirmando que o conteúdo foi validado, armazenado de forma durável e incluído em backup concluído e verificável.

A confirmação do Manager deve estar vinculada, no mínimo, a:
- ID único do dossiê/pacote;
- hash do conteúdo e versão do esquema;
- resultado da validação de integridade;
- confirmação de persistência central;
- identificador e estado do backup;
- confirmação de que o backup é verificável/recuperável;
- data/hora e identidade autenticável do Manager.

**Comportamento obrigatório:**
- sem confirmação, manter a cópia local;
- Manager offline ou inexistente: manter pendente;
- falha, interrupção ou resposta perdida: manter pendente e permitir reenvio idempotente;
- backup incompleto, inválido ou não verificável: não autorizar exclusão;
- confirmação ausente, inválida ou referente a outro ID/hash: não autorizar exclusão;
- excluir somente a cópia exata coberta pela confirmação;
- registrar o resultado da exclusão e reconciliar falhas de limpeza após reinício.

A confirmação deve significar mais do que uma resposta HTTP positiva ou recebimento em memória. A política de backup central (quantidade de cópias, destinos, periodicidade, retenção e testes de restauração) ainda será definida, mas a existência de backup concluído e verificável é condição obrigatória para a luz verde.

Após exclusão do conteúdo local, pode permanecer um recibo mínimo de entrega/exclusão, sem o conteúdo diagnóstico, contendo IDs, hashes, identificador do backup e resultado, para evitar reenvio desnecessário e permitir auditoria.

**Precedência:** esta decisão substitui qualquer formulação anterior que permita excluir arquivos locais após simples confirmação de recebimento, validação ou armazenamento sem confirmação explícita de backup concluído e verificável.


---

## 5. Complemento de decisões — Supervisor, dossiês e qualidade (10/12/2026)

### 5.1 Diretrizes aceitas conceitualmente

- Supervisor como processo independente iniciado junto com a aplicação, sem serviço permanente do Windows na primeira versão.
- Falha do Supervisor isolada: não derrubar nem bloquear a aplicação; Runtime mantém persistência própria.
- Recuperação/reconciliação silenciosas, em segundo plano, limitadas por recursos e retomáveis.
- Estado de proteção baseado em evidências, com NORMAL, DEGRADADO, CRÍTICO e DESCONHECIDO, incluído nos dossiês.
- Dossiês em representação binária compacta como direção; binário não equivale a criptografia.
- Modelo híbrido de interpretação: códigos compactos, versão do catálogo e metadados essenciais no pacote; catálogo completo protegido e versionado no Manager.
- Catálogo inicial de códigos numéricos de falhas proposto, com códigos permanentes e IDs individuais separados para eventos/ocorrências.
- Riscos de ponta a ponta registrados em catálogo próprio.
- Qualidade e rastreabilidade cobrindo todo o ciclo de vida, buscando alinhamento aos requisitos aplicáveis da ABNT NBR ISO 9001.

### 5.2 Regras que não podem ser enfraquecidas

- Falha do Diagnostics não deve se propagar automaticamente à aplicação.
- Nenhum estado pode ser declarado NORMAL sem evidência suficiente.
- Nenhum evento sensível pode ser incluído fora da allowlist e sanitização.
- Recuperação e transmissão não podem consumir recursos sem limites.
- Nenhuma cópia local protegida pode ser excluída sem autorização verificável do Manager após persistência e backup central íntegro/recuperável.
- Não prometer ausência absoluta de falhas ou impacto zero.

### 5.3 Decisões ainda pendentes

- Supervisor por aplicação ou compartilhado.
- Formato de serialização binária e compactação.
- Algoritmos criptográficos, assinatura, gestão e rotação de chaves.
- Esquema e manifesto versionados.
- Semântica final e severidade dos códigos de falha.
- Cotas, reserva de emergência e retenção.
- Escalas de probabilidade/impacto e aceitação de risco.
- Edição vigente e mapeamento formal da ABNT NBR ISO 9001.

Consulte SUPERVISOR.md, DOSSIER_FORMAT.md, RISK_REGISTER.md e QUALITY_MANAGEMENT.md. Este complemento prevalece sobre itens anteriores incompatíveis.


## 6. Decisões — Runtime residente e interação (10/12/2026)

### 6.1 Decisões aprovadas

- O Diagnostics é um sistema técnico de gerenciamento de logs, rastreabilidade, diagnóstico e preservação de falhas, administrado pelo responsável técnico. Não é uma ferramenta de trabalho dos engenheiros.
- Runtime será uma biblioteca/SDK incorporável às aplicações, não um programa de interface própria.
- A direção de integração aprovada é ABI C; C/C++ é a direção inicial para a prova de conceito.
- Runtime e Supervisor são invisíveis ao usuário final. Não oferecem GUI, painel, menu, configurações ou comandos para que funcionários os controlem ou com os quais interajam.
- A aplicação hospedeira mantém a responsabilidade por suas mensagens e interface.
- Erros comuns seguem a experiência normal da aplicação; eventual pergunta para notificar/registrar é apresentada pela aplicação hospedeira, não por uma janela do Diagnostics.
- Ocorrências FATAL são preservadas e notificadas tecnicamente de forma automática, sem depender de intervenção do usuário final.
- Diagnostics observa e registra; não controla, corrige ou administra a aplicação hospedeira.

### 6.2 Metáfora do produto

A frase “um parasita que fica nas aplicações, sem afetá-las e sem cuidar delas” é aceita como metáfora informal para explicar o papel residente e passivo. Em documentação técnica, usar “componente residente de observabilidade passiva”, evitando sugerir coleta invasiva ou consumo sem limites.

### 6.3 Orçamento de tamanho a reconciliar

A meta comunicada para o Runtime SDK/biblioteca é até 10 MB. Há decisões anteriores de meta de 5 MB para Runtime e teto de 10 MB para o pacote completo Runtime + Supervisor + dependências. Os valores precisam ser reconciliados em provas técnicas, medindo separadamente SDK, incremento por consumidor, Supervisor e pacote total. Não declarar simultaneamente todos os limites como cumpridos sem medição.

### 6.4 Pendências preservadas

Continuam em aberto: compilador/toolchain, padrão C/C++, detalhes da ABI, bibliotecas, dependências, IPC, persistência, API definitiva, estrutura física de pastas e processo de build. A próxima etapa é uma comparação técnica antes de implementar.

**Precedência:** esta seção atualiza descrições anteriores que atribuíam GUI, controles ou interação direta ao usuário final, e substitui a interpretação de que a notificação fatal dependeria de ação do usuário.

## Atualização — linguagem C/C++ e tamanho do Runtime (10/12/2026)

Esta atualização prevalece sobre registros anteriores incompatíveis nas seções de linguagens e tamanho.

### Decisões aprovadas
- [x] Utilizar **C e C++** na implementação do Diagnostics Runtime.
- [x] Manter a **ABI C** como interface pública de integração.
- [x] Versionar a ABI e manter a implementação interna independente da versão da aplicação hospedeira, quando houver compatibilidade.
- [x] Trabalhar com meta atual de até **10 MB para a biblioteca Runtime**, sujeita a medição.

### Ainda não decidido
- Linguagem predominante ou divisão de módulos entre C e C++.
- Padrões C/C++ e convenção de chamada.
- Compilador/toolchain oficial.
- MSVCRT ou UCRT e requisitos de runtime.
- Bibliotecas, linking e distribuição.
- Orçamento definitivo do pacote completo.

### Critério de tamanho
Medir separadamente: (1) biblioteca Runtime; (2) incremento real em cada aplicação; (3) Supervisor; (4) pacote completo distribuído. Metas anteriores de 5 MB para Runtime e 10 MB para pacote completo precisam ser reconciliadas com a meta atual de até 10 MB para a biblioteca. Não declarar cumprimento antes de builds reproduzíveis. Não remover funções essenciais de segurança, privacidade ou preservação para reduzir tamanho.

### Toolchains candidatas
MinGW-w64/GCC, MSVC e Clang/LLVM foram comparados, mas nenhuma escolha foi aprovada. A combinação GCC principal + MSVC para validação + Clang complementar é apenas hipótese até benchmark e teste de compatibilidade real.

### Testes obrigatórios
- Builds equivalentes x86 e x64.
- Windows 7, 10 e 11, incluindo avaliação de CRT e APIs.
- Tamanho, dependências, memória, CPU, latência e inicialização.
- ABI consumida por aplicações de linguagens diferentes.
- Falha do Runtime, Supervisor, IPC, armazenamento e pressão de recursos.
- Evidência de que falha do Diagnostics não bloqueia nem encerra automaticamente a aplicação hospedeira.


## Atualização — proposta ABI C v0.1 (branch experimental)

Foi criada uma proposta de contrato e um cabeçalho público em branch isolada. O escopo proposto inclui consulta de versão, inicialização, emissão de evento, flush limitado, consulta de estado e encerramento. A proposta adota handles opacos, estruturas versionáveis por struct_size, tipos fixos, UTF-8 com tamanho explícito, fila limitada e distinção entre aceitação e persistência.

**Status:** proposta em revisão, não decisão congelada. A ABI C como direção pública permanece aprovada; os nomes, assinaturas, códigos e semânticas específicas da v0.1 dependem de revisão técnica e testes. Não tratar o cabeçalho como API estável até a aprovação formal.

A CI adicionada verifica a compilação do header como C/C++ em GCC/Linux e MSVC/Windows x64. Isso não valida o Runtime, x86, Windows 7, persistência ou comportamento concorrente.


## Atualização — semântica de shutdown e journal (propostas v0.1)

Para evitar invalidar o handle enquanto ainda existem eventos não confirmados, a proposta define que diag_shutdown retorna DIAG_E_TIMEOUT mantendo o handle válido em STOPPING, permitindo consulta e nova tentativa; somente DIAG_OK invalida o handle. diag_flush captura um watermark no início da chamada.

O backend de persistência permanece sem decisão final. Binário append-only é candidato recomendado para protótipo; SQLite e JSONL permanecem comparadores. A decisão depende de testes de implementação e medições reproduzíveis. Ver docs/LOCAL_JOURNAL.md.

A CI de cabeçalho passou em Linux/GCC x64 e Windows/MSVC x64 e x86. Isso não comprova DLL funcional, Windows 7 ou durabilidade.
