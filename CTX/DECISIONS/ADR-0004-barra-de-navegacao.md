# ADR-0004 — Navegação por botões, em um systemui mínimo

**Estado:** ACCEPTED (proprietário, 29/12: "botoes por enquanto", à pergunta barra ou gestos da R-008)

**Decisão:** barra com Voltar e Início, serviço próprio (uid 1007). O DDS reserva a faixa de baixo. Voltar é a tecla
158 entregue ao app; Início é `OPEN` de uid 0 no `appsd`.

**Consequências:** gestos ficam para depois e pedem nova decisão. O que Voltar faz é de cada app.
