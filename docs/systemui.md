# systemui (mínimo): a barra de navegação

Serviço `system/systemui`, uid 1007, janela na faixa 450. Decisão: `CTX/DECISIONS/ADR-0004-barra-de-navegacao.md`.

- A barra ocupa 1/16 da altura, embaixo. O DDS informa aos demais uma tela sem essa faixa (`WELCOME`), então apps e
  teclado ficam acima dela.
- **Voltar:** `NAV_BACK` ao DDS, que manda `KEY` 158 (descer e soltar) ao campo de texto em foco ou ao app da frente.
  Cada app decide o que fazer; app que ignora a tecla não muda.
- **Início:** `OPEN` de uid 0 ao `appsd`, aceito só de uid de sistema, abre o launcher.
- Tocar na barra não muda o foco.

Se o serviço não subir, a faixa fica preta.

Falta: barra de estado, avisos, gestos, desenho final (do proprietário).
