# Relatório de definição arquitetural — Diagnostics Runtime

**Data:** 10 de dezembro de 2026  
**Repositório:** Lvc4br/Diagnostics  
**Escopo:** definição do papel do Diagnostics, Runtime como biblioteca, fronteira com Supervisor e política de interação.  
**Estado:** documentação e diretrizes conceituais; nenhum componente foi implementado nesta etapa.

## 1. Resumo executivo

Foi esclarecido que o Diagnostics é um sistema de gerenciamento técnico de logs, rastreabilidade, diagnóstico e preservação de falhas, administrado pelo responsável técnico. Não é uma ferramenta de trabalho dos engenheiros nem um sistema com o qual os funcionários devam interagir.

A metáfora apresentada pelo responsável é: “um parasita que fica nas aplicações, sem afetá-las e sem cuidar delas”. Para documentação técnica, isso foi traduzido como **componente residente de observabilidade passiva**: observa eventos autorizados e preserva evidências, mas não controla, corrige ou administra a aplicação.

## 2. Decisões consolidadas

### 2.1 Papel de cada componente

| Componente | Papel | Interface com usuário final |
|---|---|---|
| Runtime | Biblioteca incorporada; captura, sanitiza, correlaciona e persiste eventos | Nenhuma interface própria |
| Supervisor | Processo independente; cópia persistida, integridade e recuperação | Nenhuma |
| Manager | Central futura de gestão, consulta e investigação | Interface administrativa do responsável técnico |

Não haverá um processo externo adicional chamado Runtime: a biblioteca Runtime executa dentro do processo hospedeiro; Supervisor permanece independente.

### 2.2 Interação e notificação

- Erros comuns continuam sendo apresentados pela aplicação hospedeira.
- Se houver pergunta para notificar/registrar erro comum, ela pertence à aplicação hospedeira, não ao Runtime.
- Ocorrências FATAL são preservadas e notificadas tecnicamente de forma automática, sem depender de consentimento ou intervenção do funcionário.
- A automação fatal não dispensa allowlist, sanitização e limites de privacidade.
- Funcionários não podem abrir, parar, configurar, controlar ou administrar Runtime e Supervisor.

### 2.3 Biblioteca e ABI

- Runtime será uma biblioteca/SDK incorporável às aplicações.
- ABI C foi aprovada como direção de integração.
- C/C++ foi escolhido como direção inicial para prova de conceito.
- Linguagem predominante, padrão, compilador, toolchain, dependências e detalhes de ABI continuam pendentes.

## 3. Regras de não interferência

O Runtime deve retornar rapidamente, nunca esperar indefinidamente, executar operações pesadas fora da thread principal, manter filas limitadas e isolar falhas próprias. Não deve alterar arquivos de engenharia, capturar atividade indiscriminada, controlar ou corrigir a aplicação.

“Sem afetar” é um objetivo a demonstrar, não uma garantia absoluta. Testes devem medir latência, memória, CPU, disco, inicialização, falhas e compatibilidade.

## 4. Tamanho — ponto de atenção

Foi comunicada meta de até 10 MB para a biblioteca Runtime. A documentação anterior também contém meta de 5 MB para Runtime e teto de 10 MB para o pacote completo Runtime + Supervisor + dependências. Esses números precisam ser reconciliados antes de afirmar conformidade.

A próxima prova técnica deverá medir separadamente:
1. biblioteca/SDK Runtime;
2. acréscimo real por aplicação consumidora;
3. Supervisor;
4. pacote total Diagnostics.

Segurança e preservação essenciais não serão removidas apenas para alcançar um limite de tamanho.

## 5. Arquitetura lógica proposta

A decomposição lógica do Runtime inclui API/Adapter, captura de eventos, classificação, contexto/correlação, filtro de privacidade, journal local, integridade, ponte IPC para Supervisor e gestão de armazenamento. Isso não significa módulos físicos ou bibliotecas separados; a estrutura será definida depois das comparações técnicas.

Fluxo: Aplicação → Runtime incorporado → persistência local e IPC → Supervisor independente → Manager futuro, quando configurado e disponível.

## 6. Pendências para a próxima discussão

- C versus C++ como linguagem predominante.
- Compiladores, toolchains e padrões compatíveis com Windows 7+, x86 e x64.
- Bibliotecas de terceiros, licenças, manutenção e superfície de segurança.
- API pública, ciclo de vida e carregamento/linkagem.
- IPC, autenticação e persistência.
- Estrutura física do repositório e sistema de build.
- Reconciliação do orçamento de tamanho.

## 7. Conclusão e estado

A definição do produto e as fronteiras de interação foram consolidadas. O Runtime será uma biblioteca residente e passiva; Supervisor será independente e invisível; Manager será o ambiente de gestão técnica. Nenhuma linguagem final, biblioteca de terceiros, IPC, formato de persistência ou estrutura física do projeto foi escolhida nesta etapa.

A próxima etapa será uma comparação técnica objetiva antes de iniciar implementação.
