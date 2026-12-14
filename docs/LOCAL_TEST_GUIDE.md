# Diagnostics — kit de teste local (Windows x64)

Este pacote permite executar os testes nativos do Diagnostics em um PC Windows sem instalar Visual Studio, CMake, compilador ou Python. Os executáveis foram compilados no GitHub Actions e o pacote é destinado a teste técnico, não a implantação.

## Requisitos

- Windows 10 ou 11 de 64 bits.
- VS Code (opcional; recomendado para abrir a pasta e usar o terminal).
- Nenhum privilégio de administrador é necessário para executar os testes.
- Não executar em diretórios corporativos com dados reais: os testes criam e removem somente subpastas dentro da pasta de resultados do kit.

## Executar pelo VS Code

1. Baixe o artefato diagnostics-local-test-kit-windows-x64 na execução do workflow Runtime native POC.
2. Extraia o ZIP para uma pasta local, por exemplo C:\Diagnostics-Test.
3. Opcional, confira os hashes SHA-256 listados em SHA256SUMS.txt. O próprio test-local.ps1 faz essa verificação antes de executar qualquer binário.
4. Abra essa pasta no VS Code (File > Open Folder).
5. Abra Terminal > New Terminal e selecione PowerShell.
6. Execute:

       powershell -NoProfile -ExecutionPolicy Bypass -File .\test-local.ps1

7. Aguarde o término. O script retorna código 0 se todos os testes passarem e 1 se algum teste falhar.
8. Abra test-results\<data-hora>\REPORT.txt e summary.json. Cada teste também possui um arquivo .log.

## O que é testado

| Teste | O que verifica |
|---|---|
| IPC crypto | Vetores HMAC-SHA-256 e HKDF-SHA-256, RNG CNG, limites e comparação constante |
| Bootstrap | Entrega do segredo por Named Pipe local com ACL e PID do filho verificado; sem segredo em argv/variáveis/arquivo; contenção por Job Object |
| Runtime | Inicialização, allowlist, persistência, flush, reabertura e rejeição de journal com cauda incompleta |
| Inspector | Detecta o journal propositalmente danificado e confirma que não o altera |
| Supervisor | Named Pipe local, validação do cliente e cópia persistida independente |
| Replay E2E | Reinício do Supervisor e Runtime, replay do evento pendente e validação da sequência no journal |

## Limitações importantes

- Kit Windows x64. Não representa validação Windows 7, x86, Windows Server ou hardware EGT.
- O protocolo Runtime–Supervisor em uso continua v2 com SID + CRC32; o módulo CNG e o bootstrap são experimentos isolados, ainda não são autenticação criptográfica integrada às mensagens do protocolo.
- Os testes não simulam queda física de energia nem comprovam durabilidade em todos os sistemas de arquivos.
- O teste de replay usa encerramento controlado do processo Supervisor, não falha elétrica.
- Não instalar como serviço, não integrar a aplicações reais e não usar dados de obras.
- Se algum antivírus ou política corporativa bloquear a execução, não desative a proteção; envie o log para análise técnica.

## Recompilar a partir do código-fonte (opcional)

Para compilar localmente, é necessário CMake e um toolchain C++ compatível com o gerador escolhido (por exemplo, Visual Studio Build Tools com C++). O kit pré-compilado existe justamente para permitir o primeiro teste sem exigir essas ferramentas.
