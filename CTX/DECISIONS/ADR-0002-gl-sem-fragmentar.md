# ADR-0002 — Desenho por GL, um SO só

**Estado:** ACCEPTED como direção (proprietário, 26/12: "vamos fazer draw gl"; "ok"). Cada etapa só segue se a
anterior funcionar.

**Regra (proprietário):** o SO se comporta como em um aparelho real. Não sabe que está em emulador, não tem versão
especial nem atalho para ele e usa interfaces padrão (DRM/KMS, evdev, Mesa). Ajustes para o celular ficam no
app emulador e no QEMU.

**Camadas:** apps e DDS em OpenGL ES sobre Mesa (CPU de reserva no DDS); no emulador o driver é o virtio-gpu
(virgl) e o app leva QEMU + virglrenderer até a GPU do Android; no aparelho real, o driver da placa.

**Etapas:** 1) QEMU com GL na GPU do celular (`tools/qemu-gl.sh`); 2) Mesa no SO com um programa de teste;
3) DDS em GL ES, medido contra a CPU; 4) GL para apps, com as permissões; 5) aparelho real.

**Não verificado:** virglrenderer sobre o GL ES da Mali; Mesa na imagem (hoje tudo é estático); o driver de cada
aparelho real.

**Descartado:** canal ou biblioteca GL próprios (criariam um SO só do emulador); compilar o SO para o Android.
