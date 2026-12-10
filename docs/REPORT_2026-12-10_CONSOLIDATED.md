# Relatório consolidado — Diagnostics: objetivo, arquitetura, linguagem e critérios de integração

**Data:** 10/12/2026  
**Estado:** consolidação das decisões conceituais e requisitos discutidos; implementação e validação técnica ainda não iniciadas.

## 1. Resumo executivo

O **Diagnostics** é um sistema independente de gerenciamento técnico de logs, rastreabilidade, diagnóstico e preservação de falhas. Seu propósito é permitir que o responsável técnico reconstrua o que ocorreu dentro das aplicações monitoradas: tarefas, operações, dependências, eventos, falhas, consequências, recuperação e limitações de proteção.

A ideia informal do produto é: **“ele é um parasita que fica nas aplicações, sem afetá-las e sem cuidar delas”**. Em documentação técnica, isso significa um **componente residente de observabilidade passiva**: observa somente eventos autorizados, registra evidências e preserva diagnósticos, sem controlar, corrigir, administrar ou decidir o fluxo de negócio das aplicações.

O Diagnostics não é um sistema de produtividade, não substitui as aplicações e não é uma ferramenta com a qual os funcionários precisam interagir. É uma ferramenta de suporte e gestão técnica para o responsável pelo sistema.

## 2. Problemas que o projeto pretende solucionar

1. **Falta de rastreabilidade técnica:** mensagens de erro isoladas não permitem reconstruir a sequência que levou a uma falha.
2. **Perda de evidências:** encerramentos inesperados podem eliminar informações que estavam somente na memória do processo.
3. **Diagnóstico incompleto:** ausência de contexto sobre tarefa, operação, dependências, eventos anteriores e posteriores.
4. **Dificuldade de distinguir sintoma e causa:** necessidade de preservar evidências sem declarar uma causa que ainda não foi comprovada.
5. **Falta de visão sobre a proteção:** não basta saber que Runtime ou Supervisor está conectado; é necessário conhecer persistência, integridade, filas e estado efetivo de proteção.
6. **Dependência de ferramentas externas ou de intervenção manual:** a coleta local deve funcionar offline e sem telemetria a terceiros.
7. **Risco de interferência nas aplicações:** uma ferramenta de diagnóstico não pode bloquear, controlar, corrigir ou derrubar o software que observa.
8. **Fragmentação entre aplicações:** uma interface ABI C estável deve permitir que aplicações escritas em linguagens diferentes utilizem o mesmo Runtime.
9. **Custo de integração e distribuição:** a biblioteca deve ser pequena, previsível e compatível com computadores antigos e arquiteturas x86/x64.

## 3. Objetivos e benefícios pretendidos

### Para o responsável técnico

- Reunir registros técnicos de diferentes aplicações em um sistema coerente.
- Reconstruir sequências de eventos e ocorrências, inclusive falhas fatais.
- Identificar recorrências, dependências, lacunas, corrupção e degradação da proteção.
- Comparar versões e comportamento ao longo do tempo.
- Ter evidências para investigar, priorizar e documentar problemas.
- Reduzir o tempo gasto procurando manualmente logs dispersos e tentando reproduzir falhas.
- Manter histórico técnico mesmo quando o Manager central ainda não estiver disponível, por meio da persistência local.

### Para a EGT e suas aplicações

- Criar uma base comum de diagnóstico para aplicações diferentes, sem exigir que todas sejam reescritas na mesma linguagem.
- Melhorar a capacidade de identificar e investigar falhas em ferramentas como CIO, GED e outras aplicações que venham a ser integradas.
- Reduzir a perda de contexto e evidências em encerramentos inesperados.
- Facilitar manutenção e suporte técnico, com potencial redução de interrupções e retrabalho.
- Permitir evolução independente do Diagnostics, desde que a ABI permaneça compatível.
- Preservar o fluxo de trabalho dos funcionários: Runtime e Supervisor não oferecem interface, menus ou controles ao usuário final.

**Limite da promessa:** esses são benefícios pretendidos, não resultados já comprovados. O Diagnostics não garante ausência de falhas, captura de todos os eventos, redução quantificada de custos ou impacto zero. Os ganhos precisam ser demonstrados em piloto, testes, métricas e comparação antes/depois.

## 4. Arquitetura e componentes

### 4.1 Diagnostics Runtime

- Biblioteca/SDK incorporável, executada dentro do processo da aplicação hospedeira.
- ABI C pública, para integração com aplicações de diferentes linguagens.
- Captura apenas eventos explicitamente instrumentados e permitidos.
- Classifica, correlaciona, sanitiza e persiste eventos localmente.
- Encaminha cópias ao Supervisor por IPC local, sem espera indefinida.
- Não é um processo autônomo, não possui GUI e não administra a aplicação.

### 4.2 Diagnostics Supervisor

- Processo independente, iniciado junto com a aplicação monitorada na primeira versão.
- Recebe eventos por IPC, valida e mantém cópia persistida independente.
- Confirma persistência somente após gravação durável conforme mecanismo a validar.
- Detecta encerramento inesperado, reconcilia cópias e apoia recuperação em segundo plano.
- Reduz trabalho secundário quando ocioso, mas não desliga recepção e preservação essenciais no modo completo.
- Sua falha não deve bloquear ou encerrar a aplicação; Runtime continua persistindo localmente.

### 4.3 Diagnostics Manager (Server)

- Componente central futuro, administrado pelo responsável técnico.
- Manager e Server são o mesmo componente; Server descreve sua função central, não um quarto componente.
- Recebe, valida, armazena, organiza, correlaciona e permite analisar diagnósticos.
- Só autoriza exclusão local após comprovar recepção integral, validação, persistência durável e backup central íntegro e recuperável.

## 5. Regras de interação e privacidade

- Runtime e Supervisor são invisíveis ao usuário final e não possuem GUI, menu ou configuração para funcionários.
- A aplicação hospedeira continua responsável por suas mensagens e interface.
- Erros comuns seguem a experiência normal da aplicação; eventual pergunta ao usuário pertence à própria aplicação.
- Ocorrências FATAL são preservadas e notificadas tecnicamente de forma automática, sem depender de intervenção do usuário.
- A automação fatal não amplia a coleta permitida.
- Não coletar dados pessoais, credenciais, conteúdo de engenharia, documentos, screenshots, teclas, cliques ou atividade indiscriminada.
- Aplicar allowlist, sanitização, instrumentação seletiva e limites de tamanho.
- Sem telemetria para terceiros; coleta local offline-capable.
- Transmissão futura somente ao Manager configurado e autorizado.

## 6. Linguagens e interface

**Decisão conceitual aprovada nesta discussão: C e C++.**

- A interface pública de integração permanece **ABI C**.
- C e C++ serão utilizados na implementação do Runtime.
- A distribuição de responsabilidades entre módulos C e C++ ainda será definida por critérios técnicos e prova de conceito.
- A aplicação hospedeira não deverá precisar ser escrita em C ou C++.
- A ABI deverá usar tipos simples e tamanhos explícitos, possuir versionamento e regras claras de propriedade/liberação de memória.
- Exceções C++ nunca poderão atravessar a ABI C.
- A versão interna do Runtime deverá ser independente da versão da aplicação; atualizações compatíveis não devem exigir mudanças na aplicação hospedeira.
- A ABI deve ser versionada e incompatibilidades precisam ser detectadas, nunca carregadas silenciosamente.

## 7. Compiladores e toolchains em avaliação

Alternativas discutidas:

| Toolchain | Pontos fortes | Cuidados |
|---|---|---|
| MinGW-w64/GCC | Geração nativa Windows, flexibilidade de linking e controle do runtime | Escolha de CRT, threads, exceções e distribuição |
| MSVC | Integração com Windows, depuração e ferramentas maduras | Escolha de toolset compatível com Windows 7 e dependência do Visual C++ Runtime |
| Clang/LLVM | Análise, diagnóstico e otimização; validação adicional de portabilidade | Depende da combinação com linker, headers e runtime |

**Ainda não há compilador oficial escolhido.** Foi proposta como hipótese de trabalho a combinação MinGW-w64/GCC como toolchain principal, MSVC para validação cruzada e Clang como ferramenta complementar. Essa proposta precisa ser comparada por builds equivalentes antes de ser aprovada.

O runtime C (MSVCRT ou UCRT), toolset e APIs mínimas também permanecem pendentes. Compatibilidade com Windows 7 não será presumida: deve ser testada em ambiente real, incluindo instalação limpa e atualização necessária quando aplicável.

## 8. Tamanho, integração e orçamento

O tamanho é requisito central porque o Runtime será incorporado ou distribuído junto às aplicações e precisa ser discreto em computadores antigos.

**Diretriz atual:** trabalhar para que a biblioteca Runtime tenha até **10 MB**, sem retirar funções essenciais de segurança, privacidade, persistência ou preservação.

As métricas precisam ser separadas:

1. Tamanho da DLL/biblioteca Runtime distribuída.
2. Acréscimo real no executável ou pacote de cada aplicação consumidora.
3. Tamanho do Supervisor.
4. Tamanho do pacote completo distribuído do Diagnostics, incluindo dependências próprias.
5. Dados operacionais (logs, dossiês e ZIPs), que possuem política de armazenamento própria e não devem ser confundidos com o tamanho do software.

Há metas anteriores registradas de 5 MB para Runtime e 10 MB para o pacote completo. Elas entram em reconciliação com a diretriz mais recente de até 10 MB para a biblioteca Runtime. Não se deve afirmar que os limites são simultaneamente atingíveis antes de medições.

### Estratégias de otimização a avaliar

- otimização para tamanho (por exemplo, `-Os` ou opções equivalentes);
- remoção de símbolos de depuração dos artefatos de distribuição, mantendo símbolos separados para suporte;
- eliminação de código e seções não utilizados;
- redução e seleção criteriosa de dependências;
- evitar frameworks grandes e cópias duplicadas de bibliotecas;
- controle de runtime C/C++ e linking;
- compactação de dados e estruturas internas;
- separar SDK, ferramentas de desenvolvimento, símbolos e artefatos de diagnóstico do pacote mínimo de execução.

A compactação do executável não substitui medição do tamanho instalado/descompactado, dependências externas ou impacto de memória.

### Provas de tamanho

A mesma implementação mínima deve ser compilada com as toolchains candidatas e medida em x86 e x64. O relatório deve informar configuração, dependências, tamanho em disco, tamanho instalado e incremento real em uma aplicação de teste.

## 9. Compatibilidade e não interferência

- Windows 7 ou posterior como alvo, sujeito a validação real.
- x86 e x64 com paridade funcional.
- DLL x86 só pode ser carregada por processo x86; DLL x64 por processo x64.
- Não exigir compilador, Visual Studio ou ferramentas de desenvolvimento na máquina hospedeira.
- Chamadas da API devem retornar rapidamente.
- Sem espera indefinida na thread principal.
- Persistência, compactação, reconciliação e transmissão fora do caminho principal.
- Filas e buffers limitados; limites de CPU, memória, disco e rede.
- Falhas do Diagnostics isoladas sempre que tecnicamente possível.
- Nenhuma alteração em documentos, arquivos de engenharia ou dados de negócio.

“Não prejudicar a aplicação” é objetivo de engenharia a demonstrar, não promessa matemática. Medir latência, CPU, memória, disco, tempo de inicialização, estabilidade e comportamento sob pressão e falhas.

## 10. Segurança, persistência e recuperação

- Persistência incremental local no Runtime.
- Cópia independente no Supervisor.
- Eventos críticos com prioridade máxima.
- IDs únicos, sequência, hashes/checksums e manifestos para detectar duplicação, lacunas, truncamento, corrupção e reordenação.
- Confirmação do Supervisor somente após persistência durável.
- Recuperação idempotente e reconciliação após reinício.
- Filas limitadas e política de falta de espaço.
- IPC autenticado/restrito, validação de esquema e proteção contra replay.
- Criptografia, assinatura, gestão de chaves e formatos finais serão escolhidos após comparação e revisão.
- Sem Manager ou sem rede, manter dados localmente para entrega posterior.
- Nenhuma cópia local é excluída sem autorização individual verificável do Manager, vinculada ao conteúdo e após backup central concluído e verificável.

## 11. Dossiês e interpretação

Dois fluxos diferentes:
- **Pacote diário:** histórico cronológico amplo de eventos permitidos, incluindo funcionamento normal, tarefas, operações, avisos, erros, recuperação e encerramento.
- **Dossiê de emergência:** evidências técnicas permitidas antes, durante e depois de uma ocorrência grave/fatal, incluindo estado de proteção.

Os dois fluxos são correlacionados por IDs e não substituem um ao outro. “Completo” significa completo dentro da allowlist e das regras de privacidade.

A direção aprovada conceitualmente é serialização binária versionada, códigos compactos e catálogo de tradução protegido/versionado no Manager. Formato binário, compactação, criptografia e assinatura ainda dependem de benchmark e validação.

## 12. Plano de prova técnica

1. Definir API mínima e contrato ABI C.
2. Implementar o mesmo conjunto mínimo de funções em C/C++.
3. Gerar builds equivalentes x86 e x64 com GCC/MinGW, MSVC e Clang.
4. Comparar tamanho, dependências, memória, CPU, latência e estabilidade.
5. Testar carregamento em aplicações de teste e diferentes linguagens consumidoras.
6. Testar Windows 7, 10 e 11 em ambientes reais, incluindo CRT e APIs.
7. Simular falhas do Runtime, Supervisor, IPC, disco cheio, corrupção, fila cheia e interrupção durante persistência.
8. Verificar que o Diagnostics não bloqueia nem encerra a aplicação hospedeira.
9. Registrar resultados reproduzíveis e só então aprovar toolchain, CRT, bibliotecas e estrutura física do projeto.

## 13. Benefícios que podem ser prometidos e benefícios que precisam ser comprovados

### Garantias de projeto/contrato que serão exigidas
- O Diagnostics não terá função de controlar ou corrigir a aplicação.
- A coleta ficará limitada à allowlist e às regras de privacidade.
- Runtime e Supervisor não terão interface de usuário final.
- A integração pública será por ABI C versionada.
- Não haverá espera indefinida planejada no caminho principal.
- Dados locais não serão excluídos sem autorização central verificável e backup confirmado.
- Incompatibilidades de ABI/arquitetura deverão ser detectadas.

Essas são regras de projeto e critérios de aceite, não prova de que a implementação já as cumpre.

### Benefícios que dependem de validação
- impacto imperceptível ou suficientemente baixo;
- ausência de bloqueios, vazamentos ou regressões;
- captura e preservação de eventos em todos os cenários;
- compatibilidade efetiva com Windows 7 e todas as combinações x86/x64;
- Runtime dentro de 10 MB e pacote completo dentro do orçamento reconciliado;
- redução de tempo de diagnóstico, retrabalho ou custo operacional;
- melhoria mensurável de disponibilidade e manutenção das aplicações da EGT.

## 14. Estado e próximas decisões

### Aprovado conceitualmente
- Objetivo e papel do Diagnostics.
- Arquitetura Runtime + Supervisor + Manager.
- Runtime como biblioteca incorporável.
- ABI C pública.
- Uso de C e C++ no Runtime.
- Invisibilidade do Runtime/Supervisor para funcionários.
- Coleta seletiva e privacidade por padrão.
- Meta atual de até 10 MB para a biblioteca Runtime, sujeita à reconciliação de orçamento e medição.

### Ainda pendente
- Distribuição de responsabilidades entre C e C++.
- Padrões de linguagem e compiladores/toolchains.
- MSVCRT versus UCRT e dependências de runtime.
- Bibliotecas de terceiros.
- API C detalhada e regras de ciclo de vida.
- Linkagem estática/dinâmica e estratégia de distribuição.
- IPC, persistência local e formatos de dossiê.
- Supervisor por aplicação ou compartilhado.
- Estrutura física de diretórios e build.
- Orçamento final separado para Runtime, acréscimo por consumidor, Supervisor e pacote completo.

**Conclusão:** o Diagnostics pretende tornar o diagnóstico técnico das aplicações da EGT mais estruturado, rastreável e resiliente, sem assumir o controle delas. O sucesso do projeto será medido pela qualidade das evidências preservadas, pela capacidade de reconstrução de falhas, pela compatibilidade e pelo baixo impacto demonstrado em testes reais — não apenas pela existência de logs ou pelo tamanho do binário.
