# Disco de dados (userdata) — FSOS-COMP-003

**Estado:** APPROVED em 30/12 ("ok, pode ir"), com UD-10 a UD-12. Pedido pelo proprietário em 30/12 ("bora userdata"); respondeu "otimo" à tabela de decisões. Origem: R-007 (só a partição de dados; PIN e criptografia ficam fora).

## Hoje (AS-IS)
Sistema e dados no mesmo disco: `rootfs.img` em `/dev/vda`, com um `disk.qcow2` por aparelho (`tools/osb.py`,
`android/`). `/data` sobrevive a reiniciar o aparelho, mas um `.osb` novo exige aparelho novo, e os dados ficam no
antigo. Apps em `/apps`; registro em `/data/system`.

## Esperado (TO-BE)
- **UD-01** `/data` e os apps instalados pela pessoa ficam num disco separado, por aparelho.
- **UD-02** Apps de sistema vêm no OS e são atualizados com ele.
- **UD-03** O disco de dados tem até 2 GB e só ocupa o que usar.
- **UD-04** O app emulador tem "Atualizar sistema" no aparelho (escolhe um `.osb` e mantém os dados).
- **UD-05** O app emulador tem "Apagar dados", com confirmação.
- **UD-06** Disco em branco é formatado pelo OS no primeiro boot.
- **UD-07** Disco com erro nunca é apagado sozinho: o OS avisa e a pessoa decide.
- **UD-08** Voltar para um sistema mais antigo avisa que os dados podem não abrir e pede confirmação.
- **UD-09** Aparelhos existentes continuam como estão; não há migração.
- **UD-10** Apps de sistema (launcher e Ajustes) ficam na parte do sistema e não podem ser removidos.
- **UD-11** App de sistema não é atualizado sozinho, só com o OS.
- **UD-12** Instalar um app com o mesmo id de um app de sistema é recusado.

Fora: cota por app, PIN, tela de bloqueio, criptografia.

## A definir no desenho (antes de programar)
1. Como juntar os apps do sistema com os instalados (`/apps` e o registro em `/data/system`) sem apagar nem duplicar.
2. Como o OS reconhece disco em branco sem confundir com disco corrompido (UD-06 x UD-07).
3. O que muda no formato `.osb`, no `tools/osb.py` e no app Android, mantendo pacotes antigos funcionando.
4. Onde o app é aberto pelo computador (`tools/run*.sh`).

## Riscos
Perda de dados na atualização; disco formatado por engano; pacote antigo deixar de abrir.

## Aceitação
Instalar um app e gravar um dado, atualizar o sistema com outro `.osb`, e os dois continuarem lá; testes de disco em
branco, disco corrompido e pacote antigo.
