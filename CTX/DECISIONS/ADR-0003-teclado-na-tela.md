# ADR-0003 — Teclado na tela como serviço, texto pelo DDS

**Estado:** ACCEPTED (proprietário, 28/12: "certo, fazer até etapa 2 de uma vez", sobre a P-002)

**Decisão:** o teclado é um serviço próprio (uid 1008, faixa 400). O app declara o campo em foco ao DDS; o DDS decide
quando o teclado aparece, entrega o texto só ao campo da frente e informa a altura coberta. O texto vai como um
codepoint Unicode por mensagem (o app monta o UTF-8).

**Consequências:** nenhum app lê o que se digita em outro; só o uid 1008 digita. Um só teclado; trocar de teclado
pediria nova decisão. Mensagens em `docs/protocolo-dds.md`, "Texto e teclado na tela".
