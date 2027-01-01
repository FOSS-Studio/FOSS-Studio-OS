# PIN e dados cifrados — FSOS-COMP-004

**Estado:** DRAFT, **pulada** pelo proprietário (01/01, "skip o pin tambem"). Nada aprovado. Origem: R-007.
Discutido depois do PIN-01 e antes de pular: PIN ou senha à escolha; opcional; sem criptografia por enquanto.

## Decidido

- **PIN-01** (01/01) O PIN serve para a tela de bloqueio, para autorizar downgrade de app e para cifrar os dados
  (opção 3 de 3). O proprietário pediu discussão antes de qualquer código.

## Hoje (AS-IS)

- Não há PIN nem tela de bloqueio. O `installd` recusa downgrade se `data/system/pin` existir, e nada o cria.
- `tools/kernel-6.6.21.config`: `CONFIG_FS_ENCRYPTION=y`; `CONFIG_DM_CRYPT` desligado; `CONFIG_CRYPTO_XTS=m`;
  `CONFIG_CRYPTO_AES_ARM64` desligado.
- O `monocypher` (tem Argon2) já está em `sdk/app/third_party/`.

## Limite que vale para qualquer desenho

Sem chave presa ao hardware, quem copia o disco testa senhas fora do aparelho, sem limite de tentativas. Um PIN
numérico curto cai em horas ou dias (`INFERRED`, não medido).

## Em aberto (uma por vez)

1. PIN só de números ou também senha com letras; tamanho mínimo.
2. Cifrar a partição inteira (dm-crypt) ou por arquivo (fscrypt).
3. Obrigatório ou opcional; ligar em disco que já tem dados.
4. O que acontece ao esquecer o PIN.
5. Tela que pede o PIN no boot.
