# Recuperação após cauda danificada — política experimental

**Status:** proposta para o POC; não aprovada como contrato final do Runtime.

## Princípio

Uma cauda incompleta nunca deve ser sobrescrita, removida ou ignorada silenciosamente. O processo deve preservar a evidência original, recuperar somente o prefixo validado e continuar em um novo segmento. A recuperação não deve declarar que o evento parcial foi concluído nem inferir sua causa.

## Fluxo proposto

1. **Detectar:** interromper a leitura no primeiro frame/registro inválido, incompleto, fora de sequência ou com integridade inválida.
2. **Conter:** impedir novos append no segmento danificado. Não tentar continuar escrevendo depois da cauda, pois os leitores atuais param no primeiro registro inválido.
3. **Preservar:** fechar handles e mover o segmento para uma área de quarentena no mesmo volume, com nome único e sem sobrescrever itens existentes. A operação deve falhar fechada se o destino já existir ou se a movimentação não puder ser confirmada.
4. **Validar prefixo:** registrar quantos eventos completos foram recuperados, último número de sequência confiável, offset da primeira falha e tamanho original. Não descartar os bytes posteriores.
5. **Abrir novo segmento:** criar um segmento novo com identificador próprio e sequência global iniciada após a última sequência comprovadamente válida. Não reutilizar nem renumerar ocorrências antigas.
6. **Registrar recuperação:** emitir evento técnico de recuperação no novo segmento, com referência opaca ao segmento em quarentena, último sequence confiável, posição da falha e estado de proteção. O evento deve distinguir fatos observados de causa desconhecida.
7. **Confirmar persistência:** só considerar o novo segmento ativo depois de gravar e confirmar a persistência de seu cabeçalho/manifesto e primeiro registro, conforme semântica durável validada para a plataforma.
8. **Auditar:** manter relação entre segmento anterior, quarentena, novo segmento e ocorrência. A limpeza da quarentena fica fora desta etapa e exige política de retenção separada.

## Regras de segurança e consistência

- Nunca truncar o arquivo original para remover a cauda.
- Nunca anexar novos eventos atrás de uma cauda que o leitor não consegue atravessar.
- Nunca afirmar que um evento parcial foi persistido ou recuperado.
- Nunca atribuir causa raiz sem evidência independente.
- Se quarentena, novo segmento, manifesto ou sincronização falhar, manter estado **DEGRADED/CRITICAL** e preservar os arquivos existentes; não confirmar recuperação.
- Recuperação deve ser idempotente: reiniciar durante qualquer etapa não pode sobrescrever a evidência nem criar dois segmentos ativos conflitantes.
- A sequência global deve continuar monotônica. IDs de segmento e ocorrências devem ser independentes da sequência local.
- Em uso multiprocesso, a rotação precisa ocorrer sob coordenação exclusiva do escritor/Supervisor; um processo não pode continuar escrevendo no segmento antigo.

## Testes de aceitação antes de incorporar ao Runtime

1. Para binário e JSONL, criar um prefixo válido seguido de uma cauda parcial; detectar a cauda e preservar o arquivo original byte a byte em quarentena.
2. Criar novo segmento e validar que ele aceita o próximo número de sequência global sem exigir sequência 1.
3. Confirmar que o prefixo anterior continua recuperável e que o novo segmento contém apenas os novos eventos.
4. Injetar falhas entre fechar, mover para quarentena, criar manifesto, criar segmento e sincronizar; reiniciar e confirmar comportamento idempotente.
5. Simular destino de quarentena já existente, falta de espaço, falha de rename/move, falha de escrita e falha de sync; nenhum caso pode confirmar recuperação indevidamente.
6. Com dois escritores, provar que nenhum processo escreve no segmento antigo após a rotação.
7. Verificar que a evidência original permanece disponível e que o Manager consegue correlacionar segmento danificado, segmento novo e ocorrência.

## Limites

Rename/move atômico e durabilidade de diretório variam por sistema operacional e filesystem. O teste em runners Linux/Windows não substitui ensaios em Windows 7 SP1, x86, SMB, hardware antigo, disco cheio real ou perda de energia. A implementação final deve validar as garantias específicas de cada plataforma.

## Decisões ainda abertas

- Formato e versão do manifesto de segmento.
- Estratégia de ID de segmento e representação da sequência global.
- Diretório/ACL da quarentena e política de retenção.
- Coordenação com Supervisor e múltiplos processos.
- Como o Manager confirma recebimento e backup da evidência em quarentena.
- Se a recuperação automática pode ocorrer em qualquer severidade ou exige intervenção técnica em estados CRITICAL/UNKNOWN.