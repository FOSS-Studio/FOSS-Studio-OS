# ADR-0008 — `kpti=off` na linha do kernel do pacote do emulador

**Estado:** ACEITO pelo proprietário (31/12: "ok").

## Contexto
No QEMU/TCG, o KPTI faz cada entrada e saída do kernel descartar o TLB emulado. No celular do proprietário,
1000 chamadas ao kernel custavam 146 ms com KPTI e 12 ms sem (`tools/bench.sh`, 31/12; R-009). O KPTI é ligado
porque o kernel usa KASLR.

## Decisão
A linha de comando do kernel no pacote do emulador (`tools/osb.py`) leva `kpti=off`. O kernel e o sistema não mudam.

## Alternativas
Desligar o KASLR (`nokaslr`), que também tira a proteção de endereços; tirar o KPTI da configuração do kernel,
que valeria para todo aparelho.

## Consequências
Dentro do emulador, o kernel fica sem o isolamento de tabelas contra Meltdown e vazamento de endereços por canal
lateral; o TCG não executa especulativamente. A linha é de cada pacote: um aparelho real não herda a opção.
