/* glclear: which framebuffer clear does the GL driver die on?
 * Minecraft (java-2026-12-19-015904.ips) and Steam (3bnd-u) were both killed
 * inside a clear. Each case is named BEFORE it runs, so the last line printed
 * is the culprit. May restart the GPU. The process makes no second attempt.
 * cc tools/glclear.c -framework OpenGL -Wno-deprecated-declarations -o build/out/glclear
 * glclear [first-case] */
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

struct kase { const char *name; GLenum color, depth; int w, h, samples; };

static const struct kase cases[] = {
    {"rgba8 256",              GL_RGBA8,        0,                     256,  256, 0},
    {"rgba8 854x480",          GL_RGBA8,        0,                     854,  480, 0},
    {"rgba8 1920x1080",        GL_RGBA8,        0,                    1920, 1080, 0},
    {"rgba8 1003x601",         GL_RGBA8,        0,                    1003,  601, 0},
    {"rgba16f 854x480",        GL_RGBA16F,      0,                     854,  480, 0},
    {"srgb8a8 854x480",        GL_SRGB8_ALPHA8, 0,                     854,  480, 0},
    {"rgb10a2 854x480",        GL_RGB10_A2,     0,                     854,  480, 0},
    {"r8 854x480",             GL_R8,           0,                     854,  480, 0},
    {"depth32f only 1024",     0,               GL_DEPTH_COMPONENT32F,1024, 1024, 0},
    {"depth24 only 1024",      0,               GL_DEPTH_COMPONENT24, 1024, 1024, 0},
    {"rgba8+depth32f 854x480", GL_RGBA8,        GL_DEPTH_COMPONENT32F, 854,  480, 0},
    {"rgba8+depth32f 1080p",   GL_RGBA8,        GL_DEPTH_COMPONENT32F,1920, 1080, 0},
    {"rgba8+d24s8 854x480",    GL_RGBA8,        GL_DEPTH24_STENCIL8,   854,  480, 0},
    {"rgba8+d24s8 1080p",      GL_RGBA8,        GL_DEPTH24_STENCIL8,  1920, 1080, 0},
    {"msaa4 rgba8+d24s8",      GL_RGBA8,        GL_DEPTH24_STENCIL8,   854,  480, 4},
};
#define NCASES (int)(sizeof cases / sizeof cases[0])

static GLuint texture(GLenum internal, int w, int h) {
    GLenum fmt = GL_RGBA, type = GL_UNSIGNED_BYTE;
    if (internal == GL_DEPTH_COMPONENT32F || internal == GL_DEPTH_COMPONENT24) {
        fmt = GL_DEPTH_COMPONENT; type = GL_FLOAT;
    } else if (internal == GL_DEPTH24_STENCIL8) {
        fmt = GL_DEPTH_STENCIL; type = GL_UNSIGNED_INT_24_8;
    }
    GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, fmt, type, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    return t;
}

static void run(const struct kase *k) {
    GLuint fbo, tex[2] = {0, 0};
    glGenFramebuffers(1, &fbo); glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    GLenum dpoint = k->depth == GL_DEPTH24_STENCIL8 ? GL_DEPTH_STENCIL_ATTACHMENT
                                                    : GL_DEPTH_ATTACHMENT;
    for (int i = 0; i < 2; i++) {
        GLenum f = i ? k->depth : k->color, at = i ? dpoint : GL_COLOR_ATTACHMENT0;
        if (!f) continue;
        if (k->samples) {
            glGenRenderbuffers(1, &tex[i]); glBindRenderbuffer(GL_RENDERBUFFER, tex[i]);
            glRenderbufferStorageMultisample(GL_RENDERBUFFER, k->samples, f, k->w, k->h);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, at, GL_RENDERBUFFER, tex[i]);
        } else {
            tex[i] = texture(f, k->w, k->h);
            glFramebufferTexture2D(GL_FRAMEBUFFER, at, GL_TEXTURE_2D, tex[i], 0);
        }
    }
    if (!k->color) { glDrawBuffer(GL_NONE); glReadBuffer(GL_NONE); }
    GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (st != GL_FRAMEBUFFER_COMPLETE) { printf("skipped, fbo status 0x%x\n", st); goto out; }
    glViewport(0, 0, k->w, k->h);
    glClearColor(1, 1, 1, 1); glClearDepth(0.5); glClearStencil(3);
    glClear((k->color ? GL_COLOR_BUFFER_BIT : 0) | (k->depth ? GL_DEPTH_BUFFER_BIT : 0) |
            (k->depth == GL_DEPTH24_STENCIL8 ? GL_STENCIL_BUFFER_BIT : 0));
    glFinish();
    if (k->samples) { printf("survived err=0x%x\n", glGetError()); goto out; }
    /* read one far-corner pixel back: the last one a short clear would reach */
    if (k->color) {
        unsigned char p[4] = {0};
        glReadPixels(k->w - 1, k->h - 1, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
        printf("%s colour=%d ", p[0] >= 254 ? "ok" : "WRONG", p[0]);
    }
    if (k->depth) {
        float d = -1;
        glReadPixels(k->w - 1, k->h - 1, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, &d);
        printf("%s depth=%.3f ", d > 0.499 && d < 0.501 ? "ok" : "WRONG", d);
    }
    printf("err=0x%x\n", glGetError());
out:
    glDeleteFramebuffers(1, &fbo);
    if (k->samples) glDeleteRenderbuffers(2, tex); else glDeleteTextures(2, tex);
}

int main(int argc, char **argv) {
    int first = argc > 1 ? atoi(argv[1]) : 0;
    CGLPixelFormatAttribute a[] = {
        kCGLPFAAccelerated, kCGLPFAOpenGLProfile,
        (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core, 0};
    CGLPixelFormatObj pf; GLint n; CGLContextObj ctx;
    if (CGLChoosePixelFormat(a, &pf, &n) || !pf || CGLCreateContext(pf, NULL, &ctx)) {
        printf("no accelerated context\n"); return 2;
    }
    CGLSetCurrentContext(ctx);
    printf("%s, %s\n", glGetString(GL_RENDERER), glGetString(GL_VERSION));
    for (int i = first; i < NCASES; i++) {
        alarm(8);
        printf("%2d %-24s ", i, cases[i].name); fflush(stdout);
        run(&cases[i]); fflush(stdout);
    }
    printf("all %d cases returned\n", NCASES);
    return 0;
}
