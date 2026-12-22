/* gltex: which texture path scrambles pixels? Offscreen, 4.1 core, exact
 * compare of a coordinate-coded pattern. The paths a browser uses: upload then
 * sample, atlas sub-updates, render then sample, MSAA resolve, mipmaps.
 * cc tools/gltex.c -framework OpenGL -Wno-deprecated-declarations -o build/out/gltex
 * WARNING: with a plugin older than 3bnd-gh the MSAA cases hang the GPU. */
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mach/mach.h>
#include <mach-o/dyld.h>
#include <mach-o/getsect.h>
#include "../src/common/rb_glcave.h"

/* The GL patch (gen_glcave.py) as this process sees it. chooser_stock(1) puts
 * the driver's own prologue back, chooser_stock(0) puts the detour back. */
static const unsigned char own[15] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x48,
    0x83, 0xec, 0x70, 0xc5, 0xf8, 0x57, 0xc0};
static unsigned char *chooser, detour[15];

static void chooser_find(void) {
    /* bytes 15..31 of the chooser, past what the detour replaces */
    static const unsigned char tail[17] = {0xc5, 0xfc, 0x11, 0x45, 0xd0, 0xc5, 0xfc, 0x11,
        0x45, 0xbc, 0xc5, 0xf8, 0x57, 0xc0, 0xc5, 0xf8, 0x11};
    for (uint32_t i = 0; i < _dyld_image_count() && !chooser; i++) {
        if (!strstr(_dyld_get_image_name(i), "AMDRadeonX6000GLDriver")) continue;
        unsigned long size = 0;
        unsigned char *t = getsectiondata((const struct mach_header_64 *)_dyld_get_image_header(i),
                                          "__TEXT", "__text", &size);
        for (unsigned long o = 15; o + 17 < size; o++)
            if (!memcmp(t + o, tail, 17)) { chooser = t + o - 15; break; }
    }
    if (chooser) memcpy(detour, chooser, 15);
    printf("\nchooser: %s", !chooser ? "not found" : chooser[0] == 0xe9 ? "PATCHED"
           : memcmp(chooser, own, 15) ? "UNKNOWN" : "stock");
}

static void chooser_stock(int stock) {
    if (!chooser || detour[0] != 0xe9) return;
    vm_address_t page = (vm_address_t)chooser & ~(vm_address_t)0xfff;
    if (vm_protect(mach_task_self(), page, 0x2000, 0, VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY)) {
        printf("\nvm_protect refused");
        return;
    }
    memcpy(chooser, stock ? own : detour, 15);
    vm_protect(mach_task_self(), page, 0x2000, 0, VM_PROT_READ | VM_PROT_EXECUTE);
}

/* GLTEX_NEWCAVE=1: run the tree's rb_glcave.h in this process, before any boot */
static int poke(unsigned char *at, const unsigned char *bytes, size_t len) {
    vm_address_t lo = (vm_address_t)at & ~(vm_address_t)0xfff;
    vm_size_t n = (((vm_address_t)at + len + 0xfff) & ~(vm_address_t)0xfff) - lo;
    if (vm_protect(mach_task_self(), lo, n, 0, VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY)) return 1;
    memcpy(at, bytes, len);
    return vm_protect(mach_task_self(), lo, n, 0, VM_PROT_READ | VM_PROT_EXECUTE) != 0;
}

static void newcave(void) {
    if (!chooser) return;
    unsigned char *base = chooser - RB_GLCAVE_FN_OFF;
    int bad = poke(base + RB_GLCAVE_CAVE_OFF - RB_GLCAVE_ANCHOR, rb_glcave_cave_repl, RB_GLCAVE_CAVE_LEN);
    if (!bad) bad = poke(chooser, rb_glcave_fn_repl, RB_GLCAVE_FN_LEN);
    printf(", %s", bad ? "new cave REFUSED" : "running the tree's cave");
}

static const int sizes[] = {4, 8, 12, 16, 24, 32, 48, 64, 96, 128, 200, 256, 300, 512, 854, 1024};
#define NS ((int)(sizeof sizes / sizeof sizes[0]))
static int bad_total;

static GLuint sh(GLenum t, const char *src) {
    GLuint s = glCreateShader(t);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    return s;
}
static GLuint prog(const char *fs) {
    static const char *vs = "#version 410\n"
        "void main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);gl_Position=vec4(p*2.0-1.0,0,1);}";
    GLuint p = glCreateProgram();
    glAttachShader(p, sh(GL_VERTEX_SHADER, vs));
    glAttachShader(p, sh(GL_FRAGMENT_SHADER, fs));
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { printf("shader link failed\n"); exit(2); }
    return p;
}

/* every texel is different: x, y and a salt */
static void pattern(unsigned char *p, int w, int h, int salt) {
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++, p += 4) {
            p[0] = (unsigned char)x; p[1] = (unsigned char)y;
            p[2] = (unsigned char)(salt + (x >> 8) * 17 + (y >> 8) * 61); p[3] = 255;
        }
}

static GLuint tex(int w, int h, GLint ifmt, GLenum fmt, const void *data, GLint filter) {
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, ifmt, w, h, 0, fmt, GL_UNSIGNED_BYTE, data);
    return t;
}

static GLuint fbo_tex(GLuint t) {
    GLuint f;
    glGenFramebuffers(1, &f);
    glBindFramebuffer(GL_FRAMEBUFFER, f);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
    return f;
}

/* draw texture t 1:1 into a fresh target and count pixels unlike want */
static int sample_check(GLuint pcopy, GLuint t, int w, int h, const unsigned char *want, int ch) {
    GLuint dst = tex(w, h, GL_RGBA8, GL_RGBA, NULL, GL_NEAREST), f = fbo_tex(dst);
    glViewport(0, 0, w, h);
    glUseProgram(pcopy);
    glBindTexture(GL_TEXTURE_2D, t);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    unsigned char *got = malloc((size_t)w * h * 4);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, got);
    int bad = 0;
    for (int i = 0; i < w * h; i++)
        if (memcmp(got + i * 4, want + i * 4, (size_t)ch)) bad++;
    free(got);
    glDeleteFramebuffers(1, &f);
    glDeleteTextures(1, &dst);
    return bad;
}

static void report(const char *name, int w, int bad) {
    static const char *last;
    if (name != last) { printf("\n%-28s", name); last = name; }
    if (bad) { printf(" %d:BAD(%d)", w, bad); bad_total++; }
    fflush(stdout);
}

int main(void) {
    CGLPixelFormatAttribute a[] = {kCGLPFAOpenGLProfile,
        (CGLPixelFormatAttribute)kCGLOGLPVersion_GL4_Core, kCGLPFAAccelerated, 0};
    CGLPixelFormatObj pf; GLint n; CGLContextObj ctx;
    if (CGLChoosePixelFormat(a, &pf, &n) || CGLCreateContext(pf, NULL, &ctx)) return 2;
    CGLSetCurrentContext(ctx);
    GLuint vao; glGenVertexArrays(1, &vao); glBindVertexArray(vao);
    printf("%s, only failures are listed", (const char *)glGetString(GL_RENDERER));
    chooser_find();
    if (getenv("GLTEX_NEWCAVE")) newcave();
    /* GLTEX_MSAA_STOCK=1: only the multisample buffers get the driver's own mode */
    int msaa_stock = getenv("GLTEX_MSAA_STOCK") != NULL;
    printf("%s", msaa_stock ? ", stock for MSAA buffers only" : "");

    GLuint pcopy = prog("#version 410\nuniform sampler2D s;out vec4 c;"
                        "void main(){c=texelFetch(s,ivec2(gl_FragCoord.xy),0);}");
    GLuint pgen = prog("#version 410\nuniform int salt;out vec4 c;void main(){ivec2 p=ivec2(gl_FragCoord.xy);"
                       "c=vec4(p.x&255,p.y&255,(salt+(p.x>>8)*17+(p.y>>8)*61)&255,255)/255.0;}");

    for (int i = 0; i < NS; i++) {                    /* 1: upload, sample */
        int s = sizes[i];
        unsigned char *p = malloc((size_t)s * s * 4);
        pattern(p, s, s, 3);
        GLuint t = tex(s, s, GL_RGBA8, GL_RGBA, p, GL_NEAREST);
        report("upload rgba8, sample", s, sample_check(pcopy, t, s, s, p, 4));
        glDeleteTextures(1, &t);
        free(p);
    }
    for (int i = 0; i < NS; i++) {                    /* 2: one channel (coverage atlas) */
        int s = sizes[i];
        unsigned char *r = malloc((size_t)s * s), *w = calloc((size_t)s * s, 4);
        for (int y = 0; y < s; y++)
            for (int x = 0; x < s; x++) { r[y * s + x] = (unsigned char)(x + 7 * y); w[(y * s + x) * 4] = r[y * s + x]; }
        GLuint t = tex(s, s, GL_R8, GL_RED, r, GL_NEAREST);
        report("upload r8, sample", s, sample_check(pcopy, t, s, s, w, 1));
        glDeleteTextures(1, &t);
        free(r); free(w);
    }
    {                                                 /* 3: atlas sub-updates, between draws */
        int S = 1024;
        unsigned char *m = calloc((size_t)S * S, 4);
        GLuint t = tex(S, S, GL_RGBA8, GL_RGBA, m, GL_NEAREST);
        static const int icon[] = {12, 16, 24, 32, 48, 64};
        for (int k = 0; k < 6; k++) {
            int s = icon[k];
            for (int j = 0; j < 8; j++) {
                int x0 = j * 100 + 3, y0 = k * 100 + 5;
                unsigned char p[64 * 64 * 4];
                pattern(p, s, s, k * 8 + j + 1);
                glBindTexture(GL_TEXTURE_2D, t);
                glTexSubImage2D(GL_TEXTURE_2D, 0, x0, y0, s, s, GL_RGBA, GL_UNSIGNED_BYTE, p);
                for (int y = 0; y < s; y++) memcpy(m + ((size_t)(y0 + y) * S + x0) * 4, p + y * s * 4, (size_t)s * 4);
            }
            report("atlas sub-updates", s, sample_check(pcopy, t, S, S, m, 4));
        }
        glDeleteTextures(1, &t);
        free(m);
    }
    for (int i = 0; i < NS; i++) {                    /* 4: render to texture, sample */
        int s = sizes[i];
        unsigned char *p = malloc((size_t)s * s * 4);
        pattern(p, s, s, 9);
        GLuint t = tex(s, s, GL_RGBA8, GL_RGBA, NULL, GL_NEAREST), f = fbo_tex(t);
        glViewport(0, 0, s, s);
        glUseProgram(pgen);
        glUniform1i(glGetUniformLocation(pgen, "salt"), 9);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        report("render, then sample", s, sample_check(pcopy, t, s, s, p, 4));
        glDeleteFramebuffers(1, &f);
        glDeleteTextures(1, &t);
        free(p);
    }
    for (int i = 0; i < NS; i++) {                    /* 5: MSAA, resolve, sample */
        int s = sizes[i];
        unsigned char *p = malloc((size_t)s * s * 4);
        pattern(p, s, s, 11);
        GLuint rb, ms, t = tex(s, s, GL_RGBA8, GL_RGBA, NULL, GL_NEAREST), f = fbo_tex(t);
        if (msaa_stock) chooser_stock(1);
        glGenRenderbuffers(1, &rb);
        glBindRenderbuffer(GL_RENDERBUFFER, rb);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_RGBA8, s, s);
        glGenFramebuffers(1, &ms);
        glBindFramebuffer(GL_FRAMEBUFFER, ms);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb);
        glViewport(0, 0, s, s);
        glUseProgram(pgen);
        glUniform1i(glGetUniformLocation(pgen, "salt"), 11);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glFinish();
        if (msaa_stock) chooser_stock(0);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, ms);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, f);
        glBlitFramebuffer(0, 0, s, s, 0, 0, s, s, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        report("msaa4, resolve, sample", s, sample_check(pcopy, t, s, s, p, 4));
        glDeleteFramebuffers(1, &ms);
        glDeleteFramebuffers(1, &f);
        glDeleteRenderbuffers(1, &rb);
        glDeleteTextures(1, &t);
        free(p);
    }
    for (int i = 0; i < NS; i++) {                    /* 6: mipmapped upload, level 0 */
        int s = sizes[i];
        unsigned char *p = malloc((size_t)s * s * 4);
        pattern(p, s, s, 13);
        GLuint t = tex(s, s, GL_RGBA8, GL_RGBA, p, GL_NEAREST_MIPMAP_NEAREST);
        glGenerateMipmap(GL_TEXTURE_2D);
        report("upload, mipmaps, sample", s, sample_check(pcopy, t, s, s, p, 4));
        glDeleteTextures(1, &t);
        free(p);
    }
    printf("\n\n%d failing cases, gl error 0x%x\n", bad_total, glGetError());
    return bad_total != 0;
}
