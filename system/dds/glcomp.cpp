// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "glcomp.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>  // depois do gl3.h: usa os tipos dele
#include <gbm.h>
#include <stdio.h>

namespace {
// u_rect em coordenadas de tela normalizadas (0 a 1). No buffer de tela a linha 0 do GL e o topo.
const char* kVert =
    "#version 300 es\n"
    "uniform vec4 u_rect; out vec2 v_uv;\n"
    "void main() { vec2 p = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)); v_uv = p;\n"
    "  gl_Position = vec4(mix(u_rect.xy, u_rect.zw, p) * 2.0 - 1.0, 0.0, 1.0); }\n";
// Os buffers sao BGRA pre-multiplicados, enviados como RGBA: troca no shader.
const char* kFrag =
    "#version 300 es\n"
    "precision mediump float; uniform sampler2D u_tex; uniform float u_opacity, u_opaque; in vec2 v_uv; out vec4 o;\n"
    "void main() { vec4 c = texture(u_tex, v_uv).bgra; c.a = max(c.a, u_opaque); o = c * u_opacity; }\n";

GLuint compile(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    return s;
}
}  // namespace

bool GlComp::open(Drmdev& drm) {
    drm_ = &drm;
    w_ = drm.info().w;
    h_ = drm.info().h;
    why_ = "gbm";
    gbm_device* gbm = gbm_create_device(drm.fd());
    if (!gbm) return false;
    why_ = "eglInitialize";
    EGLDisplay d = eglGetPlatformDisplay(EGL_PLATFORM_GBM_KHR, gbm, nullptr);
    if (d == EGL_NO_DISPLAY || !eglInitialize(d, nullptr, nullptr)) return false;
    why_ = "contexto ES3";
    eglBindAPI(EGL_OPENGL_ES_API);
    const EGLint att[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLContext ctx = eglCreateContext(d, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, att);
    if (ctx == EGL_NO_CONTEXT || !eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx)) return false;

    why_ = "extensoes de EGLImage";
    auto create = reinterpret_cast<PFNEGLCREATEIMAGEKHRPROC>(eglGetProcAddress("eglCreateImageKHR"));
    auto target = reinterpret_cast<PFNGLEGLIMAGETARGETRENDERBUFFERSTORAGEOESPROC>(eglGetProcAddress("glEGLImageTargetRenderbufferStorageOES"));
    if (!create || !target) return false;
    for (int i = 0; i < 2; i++) {
        why_ = "buffer de tela";
        gbm_bo* bo = gbm_bo_create(gbm, w_, h_, GBM_FORMAT_XRGB8888, GBM_BO_USE_SCANOUT | GBM_BO_USE_RENDERING);
        if (!bo || !drm.add_fb(gbm_bo_get_handle(bo).u32, gbm_bo_get_stride(bo), &fb_id_[i])) return false;
        EGLImageKHR img = create(d, EGL_NO_CONTEXT, EGL_NATIVE_PIXMAP_KHR, bo, nullptr);
        if (img == EGL_NO_IMAGE_KHR) return false;
        GLuint rb;
        glGenRenderbuffers(1, &rb);
        glBindRenderbuffer(GL_RENDERBUFFER, rb);
        target(GL_RENDERBUFFER, img);
        glGenFramebuffers(1, &fbo_[i]);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo_[i]);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return false;
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    why_ = "shader";
    prog_ = glCreateProgram();
    glAttachShader(prog_, compile(GL_VERTEX_SHADER, kVert));
    glAttachShader(prog_, compile(GL_FRAGMENT_SHADER, kFrag));
    glLinkProgram(prog_);
    GLint ok = 0;
    glGetProgramiv(prog_, GL_LINK_STATUS, &ok);
    if (!ok) return false;
    u_rect_ = glGetUniformLocation(prog_, "u_rect");
    u_opacity_ = glGetUniformLocation(prog_, "u_opacity");
    u_opaque_ = glGetUniformLocation(prog_, "u_opaque");
    why_ = "mostrar na tela";
    glFinish();
    if (!drm.show(fb_id_[0])) return false;
    back_ = 1;
    snprintf(name_, sizeof name_, "%s", reinterpret_cast<const char*>(glGetString(GL_RENDERER)));
    why_ = "";
    return true;
}

// A textura da camada, com a area que mudou ja enviada.
GlComp::Tex* GlComp::texture(const DrawItem& d) {
    Tex* t = nullptr;
    Tex* free_slot = nullptr;
    for (Tex& x : tex_) {
        if (x.used && x.id == d.id) t = &x;
        if (!x.used && !free_slot) free_slot = &x;
    }
    bool all = false;
    if (!t) {
        if (!free_slot) return nullptr;
        t = free_slot;
        *t = Tex{d.id, 0, 0, 0, true, false};
        glGenTextures(1, &t->tex);
    }
    glBindTexture(GL_TEXTURE_2D, t->tex);
    if (t->w != d.w || t->h != d.h) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, GLsizei(d.w), GLsizei(d.h), 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        t->w = d.w;
        t->h = d.h;
        all = true;
    }
    const Rect r = all ? Rect{0, 0, int32_t(d.w), int32_t(d.h)} : rect_and(d.changed, Rect{0, 0, int32_t(d.w), int32_t(d.h)});
    if (!rect_empty(r)) {
        glPixelStorei(GL_UNPACK_ROW_LENGTH, GLint(d.stride / 4));
        glTexSubImage2D(GL_TEXTURE_2D, 0, r.x0, r.y0, r.x1 - r.x0, r.y1 - r.y0, GL_RGBA, GL_UNSIGNED_BYTE,
                        d.px + size_t(r.y0) * d.stride + size_t(r.x0) * 4);
    }
    t->seen = true;
    return t;
}

uint32_t GlComp::render(Scene& scene, Rect out[kDamageMax]) {
    const uint32_t damaged = scene.take_damage(out);
    if (damaged == 0) return 0;
    const uint32_t n = scene.draw_list(items_);
    for (Tex& t : tex_) t.seen = false;
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_[back_]);
    glViewport(0, 0, GLsizei(w_), GLsizei(h_));
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glUseProgram(prog_);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);  // pre-multiplicado
    for (uint32_t i = 0; i < n; i++) {
        const DrawItem& d = items_[i];
        if (!texture(d)) continue;
        glUniform4f(u_rect_, float(d.on_screen.x0) / float(w_), float(d.on_screen.y0) / float(h_), float(d.on_screen.x1) / float(w_),
                    float(d.on_screen.y1) / float(h_));
        glUniform1f(u_opacity_, float(d.opacity) / 255.0f);
        glUniform1f(u_opaque_, d.opaque ? 1.0f : 0.0f);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    // camada que saiu da lista (escondida ou destruida): solta a textura; ao voltar, envia inteira
    for (Tex& t : tex_) {
        if (!t.used || t.seen) continue;
        glDeleteTextures(1, &t.tex);
        t.used = false;
    }
    glFinish();
    if (glGetError() != GL_NO_ERROR || !drm_->show(fb_id_[back_])) {
        failed_ = true;
        return 0;
    }
    back_ ^= 1;
    return damaged;
}
