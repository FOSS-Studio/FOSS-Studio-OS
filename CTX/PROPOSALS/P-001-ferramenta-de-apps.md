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
2. ~~Linguagem dos apps~~: **C/C++** (proprietário, 27/12).
3. O que fazer com o Root-IDE: aproveitar, ou começar de novo.
4. Primeiro resultado que conta como pronto.
5. ~~Tem editor visual de telas?~~ Sim: a programação é visual (ver "Visão do proprietário").

## Decisões de 28/12 (proprietário)

- Item 3: o Root-IDE é descarte; começar do zero.
- Deve ser fácil fazer apps bonitos (referência: iOS).
- Primeiro o necessário antes da IDE, como o teclado (P-002).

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
- 27/12 — a IA listou linguagens (Lua, Luau, JavaScript, MicroPython, Wren, Squirrel, RootC) e recomendou Luau.
  RootC fica de fora por agora: compilador fora do repositório e congelado. O proprietário escolheu C/C++.

## Visão do proprietário (27/12)

- A IDE é simples: até um leigo consegue fazer apps.
- Programa-se visualmente, **sem limitar**: deve dar para criar qualquer coisa visualmente, inclusive banco de dados.
- Os apps são em C/C++.

## Forma inicial (proposta da IA, não aprovada)

- Três editores visuais: **Telas** (arrastar componentes), **Lógica** (ligar ações a eventos) e **Dados** (tabelas e
  campos).
- O projeto visual é a fonte; a IDE gera o código a partir dele. Um bloco de código permite escrever o que o visual
  não cobrir.
- `A CONFIRMAR`: gerar C (não C++) sobre uma interface C do kit, compilando no aparelho com o TCC, que é pequeno.
  C++ escrito à mão exigiria um compilador grande (Clang). TCC com o nosso sistema em ARM64 não foi testado.
- Banco de dados: SQLite (não está na imagem).
- 01/01 — proprietário: partir para a IDE; apps **só em C, com TCC** (substitui "C/C++" no item 2), cumprindo as
  licenças. Aprovada só a prova: `tools/tcc.sh` e `docs/tcc.md` (patch 0185). O item 4 ("primeiro resultado") segue
  sem resposta explícita.

## Onde a discussão está (01/01, depois do patch 0185)

**Decidido pelo proprietário** (não autoriza implementação):

- Um nível só, sem modo básico e avançado ("nao concordo com dois niveis").
- Telas montadas em pilhas, como no SwiftUI: vertical, horizontal e sobreposta ("sim, pilhas").
- Tem de dar para montar na ferramenta formato de arquivo, simulador, algoritmos próprios e banco de dados.

**Proposto pela IA, sem aprovação:** lógica como lista de passos ("Quando... faça...") que é uma linguagem completa
(tipos, estruturas, laços, ações próprias, bits e arquivos); fórmulas para cálculos; telas geradas a partir dos
dados; passo em C; depuração passo a passo; SQLite (testar com o TCC); componente de desenho com posição livre para
jogos e simuladores. Conferir se o kit atual já tem as pilhas.

**Outros jeitos vistos na pesquisa:** blocos de encaixar, nós e fios, regras soltas, programar por demonstração.

**Próxima pergunta:** a lógica é a lista de passos?

**Depois (01/01):** decidido: fórmula digitada na lógica; primeira versão com teclado de fórmula, sugestões por tipo,
lacunas (o app roda incompleto), extrair ação e desfazer; valores ao vivo ficam para depois. Referência:
TouchDevelop. **Próxima pergunta (substitui a acima):** qual app a primeira versão precisa criar: lista de
contatos (recomendado), calculadora ou simulador.

**Tela da IDE (01/01), decidido pelo proprietário** sobre um esboço mantido fora do repositório (não autoriza
implementação):

- Componentes numa paleta lateral, como no Sketchware, que recolhe ("eu voto no do sketchware mas de recolher").
- Itens da paleta baixos; aprovou o esboço com 32 px. Toque em aparelho não testado.
- O item vai para a tela tocando (entra abaixo do selecionado) ou arrastando ("os dois").
- Propriedades num painel embaixo, ao tocar num item.
- Na Lógica, sugestões maiores, como no TouchDevelop.

Continua em aberto o app da primeira versão.
