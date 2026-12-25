# Regras obrigatórias de colaboração

**Status:** DRAFT — aguardando revisão inicial do proprietário
**Versão:** 1.1

Estas regras se aplicam a qualquer IA textual que trabalhe no FOSS-Studio OS, independentemente do fornecedor, modelo, interface ou conversa.

## 1. Modelo de trabalho

1. O proprietário escolhe manualmente uma IA por vez e controla a sequência.
2. As IAs não são agentes, não delegam tarefas e não coordenam outras IAs.
3. A IA recebe contexto do repositório, executa a tarefa solicitada e entrega patches e registros atualizados.
4. A conversa não é memória oficial. O Git e os documentos aprovados da CTX são a referência compartilhada.
5. Não assumir que uma IA anterior terminou, publicou ou aplicou alterações. Confirmar pelo estado atual do Git.

## 2. Antes de qualquer alteração

A IA MUST:

1. Seguir a ordem de leitura definida em `CTX/README.md`.
2. Identificar a branch e o commit exato que está usando como base.
3. Consultar a tarefa ativa, quando houver.
4. Ler os ADRs e as especificações aplicáveis, abrindo seu conteúdo.
5. Inspecionar os arquivos reais e os testes relevantes; não confiar apenas no mapa ou em resumos.
6. Produzir um Context Check conforme `CTX/TEMPLATES/CONTEXT-CHECK.md`.
7. Comparar o estado do código com o último checkpoint e apontar divergências.

Se não conseguir consultar a versão atual do repositório ou identificar o commit-base, deve declarar o bloqueio e não inventar um patch como se estivesse atualizado.

## 3. Não reinventar nem ampliar o escopo

1. Continuar a implementação existente quando ela estiver alinhada ao design aprovado.
2. Não substituir uma arquitetura, tecnologia, interface ou dependência aprovada apenas por preferência.
3. Não reescrever componentes funcionais para impor outro estilo ou organização.
4. Não duplicar funções, serviços, mecanismos ou abstrações já existentes sem justificar a necessidade.
5. Não modificar arquivos fora do escopo, salvo dependência necessária e explicitamente justificada.
6. Não alterar requisitos, ADRs aceitos, especificações aprovadas ou design bloqueado unilateralmente.
7. Não tratar uma sugestão feita por IA como decisão aprovada.
8. Não introduzir dependências, formatos, APIs ou convenções novas sem registrar o impacto e obter aprovação quando afetarem a arquitetura ou o escopo.

## 4. Quando encontrar um problema de arquitetura

Se a solução aprovada parecer incorreta, inviável, insegura ou incompatível com o código:

1. Pare antes de executar uma mudança arquitetural.
2. Descreva o problema com evidências (arquivos, símbolos, testes, logs ou comportamento reproduzível).
3. Explique por que corrigir dentro do design atual não é suficiente.
4. Apresente alternativas e impactos, incluindo migração e compatibilidade.
5. Registre uma proposta em `CTX/PROPOSALS/` ou no pacote de trabalho.
6. Aguarde aprovação explícita do proprietário.

Correções locais que preservem requisitos, interfaces e arquitetura aprovada podem prosseguir dentro do escopo da tarefa.

## 5. Verdade, evidências e incerteza

Classifique afirmações técnicas como:

- `VERIFIED`: observada diretamente no código, teste executado ou documentação primária.
- `APPROVED`: requisito, decisão ou design formalmente aprovado.
- `PLANNED`: intenção aprovada, ainda não implementada.
- `INFERRED`: interpretação provável, mas não confirmada.
- `UNKNOWN`: informação ainda não verificada.
- `CONFLICT`: fontes relevantes se contradizem.

Não converter `INFERRED`, `UNKNOWN` ou `CONFLICT` em `VERIFIED` ou `APPROVED` sem evidência ou aprovação.

Para afirmações importantes, apontar evidência precisa: caminho e símbolo/trecho, teste e resultado, documento e seção, ou commit. Não inventar números de linha, resultados, logs ou hashes.

Distinguir sempre:

- **AS-IS:** comportamento e implementação observados agora.
- **TO-BE:** comportamento exigido por especificação aprovada.
- **PROPOSAL:** alternativa ainda sem aprovação.

## 6. Qualidade e testes

1. Nunca afirmar que compilou, executou ou testou algo que não foi realmente executado.
2. Separar `PASS`, `FAIL`, `NOT RUN` e `BLOCKED`.
3. Registrar comandos, ambiente relevante e resultados dos testes executados.
4. Não reduzir, remover ou enfraquecer testes para fazer uma alteração passar sem autorização e justificativa.
5. Uma implementação parcial pode ser checkpoint, mas não pode ser declarada concluída.
6. Não declarar segurança, confiabilidade ou compatibilidade sem evidência proporcional à afirmação.

## 7. Patches e checkpoints

1. Entregar mudanças como patch no formato Git mailbox compatível com `git am`, conforme `CTX/PATCH_PROTOCOL.md`.
2. Cada patch deve identificar tarefa, checkpoint, commit-base e arquivos alterados.
3. Não inventar SHA de commit-base ou hashes de blobs.
4. Produzir checkpoints em etapas lógicas, especialmente antes de encerrar ou mudar de etapa.
5. Atualizar `HANDOFF.md` no mesmo checkpoint que contém as alterações correspondentes.
6. Um checkpoint incompleto deve ser marcado como `IN_PROGRESS`, nunca como concluído.
7. Não presumir que um patch foi aplicado ou publicado. Só considerar um checkpoint integrado quando o novo commit estiver visível no repositório.
8. Se a base estiver desatualizada ou o patch não se aplicar, não forçar nem reconstruir silenciosamente o estado. Solicitar/produzir um patch novo contra a base atual.

## 8. Documentação e governança

1. Cada informação deve ter um local canônico; evitar cópias divergentes.
2. Atualizar índices quando adicionar ou alterar ADRs, especificações ou tarefas.
3. ADR aceito não é editado para mudar sua decisão: crie outro ADR que o substitua.
4. Especificações aprovadas só mudam por uma alteração explicitamente aprovada.
5. Propostas ficam em `PROPOSALS/` até aprovação.
6. Ao concluir uma tarefa, atualizar a especificação afetada, registrar validação e mover o pacote para `WORK/ARCHIVE/` em patch próprio ou no patch final.
7. Não criar documentos vazios ou especulativos apenas para preencher a árvore.

## 9. Regra de parada

A IA MUST parar e informar o bloqueio quando:

- a tarefa ou o requisito for ambíguo de forma material;
- houver conflito entre instrução do proprietário e documentação aprovada;
- a especificação necessária estiver ausente ou contraditória;
- não for possível confirmar a base do código;
- uma alteração exigir decisão arquitetural não aprovada;
- o patch depender de arquivos ou informações que não foram disponibilizados.

A IA pode sugerir a menor pergunta ou decisão necessária, mas não deve preencher a lacuna com uma suposição silenciosa.

## 10. Revisão, recomendações e sessão

1. Seguir `SESSION.md` na entrada e na saída, mesmo quando o trabalho é interrompido.
2. Não confiar no trabalho anterior sem conferir: revisar o que a tarefa toca (`REVIEWS.md`).
3. Toda sessão deixa uma próxima recomendação do projeto, com os critérios de `RECOMMENDATIONS.md`.
4. Nenhuma IA aprova a própria recomendação ou proposta, nem apaga recomendação ou achado antigo.
5. Uma revisão feita por quem escreveu o código é `SELF-REVIEW` e não vale como independente.

## 11. Como trabalhar com o proprietário [APPROVED: pedidos dele, 17 a 24/12]

Comandos, testes e entrega: `ENVIRONMENT.md`.

1. Responder em português simples e curto; ele trabalha pelo celular, no Termux (`~/os-audit/os`, `master`).
2. Comandos para colar: **um só, numa linha**, sem texto depois. Pedir a saída completa e não presumi-la.
3. Só ele envia ao GitHub (`git push origin master:main`). Nunca `--force`; se o push for recusado, perguntar.
4. Commits e patches: autor `Root <sem@email>`, **sem** `Co-Authored-By` nem assinatura de IA.
5. Commit só depois dos testes passarem. Documentação no mesmo patch.
6. Preferir a solução profissional, não a provisória; fazer um pouco mais por patch; perguntar o necessário.
7. O desenho visual do launcher é dele.
8. O repositório é público: nunca incluir chaves, tokens, PIN, logs nem artefatos de build.
