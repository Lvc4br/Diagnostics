# Diagnostics Runtime — pacote portátil experimental

Este ZIP contém a biblioteca Runtime, o header C ABI, o exemplo C, o utilitário
Inspector e este guia. No pacote Windows x64 também inclui o processo independente
Supervisor e a documentação da ponte Runtime → Supervisor. É uma compilação experimental para avaliação técnica,
não uma versão de produção.

## Conteúdo

- `bin/diagnostics_runtime.dll` (Windows) ou `lib/libdiagnostics_runtime.so` (Linux).
- `bin/runtime_smoke.exe`: aplicação de demonstração que inicializa o Runtime,
  rejeita entradas inválidas e um segundo escritor, emite um evento, confirma
  persistência, encerra, reabre e verifica a recuperação.
- `bin/diag_inspect.exe`: leitura e validação do journal, sem modificá-lo.
- `bin/diagnostics_supervisor.exe` (Windows): processo independente que recebe cópias de eventos por Named Pipe local e mantém journal separado.
- `share/Diagnostics/`: guia do Supervisor e contrato da ponte (Windows).
- `include/diagnostics/diagnostics.h`: contrato C ABI experimental.
- `lib/`: biblioteca compartilhada/import library e metadados CMake para consumidores nativos.

## Teste no Windows

1. Extraia o ZIP para uma pasta gravável pelo usuário.
2. Abra o Prompt de Comando nessa pasta.
3. Execute:

   ```bat
   bin\runtime_smoke.exe "%CD%\diagnostics-data"
   ```

4. Verifique o código de saída: zero indica que o roteiro de demonstração terminou.
5. Inspecione os eventos:

   ```bat
   bin\diag_inspect.exe "%CD%\diagnostics-data\events.bin"
   ```

O Runtime mantém o arquivo `events.bin` e o lock lateral `events.bin.lock`
no diretório de dados. Não apague nem substitua esses arquivos enquanto houver
um processo usando o mesmo diretório.

## Supervisor no Windows

O integrador deve iniciar o processo Supervisor separadamente, com nome de pipe local e diretório de dados próprio, e chamar `diag_supervisor_configure` no Runtime após `diag_initialize` e antes do primeiro evento. A API é experimental e Windows-only nesta versão. O Runtime sempre grava no próprio journal primeiro; o worker encaminha depois uma cópia. `diag_flush` confirma apenas a gravação local; consulte `diag_get_status` para saber se o Supervisor confirmou a cópia.

Exemplo de inicialização do processo (use um nome único por instância e um diretório gravável):

```bat
bin\\diagnostics_supervisor.exe "\\\\.\\pipe\\Diagnostics.myapp-unique" "%LOCALAPPDATA%\\MyApp\\Diagnostics\\supervisor"
```

O nome do pipe passado a `diag_supervisor_configure` deve ser exatamente o mesmo. O host é responsável por iniciar e encerrar o processo; o Diagnostics não controla nem reinicia a aplicação hospedeira.

## Limitações e avisos

- ABI, protocolo IPC e formato de journal continuam experimentais e podem mudar antes da beta.
- O Supervisor é incluído apenas no pacote Windows; o pacote Linux é Runtime-only.
- CRC32 detecta corrupção acidental; não é criptografia nem proteção contra adulteração deliberada.
- O bridge usa uma sessão curta por evento. Ainda não há segredo criptográfico/MAC por sessão, replay durável após reinício, anti-replay persistente, deduplicação ou reconciliação completa.
- Um journal danificado é recusado e preservado; a rotação/quarentena automatizada ainda não está integrada ao Runtime.
- Não há transmissão, criptografia de pacotes, assinatura digital ou política de retenção.
- O pacote Windows é x64 nesta matriz. Windows 7, x86 e PCs antigos não foram validados.
- O pacote Ubuntu é para CI/demonstração, não uma distribuição Linux universal.
- O smoke test demonstra o fluxo básico; não substitui testes de carga, disco cheio, queda de energia ou instalação em hardware representativo.
- O Runtime não reinicia, encerra, corrige nem controla a aplicação hospedeira.

Nunca use este protótipo para dados pessoais, credenciais, documentos, planilhas ou conteúdo de engenharia.
