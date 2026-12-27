// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Compositor na GPU (ADR-0002, etapa 3): GBM + EGL + OpenGL ES 3, direto em dois buffers de tela do DRM.
// Cada camada vira uma textura, atualizada so na area que mudou. So entra na build com -DDDS_GL.
#pragma once
#include "drmout.h"
#include "scene.h"

class GlComp : public SceneRenderer {
public:
    bool open(Drmdev& drm);  // false: why() diz onde parou; a tela pode precisar de drm.restore()
    uint32_t render(Scene& scene, Rect out[kDamageMax]) override;
    bool failed() const override { return failed_; }
    const char* name() const { return name_; }
    const char* why() const { return why_; }

private:
    struct Tex {
        uint32_t id, tex, w, h;
        bool used, seen;
    };
    Tex* texture(const DrawItem& d);

    Drmdev* drm_ = nullptr;
    uint32_t fbo_[2] = {}, fb_id_[2] = {}, back_ = 0, prog_ = 0, w_ = 0, h_ = 0;
    int u_rect_ = -1, u_opacity_ = -1, u_opaque_ = -1;
    bool failed_ = false;
    const char* why_ = "";
    char name_[96] = {};
    Tex tex_[kSceneLayers] = {};
    DrawItem items_[kSceneLayers];
};
