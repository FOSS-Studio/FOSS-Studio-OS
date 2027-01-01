# TCC no FOSS-Studio OS (prova da IDE, P-001)

Apps da IDE: só C, compilados com o TCC (proprietário, 01/01). Ainda **não está na imagem**.

`tools/tcc.sh PASTA` compila o TCC para aarch64 (commit fixo). `tools/test_tcc.sh` compila e roda um "olá".

## Resultado (01/01, computador com `qemu-user`; não foi no nosso sistema nem no aparelho)

- O olá compilado pelo TCC em ARM64 rodou.
- `tcc`: 395 KB (ligado à glibc). Cabeçalhos do TCC: 56 KB. Cabeçalhos da libc e do Linux: cerca de 12 MB.

## Licenças (análise da IA; não é parecer jurídico)

| Parte | Licença | O que fazemos |
|---|---|---|
| `tcc` | LGPL 2.1+ | programa separado; levar `COPYING`, avisos e a fonte usada (`PASTA/licencas/`) |
| `libtcc1.a` (entra nos apps) | permissiva (`lib-arm64.c`) | só este arquivo é incluído |
| glibc (ligação dinâmica) e `crt*.o` | LGPL 2.1+ com exceções de ligação | conferir ao montar a imagem |
| cabeçalhos do Linux | GPL 2 com exceção de syscall | idem |

Os outros arquivos do `libtcc1` original (`atomic.S`, tirado do `libatomic` do GCC, `stdatomic.c`, `builtin.c`,
`alloca*.S`, `armflush.c`, `dsohandle.c`) não trazem licença permissiva própria e ficam de fora. Efeito: app que use
atômicos ou `alloca` não liga. Rever se for preciso.

Quando o `tcc` for para a imagem, `licencas/` vai junto, visível para quem usa o aparelho.
A licença do próprio projeto continua indefinida (R-002).
