# Arquitetura do Diagnostics

**Status:** arquitetura conceitual em avaliação; não representa implementação aprovada.

## 1. Princípio

O Diagnostics observa e registra. Não decide o fluxo de negócio, não corrige operações e não assume o controle da aplicação monitorada.

## 2. Componentes conceituais

### 2.1 Core / Runtime incorporado

Responsável por API, IDs, validação, allowlist, sanitização, correlação, fila limitada, classificação de eventos e integração com o armazenamento. Deve ser pequeno e retornar rapidamente às chamadas da aplicação.

### 2.2 Gravador

Executa persistência fora do caminho crítico da aplicação, consumindo uma fila limitada. Deve tratar falhas de disco, rotação, arquivo incompleto e pressão de fila sem travar indefinidamente o executável.

### 2.3 Supervisor independente — em avaliação

Processo auxiliar sem GUI e sem lógica de negócio. Recebe eventos do Core por IPC local, mantém a capacidade de preservar eventos já recebidos se o executável encerrar e observa encerramento inesperado.

O Supervisor não garante sobrevivência a perda de energia, falha do sistema operacional ou encerramento de todos os processos. Sua própria falha também precisa ser considerada; nenhum componente pode garantir a captura da própria morte.

### 2.4 Contrato de relatório

Formato versionado e independente da linguagem. Deve permitir ao Manager futuro ler relatórios produzidos por diferentes versões do Runtime. Campos devem ser tipados, identificados e documentados; dados livres precisam passar por allowlist e sanitização.

## 3. Alternativas arquiteturais

| Modelo | Vantagens | Desvantagens |
|---|---|---|
| Biblioteca no mesmo processo | Menor consumo, distribuição simples, integração direta | Morre com a aplicação; não observa a própria falha fatal depois do encerramento |
| Processo auxiliar | Isolamento e capacidade de preservar dados já recebidos após falha do app | Consumo adicional, IPC, instalação, supervisão e testes mais complexos |
| Híbrido: Core + Supervisor | Caminho normal leve e preservação externa para eventos recebidos | Dois componentes, protocolo IPC, mais cenários de falha e distribuição |

A alternativa híbrida parece a mais alinhada ao requisito de falhas fatais, mas precisa ser medida. A obrigatoriedade do Supervisor ainda não foi aprovada.

## 4. Comunicação entre processos

Named Pipes do Windows é a opção inicial a investigar para IPC local.

- **Named Pipes:** integração local, sem abrir porta de rede; requer protocolo, permissões e tratamento de desconexão.
- **TCP localhost:** conhecido e portátil, mas adiciona superfície de rede e configuração de portas.
- **Arquivos de sinalização:** simples, porém com detecção menos imediata e concorrência/limpeza mais delicadas.
- **Memória compartilhada:** potencialmente eficiente, mas aumenta a complexidade de sincronização e recuperação.

Não deve haver conexão externa. A decisão depende de benchmark, compatibilidade com o Windows mínimo e modelo de permissões.

## 5. Persistência

Opções em avaliação:
- JSONL por sessão: simples, append incremental, inspecionável; exige cuidado com corrupção parcial, tamanho e concorrência.
- SQLite: transações e consultas estruturadas; adiciona dependência e pode ser mais complexo para recuperação de emergência.

Hipótese inicial: JSONL no Runtime e possível SQLite no Manager. Não aprovado.

## 6. Linguagens e empacotamento

Alternativas levantadas:
- Python para Core: integração fácil com aplicações Python e testes; maior footprint e dependência do runtime.
- Rust para Supervisor: binário nativo e controle de recursos; toolchain e compatibilidade Windows precisam ser validadas.
- C#/.NET Native AOT: alternativa nativa; requer avaliar tamanho, toolchain, compatibilidade e limitações AOT.

Não foi escolhida uma combinação definitiva. Deve-se medir o incremento no pacote real, sem empacotar uma segunda cópia do Python quando o aplicativo hospedeiro já o inclui.

## 7. Fluxo de evento

1. Aplicação chama a API do Runtime.
2. Core valida esquema e allowlist.
3. Sanitização remove ou transforma campos não permitidos.
4. IDs e relações de contexto são associados.
5. Evento entra na fila limitada.
6. Gravador persiste localmente.
7. Se habilitado, Supervisor recebe os eventos necessários por IPC.
8. No encerramento normal, Runtime solicita flush e fecha a sessão.
9. Em falha fatal, tenta preservar o registro mínimo e sinalizar o Supervisor.

A falha do gravador, do IPC ou do Supervisor não pode causar bloqueio infinito nem derrubar a aplicação monitorada.

## 8. Degradação e isolamento

- timeout curto e limites de fila;
- nenhuma espera indefinida na thread principal;
- política de descarte explícita para eventos não críticos;
- prioridade máxima para registro mínimo fatal;
- falhas internas do Diagnostics não devem propagar exceções não tratadas à aplicação;
- diagnóstico preventivo de hardware somente se for leve, local e não identificar pessoas ou máquinas;
- sem coleta indiscriminada de métricas ou dados pessoais.

## 9. Segurança

Aplicar menor privilégio, ACLs adequadas no armazenamento e IPC, sanitização, proteção contra injeção de conteúdo em logs, limites de tamanho e validação de esquema. Criptografia em repouso e gestão de chaves permanecem pendentes.


---

## Atualização de precedência — Supervisor, dossiês e qualidade (10/12/2026)

Esta seção prevalece sobre formulações anteriores deste documento que tratem o Supervisor como ainda não decidido ou que indiquem que sua obrigatoriedade permanece em aberto.

- O Supervisor é um processo independente iniciado junto com a aplicação monitorada na primeira versão, sem exigir serviço permanente do Windows.
- A falha do Supervisor não pode bloquear nem encerrar a aplicação. O Runtime mantém persistência local independente.
- A comunicação deve ser não bloqueante no caminho principal, com timeout, filas limitadas e reconexão controlada.
- Recuperação e reconciliação ocorrem em segundo plano, com limites de CPU, memória, disco e rede, podendo ser adiadas e retomadas.
- O estado de proteção deve refletir evidências de atividade, comunicação, persistência e integridade.
- A decisão entre Supervisor por aplicação e Supervisor compartilhado permanece pendente.
- O formato binário de dossiê, o catálogo de códigos e o modelo híbrido de interpretação estão descritos em DOSSIER_FORMAT.md; algoritmos e formatos finais não foram escolhidos.
- Riscos de ponta a ponta estão catalogados em RISK_REGISTER.md.
- Gestão da qualidade e alinhamento à ABNT NBR ISO 9001 estão descritos em QUALITY_MANAGEMENT.md; não há declaração de certificação ou conformidade integral.

A nova documentação específica prevalece em caso de divergência com trechos conceituais anteriores.


## Atualização arquitetural — Runtime residente e modelo de interação (10/12/2026)

Esta atualização registra decisões do responsável do produto e prevalece sobre descrições anteriores incompatíveis.

### Natureza do Diagnostics

O Diagnostics é um sistema técnico de gerenciamento de logs, rastreabilidade, diagnóstico e preservação de falhas, administrado pelo responsável técnico do produto. Não é uma ferramenta de trabalho dos engenheiros nem um painel de produtividade.

Metáfora interna: “um parasita que fica nas aplicações, sem afetá-las e sem cuidar delas”. Interpretação técnica: componente residente de observabilidade passiva. Ele observa eventos autorizados, registra evidências e preserva diagnósticos; não controla, corrige, gerencia ou toma decisões de negócio pela aplicação.

### Separação de responsabilidades

- **Aplicação hospedeira:** continua responsável pela interface, mensagens e fluxo de trabalho do usuário.
- **Runtime:** biblioteca incorporada à aplicação; captura e registra eventos permitidos, aplica privacidade e mantém persistência local.
- **Supervisor:** processo independente e invisível ao usuário; recebe e preserva cópias, verifica integridade e apoia recuperação.
- **Manager:** ambiente administrativo futuro do responsável técnico para consultar, correlacionar e investigar os registros.

Runtime e Supervisor não oferecem interface administrativa, painel, menu, configurações ou comandos para o usuário final. O usuário final não pode iniciar, parar, configurar, controlar ou interagir diretamente com eles.

### Política de apresentação e notificação

- Em erros comuns, a aplicação hospedeira apresenta sua mensagem normal. Se houver uma pergunta sobre notificar/registrar o erro, essa interação pertence à aplicação hospedeira; o Runtime não abre uma interface própria.
- Em ocorrência classificada como FATAL, a preservação e a notificação técnica são automáticas e obrigatórias, sem depender de consentimento/intervenção do usuário final.
- O evento fatal é encaminhado ao Supervisor e, quando Manager estiver configurado e disponível conforme a política de transmissão aprovada, priorizado para envio.
- A notificação técnica automática não autoriza coletar conteúdo proibido: allowlist, sanitização e privacidade continuam obrigatórias.
- Se a aplicação hospedeira optar por exibir uma mensagem ao usuário, ela continua sendo responsável por essa interface. O Diagnostics não interrompe o trabalho para pedir decisões administrativas.

### Runtime como biblioteca incorporável

A direção de distribuição aprovada é um SDK/biblioteca incorporável, carregado dentro do processo da aplicação, com interface ABI C. C/C++ é a direção tecnológica escolhida para orientar a prova de conceito; compilador, padrão da linguagem, toolchain, dependências e detalhes de implementação continuam pendentes.

A biblioteca deve ser reutilizável por aplicações de linguagens diferentes, desde que possam consumir a ABI C e respeitem o contrato documentado. O Runtime não será um programa com GUI que o funcionário precise abrir.

### Isolamento e não interferência

- O Runtime observa e registra; não corrige nem controla a aplicação.
- Não altera arquivos de projeto, documentos ou dados de engenharia.
- Não injeta interface, não captura teclas/cliques/tela e não monitora atividade fora da instrumentação autorizada.
- Chamadas da API devem retornar rapidamente; nenhuma espera indefinida no caminho principal.
- Persistência, compactação, reconciliação e transmissão devem ocorrer fora da thread principal e sob limites.
- Falhas do Diagnostics devem ser isoladas para não derrubar ou bloquear automaticamente a aplicação.
- “Sem afetar” é objetivo de projeto, não promessa matemática: impacto, estabilidade e compatibilidade serão medidos em testes e benchmarks.

### Tamanho e distribuição — esclarecimento necessário

O requisito confirmado pelo responsável é que a biblioteca Runtime possa ser incorporada/distribuída com as aplicações e tenha tamanho máximo desejado de 10 MB, sem comprometer o funcionamento da aplicação.

Há uma meta anterior de 5 MB para o Runtime e um teto anterior de 10 MB para o pacote completo Runtime + Supervisor + dependências próprias. Esses orçamentos não podem ser considerados simultaneamente comprovados: uma biblioteca de até 10 MB somada ao Supervisor pode ultrapassar o teto do pacote completo. A próxima etapa deverá reconciliar formalmente:
1. tamanho do artefato Runtime/SDK;
2. acréscimo real no executável/pacote de cada aplicação;
3. tamanho do Supervisor;
4. tamanho total distribuído do Diagnostics.

Nenhuma funcionalidade essencial de segurança, privacidade ou preservação será removida apenas para atingir um número. Medições reproduzíveis decidirão a viabilidade.

### Estado

A direção de arquitetura e o modelo de interação estão aprovados conceitualmente. Ainda não há implementação. Linguagens em nível de compilador, bibliotecas de terceiros, mecanismo IPC, formato de persistência, estrutura de diretórios e layout físico do repositório continuam pendentes de comparação técnica.
