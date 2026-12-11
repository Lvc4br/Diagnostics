# Diagnostics Runtime — Arquitetura conceitual

**Data:** 10/12/2026  
**Estado:** diretrizes de produto e arquitetura conceitual aprovadas; implementação ainda não iniciada.

## 1. Definição

O Diagnostics é um sistema técnico de gerenciamento de logs, rastreabilidade, diagnóstico e preservação de falhas. É administrado pelo responsável técnico do Diagnostics, não pelos engenheiros que usam as aplicações monitoradas.

Metáfora informal: “um parasita que fica nas aplicações, sem afetá-las e sem cuidar delas”.

Tradução técnica: **componente residente de observabilidade passiva**. Ele acompanha somente eventos autorizados, registra evidências e preserva diagnósticos. Não controla, corrige, administra ou toma decisões de negócio pela aplicação.

## 2. Componentes e fronteiras

```
Aplicação hospedeira
  └── Diagnostics Runtime (biblioteca/SDK no mesmo processo)
          │
          └── IPC local, restrito e autenticado
                    │
             Diagnostics Supervisor (processo independente)
                    │
                    └── canal autorizado, quando disponível
                              │
                       Diagnostics Manager (central futura)
```

- **Aplicação:** mantém lógica de negócio, interface e interação com o funcionário.
- **Runtime:** biblioteca incorporada; recebe eventos autorizados, classifica, sanitiza, correlaciona e persiste localmente; encaminha eventos ao Supervisor sem bloquear a aplicação.
- **Supervisor:** processo independente, invisível ao usuário; mantém cópia independente, confirma persistência, verifica integridade e apoia reconciliação.
- **Manager:** central administrativa futura para receber, validar, armazenar, correlacionar e analisar registros.

Não criar um processo adicional chamado Runtime. Runtime é o componente lógico e sua biblioteca roda dentro do processo da aplicação. Supervisor permanece processo separado.

## 3. Política de interação

Runtime e Supervisor não têm interface administrativa nem controles destinados ao usuário final. O funcionário não os inicia, encerra, configura, consulta ou controla.

### Erros comuns
A aplicação hospedeira apresenta sua mensagem habitual. Se a experiência da aplicação perguntar se o erro deve ser notificado/registrado, essa pergunta pertence à aplicação, não a uma janela do Diagnostics.

### Ocorrências fatais
A preservação e a notificação técnica são automáticas e obrigatórias, sem consentimento/intervenção do usuário final. O Runtime tenta registrar e encaminhar; o Supervisor preserva o que recebeu e detecta encerramento inesperado. Quando Manager estiver configurado e disponível, o evento fatal recebe prioridade conforme política de transmissão.

A notificação técnica automática não amplia a coleta: allowlist, sanitização e dados proibidos continuam valendo.

## 4. Responsabilidades internas do Runtime

Módulos lógicos propostos (não representam ainda diretórios ou bibliotecas definitivas):

1. **API/Adapter:** contrato de integração com a aplicação hospedeira.
2. **Event Capture:** recebe eventos explicitamente instrumentados.
3. **Event Classifier:** associa tipo, categoria, severidade e código versionado.
4. **Context Engine:** correlaciona sessão, tarefa, atividade, operação, dependência e ocorrência.
5. **Privacy Filter:** aplica allowlist, validação e sanitização.
6. **Local Journal:** persiste incrementalmente antes de depender do Supervisor.
7. **Integrity Engine:** IDs, sequência, hashes/checksums, detecção de lacunas e corrupção.
8. **Supervisor Bridge:** entrega assíncrona, confirmação de persistência e reconexão.
9. **Storage Manager:** filas, cotas, rotação, compactação e retenção, conforme políticas aprovadas.

A decomposição é lógica e poderá ser ajustada depois de benchmark. Não implica nove bibliotecas ou nove processos.

## 5. Princípios de não interferência

- Nenhuma espera indefinida no caminho principal da aplicação.
- Chamadas da API pequenas e de retorno rápido.
- Persistência, compactação, recuperação e transmissão fora da thread principal.
- Filas e buffers limitados, com comportamento explícito sob pressão.
- Falhas internas isoladas; nenhuma exceção do Diagnostics deve escapar sem tratamento para a aplicação hospedeira.
- Não alterar documentos, arquivos de engenharia, tabelas ou dados de negócio.
- Não capturar indiscriminadamente teclado, mouse, tela, arquivos ou atividade externa.
- Não encerrar, reiniciar, corrigir ou controlar a aplicação.
- Se Supervisor estiver ausente, Runtime continua persistindo localmente e marca a proteção como degradada.
- Se Runtime falhar, a aplicação deve continuar sempre que o isolamento do processo permitir; não há garantia absoluta para toda falha de memória/processo.

“Sem afetar a aplicação” é objetivo de engenharia. Deve ser demonstrado por testes de falha, carga, latência, memória, CPU, disco e compatibilidade; não deve ser prometido como impacto matematicamente zero.

## 6. Linguagem e interface binária

**Direção aprovada:** biblioteca Runtime com ABI C, para integração com aplicações de linguagens diferentes.

**Direção inicial de implementação:** C/C++. Isso ainda não escolhe:
- C ou C++ como linguagem predominante;
- versão/padrão da linguagem;
- compilador e toolchain;
- runtime de suporte;
- bibliotecas de terceiros;
- convenção de chamada e regras detalhadas da ABI;
- mecanismo de distribuição e carregamento.

Essas escolhas serão comparadas em uma etapa separada. A ABI deve manter tipos simples, tamanhos explícitos, versionamento, tratamento de erros estável e fronteira de exceções que não permita exceções C++ atravessarem a interface C.

## 7. Tamanho e impacto no consumidor

Meta informada para o SDK/biblioteca Runtime: **até 10 MB**. O objetivo é permitir incorporação simples sem comprometer a aplicação hospedeira.

Orçamentos que precisam ser conciliados:
- Runtime SDK/biblioteca;
- incremento real no executável/pacote de cada consumidor;
- Supervisor;
- pacote completo distribuído do Diagnostics.

A documentação anterior também registra meta de 5 MB para Runtime e teto de 10 MB para Runtime + Supervisor + dependências próprias. Não é possível afirmar que esses limites simultâneos serão atendidos sem medir. A próxima etapa deve reconciliá-los formalmente. Nenhuma camada essencial de segurança, privacidade ou preservação será removida apenas para alcançar tamanho.

## 8. Fluxo operacional resumido

1. Aplicação inicializa a biblioteca Runtime.
2. Runtime cria/recupera contexto de sessão e registra eventos permitidos.
3. Eventos são validados, sanitizados, correlacionados e persistidos incrementalmente.
4. Runtime encaminha cópia ao Supervisor por IPC local, sem espera indefinida.
5. Supervisor valida e persiste antes de confirmar.
6. Ocorrências fatais recebem prioridade máxima.
7. Se Manager estiver indisponível ou ainda não implantado, os dados permanecem localmente.
8. Exclusão local só ocorre após autorização verificável do Manager que confirme persistência e backup central concluído, íntegro e recuperável.

## 9. O que ainda não está decidido

- C versus C++ como linguagem predominante.
- Compilador, toolchain e padrões.
- Bibliotecas e dependências de terceiros.
- API pública e ciclo de vida detalhados.
- Estratégia de carregamento/linkagem estática ou dinâmica.
- IPC e autenticação Runtime–Supervisor.
- Formato de persistência local.
- Serialização e compactação dos dossiês.
- Estrutura física do repositório, diretórios e targets de build.
- Estratégia final de distribuição e atualização.
- Reconciliação quantitativa do orçamento de tamanho.

## 10. Próxima etapa

Comparar linguagens, toolchains e bibliotecas com uma matriz comum: Windows 7+, x86/x64, tamanho, memória, CPU, latência, segurança, manutenção, licença, facilidade de integração e comportamento em falhas. Só depois definir a estrutura física do projeto e criar a prova de conceito.

## Atualização — decisão de linguagem e orçamento do Runtime (10/12/2026)

### Decisão aprovada
- O Runtime utilizará **C e C++**.
- A **ABI C permanece como interface pública** para integração com aplicações de diferentes linguagens.
- A divisão de responsabilidades entre módulos C e C++ ainda será definida; não foi estabelecido que toda a implementação será predominantemente C ou predominantemente C++.
- Exceções C++ não podem atravessar a ABI C. Tipos, tamanhos, propriedade de memória, erros e versionamento da interface devem ser explícitos.
- A versão interna do Runtime deve ser independente da versão da aplicação hospedeira, desde que a ABI permaneça compatível.

### Tamanho e medição
A diretriz atual é trabalhar para que a biblioteca Runtime tenha até **10 MB**. Esse é um objetivo de engenharia a comprovar, não um resultado já medido. Devem ser registrados separadamente: tamanho do artefato Runtime, acréscimo real por aplicação, tamanho do Supervisor e pacote completo. Metas anteriores de 5 MB para Runtime e 10 MB para pacote completo entram em reconciliação formal. Nenhuma função essencial de segurança, privacidade, persistência ou preservação será removida apenas para atingir o limite.

### Toolchains em avaliação
MinGW-w64/GCC, MSVC e Clang/LLVM foram comparados conceitualmente. Nenhum foi escolhido oficialmente. A hipótese MinGW-w64/GCC principal, MSVC para validação cruzada e Clang complementar permanece proposta, sujeita a builds equivalentes, avaliação de CRT e testes reais no Windows 7, x86 e x64.

### Otimização e prova
Serão avaliados otimização para tamanho, eliminação de código não utilizado, remoção de símbolos de distribuição (mantendo símbolos separados), redução de dependências e controle do runtime C/C++. A comparação deve incluir tamanho instalado e dependências, não apenas o tamanho comprimido do arquivo. Medir também memória, CPU, latência, inicialização e impacto no consumidor.

A não interferência continua sendo objetivo a demonstrar por testes; não se promete impacto zero nem compatibilidade não testada.


## Atualização — contrato ABI C v0.1 em preparação

Foi adicionada uma proposta experimental em docs/ABI_C.md e o cabeçalho include/diagnostics/diagnostics.h. A proposta contém consulta de versão, inicialização, emissão de evento, flush limitado, consulta de estado e encerramento. A interface usa handle opaco, estruturas com struct_size, tipos de largura fixa, strings UTF-8 com tamanho explícito e nenhuma exceção C++ atravessando a fronteira.

A semântica distingue evento aceito em fila de evento persistido. A fila deve ser limitada; chamadas de emissão não fazem I/O síncrono; flush e shutdown têm timeout e não devem ser usados na thread principal/UI. O contrato ainda não está congelado. Persistência durável, política FATAL sob fila cheia, compartilhamento de diretório, catálogo e comportamento degradado ainda exigem decisões e testes.

Foram adicionados smoke tests de compilação do cabeçalho em C e C++ e workflow CI para GCC no Linux e MSVC no Windows. Esses testes não demonstram funcionamento do Runtime, compatibilidade Windows 7, build x86, persistência, concorrência ou segurança. Nenhuma dessas propriedades deve ser declarada comprovada até os testes correspondentes.


## Atualização — semântica de flush e encerramento

O contrato experimental foi refinado para evitar perda silenciosa de referência a eventos pendentes: diag_flush captura um watermark no início da chamada e aguarda a persistência dos eventos aceitos até esse ponto. diag_shutdown é serializado pelo integrador; se o flush final atingir timeout, retorna DIAG_E_TIMEOUT, mantém o handle válido em estado STOPPING e permite consulta/repetição. Somente DIAG_OK invalida o handle e o define como NULL. Novas emissões são rejeitadas durante STOPPING.

## Journal local — avaliação inicial

Foi adicionada docs/LOCAL_JOURNAL.md comparando arquivo binário append-only, SQLite e JSONL. A direção binária append-only é apenas recomendação para protótipo; formato e backend não foram escolhidos. A comparação deverá ser validada por implementação equivalente e medições reais, incluindo recuperação após truncamento/corrupção e durabilidade.

## CI ABI

A CI passou para Linux/GCC x64, Windows/MSVC x64 e Windows/MSVC x86. Isso comprova compilação do header de consumidor nos três alvos, não a compatibilidade de uma DLL Runtime, Windows 7 ou persistência real.
