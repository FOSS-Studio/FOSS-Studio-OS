# P-002 — Teclado na tela

**Decisão do proprietário:** APPROVED em 28/12 ("certo, fazer até etapa 2 de uma vez"). Virou `ADR-0003` e `FSOS-004`.

- **Problema:** não há como digitar no sistema; a IDE (P-001) e os apps precisam disso antes.
- **Estado anterior:** uid 1008 e faixa 400 reservados; `KEY` só leva código evdev.
- **Proposta:** serviço `system/teclado`; texto por codepoint; o app diz quando há campo em foco.
- **Alternativas:** teclado dentro da libdds de cada app (repete o desenho e cada app escreve o seu); mandar `KEY`
  (sem acento).
- **Etapas:** 1) DDS; 2) teclado; 3) campo reutilizável no kit; 4) acentos. **Aprovadas: 1 e 2.**
- **Compatibilidade:** mensagens novas; app antigo não muda.
