# ADR-0001 — Saída de tela do DDS pelo DRM/KMS

**Estado:** ACCEPTED (aprovado pelo proprietário em 25/12: "pode")

**Contexto:** no aparelho, copiar o quadro ao fbdev levava 535 a 850 ms, com cerca de uma falha de página por
página escrita em cada quadro (494 a 513 para 499200 px). Compor levava 17 a 56 ms.

**Decisão:** o DDS mostra o quadro pelo DRM/KMS com buffer "dumb", sem libdrm. O fbdev fica como reserva.

**Detalhe de implementação:** um buffer com `DIRTYFB`, em vez dos dois com troca descritos na conversa. Mantém
o desenho atual (back buffer na RAM) e envia só a área suja; a troca de página enviaria a tela inteira no
virtio-gpu.

**Consequências:** o DDS vira o dono da tela (master do DRM); se ele sair, o console do kernel volta. Em hardware
real pode haver rasgo; rever com GPU.
