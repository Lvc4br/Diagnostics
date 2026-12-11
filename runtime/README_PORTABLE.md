# Diagnostics Runtime — pacote portátil experimental

Este ZIP contém a biblioteca Runtime, o header C ABI, o exemplo C, o utilitário
Inspector e este guia. É uma compilação experimental para avaliação técnica,
não uma versão de produção.

## Conteúdo

- `bin/diagnostics_runtime.dll` (Windows) ou `lib/libdiagnostics_runtime.so` (Linux).
- `bin/runtime_smoke.exe`: aplicação de demonstração que inicializa o Runtime,
  rejeita entradas inválidas e um segundo escritor, emite um evento, confirma
  persistência, encerra, reabre e verifica a recuperação.
- `bin/diag_inspect.exe`: leitura e validação do journal, sem modificá-lo.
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

## Limitações e avisos

- ABI e formato de journal continuam experimentais e podem mudar antes da beta.
- A implementação ainda não integra o Supervisor nem o Manager.
- CRC32 detecta corrupção acidental; não é criptografia nem proteção contra adulteração deliberada.
- Um journal danificado é recusado e preservado; a rotação/quarentena automatizada ainda não está integrada ao Runtime.
- Não há transmissão, criptografia de pacotes, assinatura digital ou política de retenção.
- O pacote Windows é x64 nesta matriz. Windows 7, x86 e PCs antigos não foram validados.
- O pacote Ubuntu é para CI/demonstração, não uma distribuição Linux universal.
- O smoke test demonstra o fluxo básico; não substitui testes de carga, disco cheio, queda de energia ou instalação em hardware representativo.
- O Runtime não reinicia, encerra, corrige nem controla a aplicação hospedeira.

Nunca use este protótipo para dados pessoais, credenciais, documentos, planilhas ou conteúdo de engenharia.
