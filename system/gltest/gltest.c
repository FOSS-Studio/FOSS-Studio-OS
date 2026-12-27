// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Teste do GL do sistema (ADR-0002, etapa 2): DRM -> GBM -> EGL -> OpenGL ES, do mesmo jeito que em um
// aparelho real. Desenha fora da tela, mostra quem desenhou e quanto tempo leva. Nao mexe na tela.
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <fcntl.h>
#include <gbm.h>
#include <stdio.h>
#include <time.h>

#define W 480
#define H 1040
#define LAYERS 6   // janelas sobrepostas com transparencia, tela inteira
#define FRAMES 100
#define LIMIT_MS 5000.0  // na CPU emulada cada quadro pode levar segundos

static double now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
}

static int fail(const char* what) {
    printf("gltest: FALHOU em %s (egl 0x%x)\n", what, (unsigned)eglGetError());
    return 1;
}

static GLuint shader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    return s;
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);  // se travar, o que ja saiu fica visivel
    printf("gltest: inicio\n");
    int fd = open("/dev/dri/renderD128", O_RDWR | O_CLOEXEC);
    if (fd < 0) fd = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
    if (fd < 0) return fail("abrir /dev/dri");
    struct gbm_device* gbm = gbm_create_device(fd);
    if (!gbm) return fail("gbm_create_device");
    EGLDisplay d = eglGetPlatformDisplay(EGL_PLATFORM_GBM_KHR, gbm, NULL);
    EGLint major, minor;
    if (d == EGL_NO_DISPLAY || !eglInitialize(d, &major, &minor)) return fail("eglInitialize");
    eglBindAPI(EGL_OPENGL_ES_API);
    const EGLint ctx_att[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    EGLContext ctx = eglCreateContext(d, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, ctx_att);
    if (ctx == EGL_NO_CONTEXT || !eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx)) return fail("contexto");
    printf("gltest: desenhando com: %s | %s\n", (const char*)glGetString(GL_RENDERER), (const char*)glGetString(GL_VERSION));

    GLuint tex, fbo;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return fail("framebuffer");

    GLuint p = glCreateProgram();
    glAttachShader(p, shader(GL_VERTEX_SHADER, "attribute vec2 a; void main() { gl_Position = vec4(a, 0.0, 1.0); }"));
    glAttachShader(p, shader(GL_FRAGMENT_SHADER, "precision mediump float; uniform vec4 c; void main() { gl_FragColor = c; }"));
    glBindAttribLocation(p, 0, "a");
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) return fail("shader");
    glUseProgram(p);
    static const GLfloat quad[] = {-1, -1, 1, -1, -1, 1, 1, 1};
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, quad);
    glEnableVertexAttribArray(0);
    glViewport(0, 0, W, H);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    const GLint color = glGetUniformLocation(p, "c");

    unsigned char px[4] = {0};
    const double t0 = now_ms();
    int frames = 0;
    for (; frames < FRAMES && (frames == 0 || now_ms() - t0 < LIMIT_MS); frames++) {
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        for (int l = 0; l < LAYERS; l++) {
            glUniform4f(color, 1.0f, 0.0f, 0.0f, 0.5f);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        }
        glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);  // espera a GPU terminar o quadro
    }
    const double ms = (now_ms() - t0) / frames;
    const int right = px[0] >= 245 && px[1] == 0 && px[2] == 0;
    printf("gltest: %dx%d, %d camadas: %.1f ms por quadro (%d quadros), pixel %d %d %d (%s)\n", W, H, LAYERS, ms, frames, px[0], px[1], px[2],
           right ? "certo" : "ERRADO");
    return right ? 0 : 1;
}
