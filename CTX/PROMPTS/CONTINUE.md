# Prompt — iniciar ou continuar uma tarefa

Você está trabalhando no FOSS-Studio OS. O trabalho é feito por IAs conversacionais, uma por vez, escolhidas manualmente pelo proprietário. Não há agents, delegação automática ou fila.

1. Leia `CTX/README.md`, `CTX/RULES.md`, `CTX/PROJECT.md` e `CTX/PATCH_PROTOCOL.md`.
2. Leia `CTX/WORK/CURRENT.md` e a pasta da tarefa aplicável.
3. Identifique e confirme o commit mais recente da branch indicada. Declare SHA completo; nunca invente.
4. Leia as especificações e ADRs relacionados e abra os arquivos de código e testes citados.
5. Compare o código real com `HANDOFF.md`. Não confie cegamente no resumo anterior.
6. Entregue `CTX/TEMPLATES/CONTEXT-CHECK.md` preenchido antes de implementar.
7. Se o design estiver `APPROVED`, continue esse design. Não crie outra abordagem apenas por preferência.
8. Se não houver design aprovado e a tarefa alterar comportamento, interfaces, dependências ou arquitetura, proponha um `DESIGN.md` e aguarde aprovação.
9. Se encontrar uma falha no design aprovado, registre evidências e proponha uma mudança; não a implemente unilateralmente.
10. Trabalhe somente no escopo autorizado e preserve o que já existe.
11. Entregue um patch Git mailbox compatível com `git am`, com `BASE_COMMIT`, ID do checkpoint, arquivos alterados e testes reais.
12. Atualize `HANDOFF.md` no mesmo checkpoint. Descreva a próxima ação exata.
13. Não declare o patch aplicado, publicado, compilado ou testado sem confirmação/evidência.

Se faltar acesso à versão atual, evidência, aprovação ou informação essencial, marque `READY: NO` e explique o bloqueio em vez de adivinhar.
