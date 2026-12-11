# Diagnostics SDK — pacote reutilizável

**Estado:** experimental v0.1.0. Não é uma distribuição de produção.

O pacote foi organizado para que uma aplicação hospedeira possa incorporar o Runtime sem depender do código interno do Diagnostics. O contrato público é o header `include/diagnostics/diagnostics.h`, com ABI C versionada. O consumidor não precisa usar C++: qualquer linguagem que consiga chamar uma biblioteca compartilhada por ABI C pode criar um adaptador (por exemplo, ctypes, P/Invoke ou JNI).

## O que o pacote entrega hoje

- Biblioteca nativa compartilhada do Runtime.
- Header C ABI e códigos de evento allowlisted.
- Export de CMake `Diagnostics::Runtime` para consumidores C/C++.
- Exemplo C, smoke test e ferramenta de inspeção somente leitura.
- ZIP portátil gerado pelo CPack/CI.
- No pacote Windows da próxima rodada: executável independente `diagnostics_supervisor.exe` e documentação da ponte. O Supervisor não existe no pacote Linux desta versão.

O Runtime mantém um journal local, fila limitada, sequência e CRC32. A API separa evento aceito em memória de evento persistido localmente. O Runtime não encerra, reinicia, corrige nem controla a aplicação hospedeira.

## Estrutura do ZIP

```text
Diagnostics-Runtime-0.1.0-experimental/
  bin/                 # DLL/.so e ferramentas de demonstração
  include/diagnostics/ # contrato C ABI
  lib/                 # import library/arquivos de link quando gerados
  lib/cmake/DiagnosticsRuntime/
  README_PORTABLE.md
```

A localização exata de artefatos e dependências varia por plataforma/toolchain. O consumidor deve manter a biblioteca compartilhada junto ao executável ou em diretório de busca explícito e autorizado pelo sistema.

## Integração C/C++

1. Extraia o pacote em uma pasta versionada da aplicação, por exemplo `vendor/diagnostics-runtime/`.
2. Adicione o diretório ao `CMAKE_PREFIX_PATH`.
3. Use `find_package(DiagnosticsRuntime CONFIG REQUIRED)` e vincule `Diagnostics::Runtime`.
4. Distribua a DLL/.so compatível com a arquitetura do processo.
5. Inicialize o Runtime com identificador de aplicação e diretório de dados gravável.
6. Emita somente códigos allowlisted e valores técnicos estruturados.
7. Faça flush fora da thread de interface e finalize com timeout limitado.

## Integração de outras linguagens

A ABI C é o ponto de integração. O wrapper da linguagem deve reproduzir os tamanhos/alinhamentos do header, usar chamadas cdecl quando aplicável, manter buffers UTF-8 vivos durante cada chamada e respeitar o ciclo de vida do handle. Não passe strings livres, caminhos de documentos, valores de engenharia, conteúdo de planilhas, credenciais ou dados pessoais.

## Aplicações desktop e servidores

O Runtime é uma biblioteca carregada pelo processo hospedeiro; não é um serviço Windows, daemon Linux ou agente remoto. Em aplicações servidoras, cada processo/instância deve receber um identificador de aplicação e um diretório de dados próprios. Não compartilhe o mesmo journal entre processos: o Runtime atual aplica lock exclusivo por arquivo e rejeita um segundo escritor.

A implantação em servidores pode usar a mesma ABI, mas cada processo deve ter diretório próprio. O Supervisor atual é um processo separado iniciado pelo integrador; esta versão não instala serviço Windows nem daemon Linux. Execução como serviço, identidade/ACL de serviço, rotação operacional e centralização ainda precisam ser implementados e validados. Não exponha o diretório de diagnóstico como compartilhamento público.

## Privacidade e limites

O catálogo v1 permite somente eventos estruturados de início, operação, aviso, erro, encerramento e falha fatal. O Runtime atual não coleta mensagens livres, nomes de usuário, nomes de máquina, caminhos de arquivos, conteúdo de documentos ou dados de negócio. CRC32 detecta corrupção acidental, mas não autentica nem impede adulteração deliberada.

A ponte experimental Runtime → Supervisor foi implementada no branch: `diag_supervisor_configure` configura o pipe local; o worker encaminha após persistência local e só marca Supervisor NORMAL após ACK válido. O teste ponta a ponta Windows x64 passou no CI. O pacote atualizado com o executável Supervisor e a documentação está em nova validação de instalação/CPack. Ainda não há segredo criptográfico/MAC por sessão, replay durável após reinício, deduplicação persistente, reconciliação, criptografia, assinatura, Manager remoto, transmissão, retenção, exclusão autorizada ou validação de energia/queda física. Windows 7, x86 e hardware legado não estão validados. Não classificar o pacote como seguro, universal ou pronto para produção antes dessas validações.

## Compatibilidade

Os binários são específicos de sistema operacional, arquitetura e toolchain. O pacote x64 Windows não pode ser carregado por processo x86. O C ABI reduz acoplamento de compilador, mas não elimina diferenças de CRT, loader e dependências do sistema. O consumidor deve testar no Windows/Linux e na versão mínima de SO que declara suportar.


## Validação CI e artefatos — 11/12/2026

O workflow [48836710127](https://github.com/Lvc4br/Diagnostics/actions/runs/48836710127) passou em Windows x64 e Ubuntu x64. Ambos os jobs executaram build, CTest, instalação, smoke test do pacote instalado, Inspector, consumidor CMake externo e CPack.

Os artefatos foram baixados e inspecionados. ZIPs internos:
- Windows x64: 352.636 bytes; SHA-256 `59b8b148409199fe8c7805a2481f1506f98da8be62bb37e8944a83d5329e2cf1`.
- Ubuntu x64: 31.433 bytes; SHA-256 `6dc93e8f386015db8b7ae3302f51b3df5e1efa9fa6464f7bff2901ecbdc8681d`.

A DLL Windows mede 248.320 bytes; a biblioteca Linux mede 43.144 bytes. Os hashes dos arquivos de artefato Actions e a lista de conteúdo estão no [relatório completo](REPORT_2026-12-11_SDK_CIO_STATUS.md).

Essa validação cobre os runners atuais de CI. Não declara compatibilidade com Windows 7, x86, todas as versões de Windows Server ou hardware legado. O pacote continua experimental e não inclui Supervisor, IPC autenticado, criptografia, Manager ou política de retenção.


## Distribuição Windows x64 versionada — 11/12/2026

A pré-versão experimental está publicada em:
[Diagnostics Runtime 0.1.0 experimental — Windows x64](https://github.com/Lvc4br/Diagnostics/releases/tag/runtime-v0.1.0-experimental-ci2).

Assets:
- `diagnostics_runtime.dll` — 248.320 bytes; SHA-256 `02c26299a5350c65399b4d7e244946fe589aa93911e7bf57e53e8f00e75665f7`.
- `diag_inspect.exe` — 281.600 bytes; SHA-256 `66be577e98257ea8c1e23e6faccc5ec290987c072017e01e1c5f4b01b8fa33dd`.
- `diagnostics.h` — header público C ABI.
- `diagnostics_runtime.dll.sha256` — checksum distribuído junto ao binário.

A release é marcada como **prerelease** e não representa versão de produção. Consumidores Windows x64 podem baixar a DLL e conferir o hash antes de incluí-la no próprio pacote. A distribuição deve permanecer por processo: cada aplicação hospedeira carrega a biblioteca no seu próprio processo e usa diretório de journal separado.

Exemplo PowerShell de verificação após download:

```powershell
Get-FileHash .\diagnostics_runtime.dll -Algorithm SHA256
```

O hash esperado é o registrado acima. Não reutilizar esse binário em x86, ARM, Linux ou macOS.


## Atualização — Runtime + Supervisor no pacote Windows (11/12/2026)

O Runtime possui agora a API experimental `diag_supervisor_configure`. O integrador inicia o processo `diagnostics_supervisor.exe` com um nome de pipe local e diretório de dados, configura o Runtime com esse pipe e emite eventos. O worker do Runtime persiste localmente primeiro e encaminha a cópia ao Supervisor em segundo plano. `diag_flush` continua confirmando apenas a persistência local; o estado do Supervisor só fica NORMAL após ACK validado.

O teste de integração e o replay após reinício passaram no CI Windows x64 run [48854585593](https://github.com/Lvc4br/Diagnostics/actions/runs/48854585593). O teste reinicia Runtime e Supervisor, verifica o high-water mark e confirma que o segundo evento é acrescentado sem sobrescrever o primeiro. O pacote prerelease antigo `runtime-v0.1.0-experimental-ci2` não contém o Supervisor nem a nova API; não o usar como se fosse o pacote integrado.

O Supervisor continua Windows-only e experimental. A conexão usa sessões curtas por evento, com replay ordenado v2 aprovado em CI Windows x64, mas ainda sem segredo criptográfico/MAC, anti-replay criptográfico ou índice geral de deduplicação histórica. O pacote Linux continua Runtime-only.


### Pacote Windows Runtime + Supervisor inspecionado — 11/12/2026

- Artifact [diagnostics-runtime-beta-windows](https://github.com/Lvc4br/Diagnostics/actions/runs/48849066708/artifacts/16557084990), ID `16557084990`.
- ZIP interno: 473.131 bytes; SHA-256 `cd8b1edb37465b06cb711c4a2b6068c269d6190415e5ad7e4d90a0fd3aa4c6c6`.
- `diagnostics_runtime.dll`: 254.976 bytes; SHA-256 `95f8154c490152ae5dd9b691fe51a42efd5e734430aa9a227a7d10d13680f309`.
- `diagnostics_supervisor.exe`: 233.984 bytes; SHA-256 `e806367e91d5bc74ecfb36679bdefe2ec898af0c8e84152dcbbf731c0a8295d1`.
- Também inclui Inspector, exemplo C, header C ABI, export CMake e documentação da ponte.
- O ZIP foi baixado, extraído e inspecionado; a composição Runtime + Supervisor está confirmada.

O pacote é Windows x64 experimental. O pacote Linux continua Runtime-only; Windows 7, x86 e hardware EGT ainda são gates separados. A release prerelease antiga `runtime-v0.1.0-experimental-ci2` não contém o Supervisor; use o novo artefato de CI acima para testar a composição integrada.


### Pacote v2 Windows Runtime + Supervisor — replay E2E aprovado

- Workflow [48854585593](https://github.com/Lvc4br/Diagnostics/actions/runs/48854585593) passou em Windows x64 e Ubuntu x64. Windows passou build, todos os CTests, instalação, teste do pacote instalado, consumidor CMake externo, CPack e upload.
- Actions artifact [diagnostics-runtime-beta-windows](https://github.com/Lvc4br/Diagnostics/actions/runs/48854585593/artifacts/16560356337), ID `16560356337`, 514.233 bytes.
- ZIP interno: 518.646 bytes; SHA-256 `40bececfc30533653c85717e2bbd2fd5d71e535014981556bf7ec164acb154ac`.
- Runtime DLL: 311.296 bytes; SHA-256 `3a931ba65d882c4c97245fcfa746f0a30abaef9af291957370dea8b417974462`.
- Supervisor EXE: 267.776 bytes; SHA-256 `21a31babc2d61a470205332bd14c6d30c93535d9a58821261c80d100f1ba0d62`.
- Inspector EXE: 281.600 bytes; SHA-256 `50d4be57056d27922249f1fe0a5c296b27aeb28114cd6c2408e610ce8ccadbab`.

O ZIP interno foi baixado, extraído e inspecionado. Ele contém Runtime, Supervisor, Inspector, exemplo C, header C ABI, CMake exports e documentação. O pacote Linux deste workflow continua Runtime-only. Windows 7, x86, Windows Server legado e hardware EGT continuam gates separados.
