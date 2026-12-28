# P-001 — Ferramenta para criar apps (o "Xcode" do FOSS-Studio OS)

**Decisão do proprietário:** PENDING. Proposta em discussão: **não autoriza implementação**.
**Aberta em:** 27/12, a pedido do proprietário ("bora começar a fazer o nosso xcode"), com o pedido de registrar
aqui o que for discutido.

## O que existe (`VERIFIED` no repositório, só por leitura)

- `sdk/app/`: formato `.app`, assinatura, `keygen`, `pack`, `install` (ver `docs/formato-app.md`).
- `sdk/Root-IDE/src/RootIDE.py`: IDE em Python/Tkinter (cerca de 4200 linhas) com editor, abas, projeto, terminal,
  build e emulador. Gera e analisa **Java** (`.java`, erros do `javac`, `app.xml`).
- `sdk/tools/newapp`: cria um projeto **Java** sobre um `framework.*`.
- `system/framework/cpp/`: componentes de interface em C++ com interface C. Não verificado se compilam ou se o
  sistema atual os usa (H-003).
- Apps atuais (`system/demoapp`, `system/launcher`): C++ direto sobre o cliente do DDS (`system/dds/client.h`).

## Problema

O sistema atual não tem Java (`CTX/PROJECT.md`), então o Root-IDE e o `newapp` geram apps que, pelo que foi lido,
não rodam nele. Não há um kit de interface pronto para quem for criar um app.

## A decidir (proprietário)

1. ~~Onde a ferramenta roda~~: **dentro do próprio OS** (proprietário, 27/12).
2. Linguagem dos apps.
3. O que fazer com o Root-IDE: aproveitar, ou começar de novo.
4. Primeiro resultado que conta como pronto.
5. Tem editor visual de telas?

## Como continuar

Perguntar ao proprietário um item de "A decidir" por vez, começando pelo 1, e anotar a resposta abaixo. Antes de
propor uma solução, ler `sdk/Root-IDE/src/RootIDE.py` por inteiro (só foi lido em parte), `system/dds/client.h`,
`system/launcher/` e `docs/formato-app.md`. Só vira tarefa quando o proprietário aprovar.

## Registro da discussão

- 27/12 — proposta aberta. Perguntado: onde a ferramenta roda (computador, celular ou dentro do OS). Sem resposta.
- 27/12 — proprietário: "o xcode roda no OS".

## O que isso exige (análise da IA, a confirmar; nada disto existe hoje)

- No sistema: teclado na tela, navegação (R-008), campo e editor de texto, lista e escolha de arquivos.
- Para os apps: um kit de interface, usado pela própria ferramenta.
- Para gerar o app no aparelho: um compilador ou interpretador na imagem, conforme a linguagem (item 2); empacotar,
  assinar e instalar já têm código em `sdk/app`.
- Dados que sobrevivam ao desligar (hoje não há partição de dados nem desligamento tratado).
