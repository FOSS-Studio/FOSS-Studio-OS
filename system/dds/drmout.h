// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Saida pelo DRM/KMS (docs/compositor.md, "Saida DRM"): um buffer de tela ("dumb") mapeado como
// memoria comum e, a cada quadro, DIRTYFB com as areas sujas. Sem o deferred IO do fbdev, que gera
// uma falha de pagina por pagina escrita em todo quadro (R-009). So os ioctls do kernel, sem libdrm.
#pragma once
#include "fbout.h"

class Drmdev {
public:
    Drmdev() = default;
    ~Drmdev() { close_dev(); }
    Drmdev(const Drmdev&) = delete;
    Drmdev& operator=(const Drmdev&) = delete;

    // Usa o primeiro conector ligado, no modo preferido. false com errno se algum passo falhar; nada
    // fica aberto e quem chamou pode tentar o fbdev.
    bool open_dev(const char* path);
    void close_dev();
    const FbInfo& info() const { return info_; }
    // Manda ao video as areas que mudaram. Driver sem DIRTYFB le o buffer direto: nada a fazer.
    bool flush(const Rect* r, uint32_t n);
    // Para quem desenha em buffers proprios (GPU): o mesmo card, CRTC e modo.
    int fd() const { return fd_; }
    bool add_fb(uint32_t handle, uint32_t pitch, uint32_t* fb_id);
    bool show(uint32_t fb_id);       // poe esse fb na tela
    bool restore() { return show(fb_id_); }  // volta ao buffer da CPU

private:
    bool setup();
    int fd_ = -1;
    uint32_t handle_ = 0, fb_id_ = 0;
    FbInfo info_{};
    uint32_t crtc_ = 0, conn_ = 0;
    uint8_t mode_[68] = {};  // drm_mode_modeinfo, sem puxar <drm/...> para o header
};
