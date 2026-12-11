# Relatório de estado — SDK reutilizável e piloto CIO

**Data:** 11/12/2026  
**Repositório principal:** `Lvc4br/Diagnostics`  
**Branch de trabalho:** `feature/reusable-sdk-package`  
**PR:** [#5 — pacote SDK reutilizável](https://github.com/Lvc4br/Diagnostics/pull/5)  
**Consumidor piloto:** [Lvc4br/ponte — PR #17](https://github.com/Lvc4br/ponte/pull/17)

## 1. Resumo executivo

O Diagnostics passou de uma implementação experimental local para um primeiro SDK nativo empacotado e testado por CI em Windows x64 e Ubuntu x64. O pacote oferece uma biblioteca compartilhada, contrato público C ABI, integração CMake, aplicação de exemplo e ferramenta de inspeção.

O CIO foi escolhido como primeiro consumidor piloto. Seu adaptador opcional em Python utiliza `ctypes`, verifica a versão da ABI e registra eventos numéricos de início e encerramento. O adaptador foi desenhado para não impedir o funcionamento do CIO quando a DLL estiver ausente ou incompatível.

**Conclusão do marco:** pacote SDK experimental gerado e validado em CI nas duas plataformas; integração de código do CIO e testes automatizados aprovados; build/artefato final do CIO ainda em execução na última consulta. Não há ainda teste ponta a ponta do CIO com a DLL real incluída no executável final.

## 2. O que foi entregue no Diagnostics

- CMake instala o Runtime, header C ABI e metadados de pacote.
- Alvo exportado para consumidores C/C++: `Diagnostics::Runtime`.
- `find_package(DiagnosticsRuntime CONFIG REQUIRED)` validado por um projeto consumidor externo.
- Exemplo C e smoke test instalados.
- `diag_inspect` incluído como ferramenta de leitura/validação do journal.
- CPack gera ZIP por plataforma.
- Runtime usa biblioteca compartilhada e ABI C versionada; não exige que a aplicação hospedeira seja escrita em C++.
- Workflow executa build, CTest, instalação, smoke test instalado, consumidor CMake externo, CPack e upload dos artefatos.

### Execução de CI

Workflow: `Runtime native POC`  
Run: [48836710127](https://github.com/Lvc4br/Diagnostics/actions/runs/48836710127)  
Commit validado: `caa062235ad9a35f3729a3dc4a934091e12ac55c`  
Resultado: **success** para Windows x64 e Ubuntu x64.

| Etapa | Windows x64 | Ubuntu x64 |
|---|---:|---:|
| Configuração CMake | Aprovado | Aprovado |
| Build | Aprovado | Aprovado |
| CTest | Aprovado | Aprovado |
| Instalação do pacote | Aprovado | Aprovado |
| Smoke test instalado | Aprovado | Aprovado |
| Inspector | Executado no fluxo de smoke test | Executado no fluxo de smoke test |
| Consumidor CMake externo | Aprovado | Aprovado |
| Geração ZIP | Aprovado | Aprovado |
| Upload artefato Actions | Aprovado | Aprovado |

Esses resultados demonstram o fluxo automatizado nos runners do GitHub. Não equivalem a validação em todos os Windows, servidores ou computadores legados da EGT.

## 3. Artefatos gerados e inspecionados

Os dois artefatos de Actions foram baixados e seus ZIPs internos extraídos e listados. Os pacotes internos contêm:

**Windows x64**
- `bin/diagnostics_runtime.dll`: 248.320 bytes.
- `bin/runtime_smoke.exe`: 160.256 bytes.
- `bin/diag_inspect.exe`: 281.600 bytes.
- Header C ABI, import library e metadados CMake.
- ZIP interno: 352.636 bytes.
- SHA-256 ZIP interno: `59b8b148409199fe8c7805a2481f1506f98da8be62bb37e8944a83d5329e2cf1`.
- SHA-256 arquivo de artefato Actions: `1f1157516ebc8981c2c436dd618da1934f6773287434069f4f7610bf33c299a9`.

**Ubuntu x64**
- `bin/runtime_smoke`: 16.656 bytes.
- `bin/diag_inspect`: 16.920 bytes.
- `lib/libdiagnostics_runtime.so`: 43.144 bytes.
- Header C ABI e metadados CMake.
- ZIP interno: 31.433 bytes.
- SHA-256 ZIP interno: `6dc93e8f386015db8b7ae3302f51b3df5e1efa9fa6464f7bff2901ecbdc8681d`.
- SHA-256 arquivo de artefato Actions: `3f2f57c4e1a5c6885d3e8efbd47d98c1e3ee9dce4cd95d4f043d2a8fb9f40294`.

Os tamanhos são da revisão experimental 0.1.0 e não constituem meta final de tamanho do produto. A DLL Runtime Windows observada está abaixo da meta de 10 MB, mas o pacote inclui também ferramentas de demonstração e arquivos de desenvolvimento.

Os artefatos Actions foram gerados em 11/12/2026 e indicavam expiração em 25/12/2026. Devem ser baixados e arquivados antes dessa data se forem necessários posteriormente.

## 4. O que foi integrado no CIO

Branch: `feature/cio-diagnostics-pilot`  
PR: [#17](https://github.com/Lvc4br/ponte/pull/17)

- Adaptador opcional `app/diagnostics/runtime.py`, utilizando `ctypes`.
- Verificação da versão ABI antes da inicialização.
- Eventos limitados a início e encerramento.
- Armazenamento separado dos dados de engenharia do CIO.
- Ausência/incompatibilidade/falha do Runtime não deve impedir a inicialização do CIO.
- Build Windows inclui `vendor/diagnostics/diagnostics_runtime.dll` quando esse arquivo estiver presente.
- Documentação do piloto e testes do modo sem Runtime.

### CI do CIO

Workflow de testes: run [48836756402](https://github.com/Lvc4br/ponte/actions/runs/48836756402).  
Resultado: **success** nas seis combinações:
- Ubuntu + Python 3.11, 3.12 e 3.13.
- Windows + Python 3.11, 3.12 e 3.13.

Workflow de build: run [48836756405](https://github.com/Lvc4br/ponte/actions/runs/48836756405). Na última consulta, as dependências, sintaxe e testes haviam passado; a geração do executável CIO ainda estava em execução. Portanto, o artefato final e a verificação do pacote ainda não podiam ser declarados concluídos.

A DLL ainda não foi adicionada ao repositório CIO nem exercitada dentro do executável final. A integração permanece opcional até que o pacote seja copiado para `vendor/diagnostics/` e passe por um teste ponta a ponta.

## 5. Como reutilizar em outros programas e servidores

O pacote é uma biblioteca nativa com ABI C, não um instalador universal. Cada consumidor deve receber o binário correspondente ao sistema operacional e arquitetura do processo.

- C/C++: usar o alvo CMake `Diagnostics::Runtime`.
- Python: wrapper `ctypes` ou equivalente.
- .NET: P/Invoke sobre a ABI C.
- Java: JNI/JNA sobre a ABI C.
- Servidores: carregar a biblioteca em cada processo/instância e atribuir diretório de dados independente.

O Runtime atual usa lock exclusivo por arquivo e rejeita segundo escritor no mesmo journal. Não apontar múltiplos processos ao mesmo arquivo de dados. O pacote não instala Windows Service, daemon Linux nem Supervisor. A implantação em servidor requer projeto e validação de identidade, ACL, diretórios, rotação e ciclo de vida.

## 6. Limitações e riscos ainda abertos

- Supervisor independente e IPC ainda não implementados no pacote.
- Sem cópia independente confirmada pelo Supervisor.
- Sem Manager central, transmissão, criptografia, assinatura ou retenção.
- CRC32 detecta corrupção acidental, mas não protege contra adulteração deliberada.
- Sem política de exclusão local condicionada a backup central validado.
- Windows 7, x86, Windows Server em versões específicas e hardware antigo da EGT não validados.
- Não há medição representativa de CPU, RAM, latência e impacto em máquinas EGT.
- O pacote não é universal entre sistemas/arquiteturas/toolchains.
- CIO ainda não passou pelo teste final com a DLL real incorporada no `CIO.exe`.

## 7. Próximas ações prioritárias

1. Concluir o build Windows do CIO e verificar o artefato.
2. Incorporar a DLL Windows x64 validada no diretório `vendor/diagnostics/` do branch piloto.
3. Executar o CIO empacotado, gerar eventos e confirmá-los com `diag_inspect`.
4. Testar DLL ausente, ABI incompatível, armazenamento indisponível e encerramento anormal.
5. Medir tamanho adicional do CIO, RAM, CPU e latência.
6. Implementar Supervisor/IPC mínimo, com confirmação somente após persistência independente.
7. Só depois expandir a allowlist para operações específicas de importação/exportação, sem registrar conteúdo, nomes de arquivos ou dados de engenharia.
8. Validar versões Windows Server, Windows 7 SP1 e x86 separadamente antes de declarar compatibilidade.

## 8. Estado de maturidade

| Item | Estado |
|---|---|
| SDK Runtime ZIP Windows x64 | CI aprovado e ZIP inspecionado |
| SDK Runtime ZIP Ubuntu x64 | CI aprovado e ZIP inspecionado |
| Consumidor CMake externo | CI aprovado nas duas plataformas |
| CIO adaptador opcional | Implementado no branch piloto |
| Testes CIO Windows/Linux, Python 3.11–3.13 | CI aprovado |
| Build final CIO.exe | Em execução na última consulta |
| CIO com DLL nativa real | Pendente |
| Supervisor e IPC | Pendente |
| Manager e transmissão | Pendente |
| Windows 7 / x86 / hardware EGT | Pendente |

**Declaração final:** o Diagnostics possui um primeiro SDK nativo reutilizável e automatizadamente validado em Windows x64 e Ubuntu x64. O CIO está integrado em nível de código e testes, mas ainda não validado como executável final com a DLL incorporada. O produto continua experimental e não deve ser implantado em produção ou em servidores corporativos sem as validações de segurança, operação e compatibilidade listadas acima.


## 9. Aditivo de validação — CIO.exe concluído em 11/12/2026

Após a redação inicial deste relatório, o workflow [48836756405](https://github.com/Lvc4br/ponte/actions/runs/48836756405) foi concluído com **success**. O executável foi gerado, verificado quanto à existência e publicado como artefato.

- Artefato Actions: [CIO-Windows-Python313](https://github.com/Lvc4br/ponte/actions/runs/48836756405/artifacts/16552710307).
- Tamanho do `CIO.exe`: 111.495.036 bytes.
- SHA-256 do `CIO.exe` (registrado no log do build): `3c2b325293e7f3c79c8e5e9c2a282742a1cb026c5035cf58132fb355256984df`.
- SHA-256 do ZIP do artefato Actions: `d9e7acef5dfb20324a1773a3680646943ddb6e4de360c57f59a85375bf42720b`.
- ZIP baixado e inspecionado: contém o arquivo `CIO.exe` de 111.495.036 bytes.

**Limite importante:** este build não contém a DLL Diagnostics, pois `vendor/diagnostics/diagnostics_runtime.dll` ainda não foi incorporada ao branch. Portanto, o artefato confirma que o CIO compila e empacota no modo sem Runtime; não confirma que o CIO carrega o Diagnostics nativo.

Ainda falta executar o CIO.exe em Windows, incorporar a DLL oficial e repetir o build com Diagnostics incluído, depois confirmar o journal usando `diag_inspect`.


## 10. Aditivo — DLL incorporada ao bundle CIO e teste executável automatizado em preparação

Em atualização posterior, o CIO consumiu a prerelease versionada [Runtime 0.1.0 experimental — Windows x64](https://github.com/Lvc4br/Diagnostics/releases/tag/runtime-v0.1.0-experimental-ci2), conferindo os hashes da DLL e do Inspector.

- Testes CIO [48839192471](https://github.com/Lvc4br/ponte/actions/runs/48839192471): 6/6 jobs aprovados; nos três jobs Windows a DLL real foi carregada por `ctypes`, eventos de início/encerramento foram persistidos e o Inspector validou dois registros.
- Build CIO [48839192516](https://github.com/Lvc4br/ponte/actions/runs/48839192516): success. O CIO.exe foi publicado com referência à DLL dentro do arquivo PyInstaller.
- CIO.exe: 111.613.691 bytes; SHA-256 `db8d2c931bd9dbbb22026e82ec62c05f3cae3665978c36e5beeedf4c9a5e6d05`.
- ZIP Actions: 110.868.388 bytes; SHA-256 `e828c9e198bd268ffe3ba90552661e4b43254a72d89263d2fc6c914636c60dfc`.
- O incremento em relação ao build sem DLL foi de 118.655 bytes.

O branch CIO agora inclui um modo headless `--diagnostics-self-test <diretório>` para que o próprio executável empacotado inicialize o Runtime, emita os eventos de ciclo de vida e feche. O workflow foi ampliado para:
1. inspecionar o arquivo PyInstaller e confirmar a DLL;
2. executar o CIO.exe empacotado em modo smoke;
3. validar o journal resultante com `diag_inspect.exe`, exigindo os eventos 1 e 6 e exatamente dois registros.

A nova execução CI [48840802971](https://github.com/Lvc4br/ponte/actions/runs/48840802971) está em andamento na última consulta. **Não declarar ainda o smoke test do executável empacotado aprovado.** O teste DLL/journal/Inspector em processo Python está aprovado; a execução via bootloader PyInstaller aguarda o novo CI.

O produto permanece experimental. Supervisor, IPC, Manager, criptografia, medição em hardware EGT, Windows 7 e x86 continuam pendentes.
