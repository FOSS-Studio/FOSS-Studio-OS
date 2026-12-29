# ADR-0005 — O framework existente é a biblioteca de interface dos apps

**Estado:** ACCEPTED (proprietário, 29/12: "é ele", e "mexer no framework" ao pedido de aprovar as etapas 1 a 4
da P-003)

**Decisão:** aproveitar `system/framework/cpp`, sem kit novo. Etapas: 1) cliente DDS atual; 2) canvas BGRA
pré-multiplicado; 3) `libfoss.so` ARM64 em `/system/framework/`; 4) app de prova. O visual (etapa 5) fica fora
desta aprovação.

**Consequências:** o cliente antigo (`DDSClient.hpp`) sai. A etapa 3 nunca foi testada no sistema.
