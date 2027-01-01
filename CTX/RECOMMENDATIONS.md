# Recomendações e hipóteses

Registro **único** do que as IAs acham que deveria ser feito ou investigado. Não é plano: o plano aprovado é
`WORK/INDEX.md`. Nada aqui autoriza implementação.

## Regras

- **Antes de criar**, procure por área, palavras e caminhos neste arquivo, inclusive nas encerradas. Se já
  existe, atualize a entrada (linha nova em "Histórico"); não crie cópia.
- IDs `R-nnn` (recomendação) e `H-nnn` (hipótese) nunca são reutilizados nem apagados.
- Estados: `ABERTA` → `APROVADA` (só o proprietário; vira `FSOS-nnn`) → `FEITA` (com commit). Ou
  `REJEITADA`, `OBSOLETA`, `SUBSTITUÍDA por R-nnn`, sempre com o motivo e a evidência. Encerradas descem para
  o fim do arquivo, com o texto preservado.
- **Revalidação:** cada entrada diz em qual commit foi conferida. Antes de usar, rode
  `git log --oneline <conferida>..HEAD -- <caminhos>`. Se houver commits, confira de novo e atualize o SHA.
- Contradição entre entradas vira relação `Conflita com R-nnn` nas duas, até o proprietário escolher.
- A prioridade aqui é **sugerida**. A aprovada só existe em `WORK/INDEX.md`.
- Mudança de arquitetura ou de decisão vira também um documento em `PROPOSALS/`.
- Recomendação genérica ("melhorar a segurança") não entra: diga o quê, onde e como saber que ficou pronto.

## Modelo

```
### R-nnn — Título
Estado · Área · Prioridade sugerida (motivo) · Confiança · Conferida em <sha>
Depende de / Conflita com / Substitui: ...
- Problema:
- Evidência: caminho, símbolo, comando ou relato (dizer qual)
- Por que:
- Benefício:
- Riscos:
- Pré-requisitos (o que vem antes):
- Alternativas:
- Pronto quando:
- Histórico: data — o que mudou
```

## Índice

| ID | Título | Estado | Prioridade sugerida | Depende de |
|---|---|---|---|---|
| R-001 | QEMU dentro do APK | FEITA (`f0395d5`) | alta | FSOS-002 validada no celular |
| R-002 | Escolher a licença do projeto | ABERTA | alta | decisão do proprietário |
| R-003 | Reagir à pressão de memória no appsd | ABERTA | média | — |
| R-004 | Lista explícita do que entra na imagem | ABERTA | média | — |
| R-005 | Testes automáticos no GitHub Actions | ABERTA | média | — |
| R-006 | Desligamento limpo pedido de fora | ABERTA | média | — |
| R-007 | userdata.img, cota e verificador de PIN | ABERTA (partição de dados: FSOS-008) | média | — |
| R-008 | systemui mínimo (barra, voltar, início) | ABERTA (botões feitos: FSOS-005) | média | desenho aprovado |
| R-009 | Medir tela e toque no emulador | ABERTA | média | — |
| R-010 | Binários e artefatos versionados | ABERTA | baixa | — |
| R-011 | Aposentar o estado-do-projeto.md antigo | ABERTA | baixa | FSOS-001 aprovada |
| R-012 | Remover app: encerrar o processo e proteger o sistema | ABERTA | média | — |

## Abertas

### R-002 — Escolher a licença do projeto
ABERTA · Área: governança · alta (bloqueia distribuir e aceitar contribuição) · confiança alta · 7f0523ed7e2f7a05d5fc6928b2a2917ef0b4439b
- Problema: o repositório é público e os arquivos dizem `LicenseRef-FOSSStudio-TBD`; não há `LICENSE`.
- Evidência: `git grep -l LicenseRef-FOSSStudio-TBD` (304 arquivos em `7f0523e`); `docs/estado-do-projeto.md`, seção 8.
- Por que: sem licença, ninguém pode usar ou redistribuir legalmente, o contrário de um projeto FOSS.
- Benefício: distribuir o APK e a imagem; revisar compatibilidade dos terceiros.
- Riscos: a escolha é difícil de mudar depois.
- Pré-requisitos: decisão do proprietário (não é técnica).
- Alternativas: GPL, Apache 2.0, licença dupla (citada antes, sem decisão).
- Pronto quando: `LICENSE` existe e os cabeçalhos apontam para ela.
- Histórico: 24/12 — criada.
  25/12 — o proprietário adiou a decisão; nada foi escolhido no repositório.

### R-003 — Reagir à pressão de memória no appsd
ABERTA · Área: appsd, memória · média (decidido e não feito) · confiança alta na ausência · 7f0523ed7e2f7a05d5fc6928b2a2917ef0b4439b
- Problema: o `appsd` deveria ler `/proc/pressure/memory` e encerrar apps em segundo plano; não há código.
- Evidência: decisão de 01/12 em `docs/estado-do-projeto.md`, seção 9; `docs/appsd.md` (perto da linha 445);
  `grep -rn proc/pressure system/` sem resultado.
- Por que: não há teto global; o pior caso documentado é de 1,5 a 2,4 GiB só em buffers de janela.
- Benefício: o aparelho não trava quando falta memória.
- Riscos: limiar errado mata app que não devia; leitura de PSI no kernel em execução não foi provada.
- Pré-requisitos: proprietário aprovar limiares.
- Alternativas: só os limites por cgroup (já existem no `spawnd`); teto global no DDS (recusado em 01/12).
- Pronto quando: teste com PSI simulado mata na ordem decidida, e uma prova no QEMU.
- Histórico: 24/12 — criada.

### R-004 — Lista explícita do que entra na imagem
ABERTA · Área: build · média · confiança alta · 7f0523ed7e2f7a05d5fc6928b2a2917ef0b4439b
- Problema: `tools/rootfs-noroot.sh` copia toda pasta da raiz menos `sdk output tools ramdisk lost+found`.
- Evidência: o laço no começo do script. `CTX/`, `docs/` e, `android/` (com o APK montado em
  `android/build`) entram na imagem. Visto por leitura; a imagem não foi inspecionada.
- Por que: incha a imagem e leva para o sistema o que é só do repositório; toda pasta nova entra sozinha.
- Benefício: imagem menor e previsível.
- Riscos: esquecer na lista algo que o sistema usa.
- Pré-requisitos: inventariar o que `etc/services` e os apps abrem.
- Alternativas: só acrescentar `CTX docs android` à exclusão (rápido, o problema volta).
- Pronto quando: o rootfs só tem o que está na lista e o `tools/dev.sh test` passa.
- Histórico: 24/12 — criada.

### R-005 — Testes automáticos no GitHub Actions
ABERTA · Área: processo · média · confiança alta · 7f0523ed7e2f7a05d5fc6928b2a2917ef0b4439b
- Problema: os testes só rodam quando alguém lembra, no celular ou na sessão de uma IA.
- Evidência: não existe `.github/`; o histórico já teve commit com teste falhando (`3c7dda6`, contado em
  `docs/estado-do-projeto.md`; o hash não existe no repositório público, é só o relato).
- Por que: várias IAs mexendo em sequência precisam de um juiz que não seja a palavra da anterior.
- Benefício: cada push mostra o que quebrou; dá para montar o APK com as ferramentas oficiais.
- Riscos: enviar `.github/workflows` exige token com permissão `workflow`; o runner não é o aparelho.
- Pré-requisitos: nenhum técnico.
- Alternativas: gancho local de `pre-push` (não vale para quem não o instalou).
- Pronto quando: um push roda as suítes de `STATE.md` e fica verde.
- Histórico: 24/12 — criada.

### R-006 — Desligamento limpo pedido de fora
ABERTA · Área: init, emulador · média · confiança média · 7f0523ed7e2f7a05d5fc6928b2a2917ef0b4439b
- Problema: desligar o emulador hoje é `quit` no QEMU, como faltar energia.
- Evidência: `system/init/` não trata `reboot`, `SIGPWR` nem `KEY_POWER` (busca por essas palavras);
  `system/inputd` ignora o botão de energia de propósito (`tests/test_evtrack.cpp`).
- Por que: perda de dados do usuário ao desligar.
- Benefício: os botões Energia e Desligar do app passam a ser seguros; serve também no aparelho real.
- Riscos: serviço que não termina segurar o desligamento.
- Pré-requisitos: desenho de quem recebe o pedido (`init` ou `appsd`).
- Alternativas: comando pelo console serial (só serve ao emulador).
- Pronto quando: o QEMU pede o desligamento, o sistema desmonta e o boot seguinte não faz recuperação do ext4.
- Histórico: 24/12 — criada.

### R-007 — userdata.img, cota e verificador de PIN
ABERTA · Área: armazenamento, segurança · média · confiança média · 7f0523ed7e2f7a05d5fc6928b2a2917ef0b4439b
- Problema: dados e sistema ficam no mesmo disco; não há PIN.
- Evidência: busca por `userdata` em `tools/` e `system/` sem resultado; `docs/formato-app.md` descreve a
  recusa de downgrade quando existe `data/system/pin`, que nada cria.
- Por que: atualizar o sistema sem perder dados e proteger o downgrade dependem disso (no app do emulador, cada
  aparelho fica preso à versão que o criou).
- Riscos: erro em criptografia ou PIN tranca o usuário fora.
- Pré-requisitos: especificação aprovada.
- Alternativas: começar só pela partição de dados, sem PIN.
- Benefício: atualizar o sistema mantendo os dados; downgrade protegido.
- Pronto quando: trocar o `rootfs.img` mantém os apps instalados.
- Histórico: 24/12 — criada (vem do roteiro de `estado-do-projeto.md`).
  30/12 — a partição de dados virou a FSOS-008 (`SPECS/userdata.md`, DRAFT). Cota e PIN ficam fora dela.
  01/01 — PIN em discussão: `SPECS/pin.md` (DRAFT).

### R-008 — systemui mínimo
ABERTA · Área: interface · média · confiança média · 7f0523ed7e2f7a05d5fc6928b2a2917ef0b4439b
- Problema: não há barra de estado, aviso de erro, nem voltar ou início.
- Evidência: não existe `system/systemui`; o app do emulador mostra os botões e avisa que o sistema não os trata.
- Por que: sem eles não se sai de um app aberto.
- Riscos: tomar a parte visual do proprietário; o desenho do launcher é dele.
- Pré-requisitos: desenho aprovado; gesto ou botões (decisão dele).
- Alternativas: tratar Início só no `appsd`, sem barra, como primeiro passo.
- Benefício: dá para usar mais de um app sem reiniciar.
- Pronto quando: de dentro de um app, um toque volta ao launcher no QEMU.
- Histórico: 24/12 — criada.
  29/12 — Voltar e Início feitos (FSOS-005, `66a16c4`, ADR-0004). Problema e evidência acima são de 24/12.
  Seguem abertos, sem aprovação: barra de estado e avisos.

### R-009 — Medir tela e toque no emulador
ABERTA · Área: emulador, desempenho · média · confiança baixa sobre a causa · 7f0523ed7e2f7a05d5fc6928b2a2917ef0b4439b
- Problema: o proprietário relatou toque estranho, launcher pequeno e lentidão pela tela VNC.
- Evidência: relatos em conversa (entre 17 e 22/12), sem log; `docs/emulador.md` marca o toque como `[?]`.
  Boot medido: 8,8 s com 1 CPU; quadros por segundo nunca medidos.
- Por que: sem número não se sabe se a culpa é do TCG, do VNC Raw ou do DDS.
- Riscos: otimizar o lugar errado.
- Benefício: a otimização passa a ter alvo e medida.
- Pré-requisitos: app rodando no celular (R-001) ou `tools/osbview`.
- Pronto quando: há quadros por segundo e atraso do toque em `docs/numeros.md`, por tamanho de tela.
- Alternativas: o painel "Mostrar desempenho" do app já dá os quadros.
- Histórico: 24/12 — criada.
  25/12 — números do proprietário antes das mudanças: 5 quadros/s parado, 12 em transição. Parado resolvido
  (`09dd66c`); `70d0a38` acelera o `draw_home`, sem medida no aparelho. Próximos passos em `WORK/CURRENT.md`.
  31/12 — virou o foco (pedido do proprietário). Visto no selftest do celular (TCG dentro do proot, não é o app):
  quadro de 960000 px com compor 66 a 309 ms, copiar 48 a 144 ms, enviar 31 a 62 ms. Ver F-026.
  31/12 — `kpti=off` (ADR-0008). Patch 0177: o app registra os tempos de cada quadro. Decisão do proprietário:
  nesta fase de desempenho, mexer só no emulador (app e QEMU), não no sistema.
  31/12 — 0177 no aparelho (relato): o caminho do VNC no app soma cerca de 14 ms por quadro. Sem GPU no APK, o
  quadro ficou em cerca de 35 ms contra 37 com GPU (uma rodada de cada). Patch 0178: o app deixa escolher 1, 2 ou 4
  núcleos. Em `docs/emulador.md`, 4 núcleos já custaram de 2,5 a 3 vezes no boot (Termux).
  31/12 — pausada pelo proprietário. Comparação de núcleos não feita; `taskset` pelo app proposto e recusado.
  Registro do aparelho com o 0178 (relato; núcleos e GPU não informados): 12 quadros do app, média em ms: receber 1,5,
  converter 1,3, copiar 0,4, esperar 7,0, desenhar 0,2, tela 4,6. No sistema, 13 quadros de 468000 px: compor ~12,5,
  copiar ~3, enviar ~12. Toque até o quadro: app novo 718 e 814 ms; volta ao launcher 312 a 345 ms.

### R-010 — Binários e artefatos versionados
ABERTA · Área: repositório · baixa · confiança alta · 7f0523ed7e2f7a05d5fc6928b2a2917ef0b4439b
- Problema: há `.o` em `system/framework/cpp/build/`, um `.pyc` em `tools/__pycache__/` e bibliotecas prontas em
  `lib/` sem origem registrada.
- Evidência: `git ls-files`; rodar `tools/test_selftest.py` sem `-B` modifica o `.pyc`.
- Por que: ruído nos diffs e binário que ninguém consegue reconstruir ou auditar.
- Riscos: algo usar esses arquivos no build. `bin/` é necessário (o rootfs o copia).
- Benefício: diffs limpos e binários auditáveis.
- Pré-requisitos: conferir em `tools/build.sh` o que usa `lib/` e os `.o`.
- Alternativas: manter os binários e só registrar origem e hash.
- Pronto quando: só o que é fonte está no Git, e cada binário restante tem origem e hash anotados.
- Histórico: 24/12 — criada.
- Histórico: 29/12 — os `.o` de `cpp/build/` saíram (patch 0154); restam o `.pyc` e as bibliotecas de `lib/`.

### R-011 — Aposentar o estado-do-projeto.md antigo
ABERTA · Área: documentação · baixa · confiança alta · 7f0523ed7e2f7a05d5fc6928b2a2917ef0b4439b
- Problema: `docs/estado-do-projeto.md` diz ser o guia para continuar, mas descreve o projeto em 01/12.
- Evidência: a seção 3 lista como inexistentes `inputd`, composição e `appsd`, que existem e têm testes.
- Por que: uma IA nova pode seguir o documento errado.
- Alternativas: atualizar os dois (duplicação, descartada); apagar (perde o histórico de decisões).
- Benefício: uma só fonte de retomada.
- Riscos: perder uma decisão que só está no texto antigo.
- Pré-requisitos: FSOS-001 aprovada.
- Pronto quando: o topo dele aponta para `CTX/README.md` e o que é decisão está referenciado em
  `DECISIONS/INDEX.md`. Muda `docs/`, por isso ficou fora da FSOS-001.
- Histórico: 24/12 — criada.

### R-012 — Remover app: encerrar o processo e proteger o sistema
ABERTA · Área: installd, appsd · média · confiança alta · 7f0523ed7e2f7a05d5fc6928b2a2917ef0b4439b
- Problema: um app aberto que é removido continua rodando; nada impede remover app do sistema, como o launcher.
- Evidência: `docs/installd.md`, "Em aberto", itens 1 e 5.
- Por que: processo sem registro e risco de ficar sem tela inicial.
- Riscos: um bloqueio largo demais impede atualizar o launcher.
- Pré-requisitos: definir o que é app do sistema.
- Alternativas: o `installd` avisar o `appsd`; o `appsd` observar o registro.
- Benefício: não sobra processo de app removido nem se perde a tela inicial.
- Pronto quando: remover um app aberto o encerra, e remover o launcher é recusado.
- Histórico: 24/12 — criada.
  31/12 — apps do sistema já não são removidos nem substituídos (patch 0169); falta encerrar o processo.

## Hipóteses (precisam de prova antes de virar recomendação)

| ID | Hipótese | Como confirmar | Estado |
|---|---|---|---|
| H-001 | O QEMU em TCG com memória executável funciona dentro de um app comum | R-001 num celular | CONFIRMADA (24/12, relato) |
| H-002 | Gerar o `rootfs.img` limpo antes de empacotar poupa cerca de 3,5 s de recuperação do ext4 | medir com `tools/selftest.py` | ABERTA |
| H-003 | A `system/framework/cpp` e a `system/rootc` não são usadas pelo sistema novo | ver `tools/build.sh` e o que o launcher liga | ABERTA (em parte: `framework/cpp` já é usada; `rootc` segue em aberto) |

## Encerradas

### R-001 — QEMU dentro do APK
FEITA (`f0395d5`, FSOS-003) · Área: emulador · alta (sem isso o app não liga nada; é o marco M4) · confiança média · 7f0523ed7e2f7a05d5fc6928b2a2917ef0b4439b
- Problema: o app abre e importa o `.osb`, mas não há QEMU no APK.
- Evidência: `docs/apk.md`, `android/`; `docs/emulador.md`, "O que falta resolver".
- Por que: é o que transforma o app em emulador.
- Benefício: instalar e usar sem Termux.
- Riscos: cerca de 50 bibliotecas com `RPATH` e nomes a consertar; tamanho do APK; morte do processo filho pelo
  Android 12+; GPL v2 obriga a oferecer o fonte (ver R-002).
- Pré-requisitos: telas conferidas no celular (FSOS-002).
- Alternativas: compilar o QEMU com o NDK no CI (controle total, mais trabalho) ou reempacotar os pacotes do
  Termux (mais rápido, depende das versões deles). Não testadas.
- Pronto quando: num celular sem Termux, "Criar e ligar" mostra o launcher.
- Histórico: 24/12 — criada.
  24/12 — aprovada pelo proprietário; ver FSOS-003 e F-012, F-013.
  24/12 — feita: relato do proprietário, 24/12, `f0395d5`: boot até o launcher em uns 16 s, toque funcionando.
