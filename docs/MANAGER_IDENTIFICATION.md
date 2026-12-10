# Plano conceitual — Diagnostics Manager e identificação

**Data de consolidação:** 10/12/2026  
**Estado:** desenho conceitual aprovado em parte; sem implementação.  
**Escopo:** organização dos projetos, identificação e correlação de projetos/equipamentos, classificação, segurança e fluxo de análise do Diagnostics Manager.

## 1. Visão do Manager

O Diagnostics Manager será a central administrativa e analítica do Diagnostics, com experiência de navegação inspirada em repositórios do GitHub. Cada projeto terá uma área própria, selecionável como uma aba/repositório.

Projetos citados como exemplos:
- Nexo;
- CIO;
- GED;
- LV-Portfolio.

Cada projeto terá um identificador permanente independente do nome exibido. Renomear um projeto não deverá quebrar o vínculo com o histórico.

### 1.1 Organização conceitual por projeto

A interface deverá permitir navegar pelo projeto e consultar históricos. Foram sugeridas as áreas:
- **Normal:** histórico operacional recebido;
- **Backup:** pacotes e cópias preservadas;
- **Recorrentes:** ocorrências identificadas como repetidas.

Os nomes e a experiência visual são uma direção de interface. A semântica interna ainda precisa ser refinada: recorrência é uma classificação que pode coexistir com backup e histórico normal, não necessariamente uma branch mutuamente exclusiva. O Manager deverá permitir filtros e agrupamentos sem duplicar ou fragmentar a identidade de uma ocorrência.

### 1.2 Equipamentos e ocorrências

Dentro de cada projeto, os registros serão organizados por equipamento. A pasta/visão de equipamento conterá sua identidade, classificações técnicas permitidas, eventos cronológicos, ocorrências e referências aos pacotes de backup.

Uma ocorrência poderá ser classificada e apresentada em uma fila de notificações prioritárias, com filtros por gravidade, tipo, recorrência, projeto, equipamento, período e estado de atendimento. A metáfora proposta é semelhante a uma fila de pedidos: chegada, validação, classificação, prioridade, análise e acompanhamento.

Prioridade técnica e estado de atendimento devem ser campos separados. Uma ocorrência crítica não deixa de ser crítica porque já foi analisada.

## 2. Identificação do projeto e do equipamento

### 2.1 Identidade do projeto

Cada projeto terá um ID permanente aleatório, independente do nome ou rótulo visual. A tabela do Manager associará esse ID ao projeto que o administrador autorizou cadastrar. O Manager poderá exibir o nome amigável na interface.

### 2.2 Código classificatório visível do equipamento

O formato proposto usa três blocos separados por pontos, com códigos alfanuméricos opacos:

**Formato inicial conceitual:** `XXXX.XX.XXX`  
**Expansão prevista:** `XXXXXXX.XX.XXXX`

| Bloco | Tamanho inicial | Expansão prevista | Significado |
|---|---:|---:|---|
| Primeiro | 4 caracteres | 7 caracteres | Referência individual aleatória do equipamento |
| Segundo | 2 caracteres | 2 caracteres | Categoria codificada |
| Terceiro | 3 caracteres | 4 caracteres | Classe codificada |

Exemplo apenas ilustrativo: `01G.XG.YKW`. O exemplo não define legenda real nem deve ser usado como código de produção.

A proposta é utilizar alfabeto alfanumérico (por exemplo, base 36: 0–9 e A–Z), sujeito à definição formal do alfabeto, normalização e regras de validação. Os blocos serão aleatórios, não uma sequência incremental previsível. O Manager deverá impor unicidade e tratar colisões durante a emissão.

**Nota terminológica:** embora o primeiro bloco tenha sido chamado inicialmente de sequencial, a decisão posterior foi que os identificadores serão aleatórios. Portanto, ele deve ser tratado como referência individual aleatória, e não como contador sequencial.

### 2.3 ID permanente separado

Além do código classificatório visível, cada equipamento terá um ID interno permanente, aleatório e independente. Esse ID mantém a continuidade histórica mesmo quando a classe ou categoria mudar.

O código visível representa a classificação/referência vigente. O ID interno é a identidade estável. Uma alteração de classificação não deve criar um equipamento novo nem apagar a classificação que estava válida no momento de eventos anteriores.

### 2.4 Classificação versionada

A classe e a categoria são relevantes para interpretar o contexto técnico da falha. Exemplo: uma falha ocorrida em um equipamento da categoria celular deve continuar identificável como ocorrência daquele contexto, mesmo se a classificação do equipamento mudar depois.

O Manager deverá manter:
- código de classe e código de categoria aplicáveis;
- versão da classificação;
- versão do dicionário de tradução;
- período de validade ou instante de vigência;
- histórico de alterações auditável.

Cada evento/ocorrência deve preservar um snapshot ou referência imutável à classificação vigente no momento do acontecimento. A classificação atual não pode reescrever o significado histórico.

Uma ferramenta do Diagnostics poderá detectar ou auxiliar alterações de classe/categoria (por exemplo, após upgrade), mas a lógica, a fonte de evidência e o grau de automação ainda precisam ser especificados.

## 3. Emissão e tradução automática

A tabela de tradução do Manager deverá ser mantida automaticamente pelo próprio sistema, sem exigir cadastro manual de cada combinação. Ela relacionará códigos opacos às legendas internas e às versões de classificação.

Direção preferida já aceita:
- o Manager será a autoridade central para emitir o código definitivo;
- quando estiver offline, o Runtime poderá gerar um ID aleatório temporário para preservar os eventos;
- ao conectar-se, o Manager associará o ID temporário ao cadastro/código definitivo sem perder a correlação dos registros.

O fluxo exato de cadastro, sincronização, colisão, reinstalação, migração e recuperação de identidade continua pendente.

A tabela de tradução deverá ser protegida por controle de acesso e auditoria. Mudanças de legenda ou de regras devem criar nova versão, sem modificar a interpretação dos registros antigos.

## 4. Estrutura conceitual dos dados por equipamento

Estrutura ilustrativa, ainda não aprovada como layout físico definitivo:

```text
PROJETO/
├── NORMAL/
│   └── CODIGO_DO_EQUIPAMENTO/
│       ├── identity
│       ├── verification
│       ├── events/
│       ├── technical/
│       └── occurrences/
└── BACKUP/
    └── pacotes e referências preservadas
```

Conteúdo conceitual:
- **identity:** IDs permanentes, vínculo de projeto e metadados de identidade permitidos;
- **verification:** manifesto, hashes, assinaturas e dados necessários à verificação;
- **events:** histórico cronológico;
- **technical:** classificação e características técnicas permitidas;
- **occurrences:** dossiês de ocorrências individuais e suas correlações.

A estrutura é lógica. O Manager poderá implementá-la em banco de dados, objetos/arquivos ou combinação, sem obrigação de reproduzir literalmente pastas físicas.

## 5. Formato dos registros

O formato do histórico ainda não foi escolhido. Foram considerados TXT, JSONL e SQLite:
- TXT é fácil de ler, mas fraco para validação e consulta estruturada;
- JSONL favorece escrita incremental e inspeção, mas pode ser mais verboso;
- SQLite oferece consultas e transações, mas exige decisões adicionais de concorrência, recuperação e empacotamento.

A direção inicial é manter eventos estruturados e permitir relatórios legíveis/exportáveis. A decisão final depende de protótipos, volume, consultas, integridade, tamanho e compatibilidade. Nenhum formato foi aprovado definitivamente nesta etapa.

## 6. Segurança, privacidade e confiança

Diretrizes consolidadas:
- códigos e IDs aleatórios, sem nomes de pessoas, nomes reais de máquinas, caminhos ou conteúdo de projetos;
- tabela de tradução automática protegida no Manager;
- criptografia de dados em trânsito e, quando aplicável, em repouso;
- hashes para detectar corrupção, alteração, truncamento e divergência;
- assinatura digital para autenticar manifestos, pacotes e autorizações críticas;
- controle de acesso, auditoria e proteção de chaves;
- coleta mínima, allowlist e sanitização;
- nenhum dado pessoal, credencial, segredo ou conteúdo de engenharia dentro dos identificadores.

Criptografia, hash e assinatura digital têm funções diferentes:
- criptografia protege confidencialidade;
- hash permite verificar integridade, mas isoladamente não autentica autoria;
- assinatura digital permite verificar autenticidade e integridade do conteúdo assinado, desde que a chave privada e a cadeia de confiança sejam protegidas.

A assinatura digital não substitui criptografia. Algoritmos, formatos, armazenamento e rotação de chaves, certificados/identidades confiáveis, revogação e recuperação de credenciais ainda não foram definidos.

## 7. Desativação e eliminação

A diretriz proposta é não reutilizar identificadores aposentados, para impedir que registros antigos sejam associados a outro equipamento. O responsável também indicou que poderá haver eliminação quando possível.

A política exata ainda está aberta: é necessário distinguir desativar/aposentar um identificador, corrigir cadastro, apagar conteúdo diagnóstico e remover definitivamente dados de identidade. Retenção, obrigações de backup, auditoria e a regra já aprovada de só apagar cópias locais após confirmação verificável de backup pelo Manager precisam ser respeitadas. Não foi aprovada uma política de eliminação definitiva nem a extensão de qualquer tombstone mínimo.

## 8. Decisões e pendências

### Direções aprovadas ou aceitas conceitualmente
- Manager com navegação por projetos/repositórios.
- IDs permanentes e aleatórios para projetos e equipamentos.
- Código classificatório alfanumérico em blocos, inicialmente 4.2.3 caracteres, com expansão prevista para 7.2.4.
- Bloco de referência individual aleatório; categoria e classe codificadas.
- Tradução automática por tabela protegida e versionada no Manager.
- Separação entre código classificatório e ID permanente.
- Preservação do contexto de classificação histórico.
- Criptografia em trânsito e em repouso como direção de segurança.
- Hashes e assinatura digital para integridade/autenticidade.
- Ausência de dados pessoais e conteúdo sensível nos códigos.

### Ainda pendente
- alfabeto e regras formais de geração/validação;
- formato e tamanho do ID permanente;
- fluxo de emissão central e IDs temporários offline;
- política de colisões e unicidade;
- regras de reclassificação automática e confirmação;
- semântica final das áreas Normal, Backup e Recorrentes;
- formato de eventos e armazenamento físico;
- estrutura definitiva do banco do Manager;
- algoritmos criptográficos, assinatura, gestão/rotação/recuperação de chaves;
- política de eliminação, retenção e não reutilização;
- autenticação, autorização e protocolo de comunicação Runtime/Supervisor/Manager.

**Este documento registra desenho e direções. Não autoriza iniciar implementação nem transforma pendências em decisões finais.**
