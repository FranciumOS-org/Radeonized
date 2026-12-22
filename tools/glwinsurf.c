/* glwinsurf: the other paths a browser window takes. Non-square sizes, IOSurface
 * textures both ways (CEF presents through them), partial redraw, copy, blit.
 * cc tools/glwinsurf.c -framework OpenGL -framework IOSurface \
 *    -framework CoreFoundation -Wno-deprecated-declarations -o build/out/glwinsurf */
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <OpenGL/CGLIOSurface.h>
#include <IOSurface/IOSurface.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const int dim[][2] = {{64, 64}, {256, 64}, {64, 256}, {700, 440}, {440, 700},
    {1280, 64}, {64, 1280}, {854, 480}, {1024, 1024}, {1920, 1080}};
#define ND ((int)(sizeof dim / sizeof dim[0]))
static int failed;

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

/* BGRA byte order, every pixel different */
static void px(unsigned char *p, int x, int y, int salt) {
    p[0] = (unsigned char)(salt + (x >> 8) * 17 + (y >> 8) * 61);
    p[1] = (unsigned char)y; p[2] = (unsigned char)x; p[3] = 255;
}

static GLuint pgen, pcopy, prect;

static GLuint target(int w, int h, GLuint *fbo) {
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, NULL);
    if (fbo) {
        glGenFramebuffers(1, fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, *fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
    }
    return t;
}

static void gen(int w, int h, int salt) {
    glViewport(0, 0, w, h);
    glUseProgram(pgen);
    glUniform1i(glGetUniformLocation(pgen, "salt"), salt);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

/* pixels of the bound framebuffer unlike the pattern (salt2 inside the box) */
static int readbad(int w, int h, int salt, const int *box, int salt2) {
    unsigned char *g = malloc((size_t)w * h * 4), e[4];
    glReadPixels(0, 0, w, h, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, g);
    int bad = 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int in = box && x >= box[0] && x < box[0] + box[2] && y >= box[1] && y < box[1] + box[3];
            px(e, x, y, in ? salt2 : salt);
            if (memcmp(g + ((size_t)y * w + x) * 4, e, 4)) bad++;
        }
    free(g);
    return bad;
}

/* draw texture t into a fresh target and compare */
static int sampled_bad(GLuint p, GLenum tt, GLuint t, int w, int h, int salt) {
    GLuint f, d = target(w, h, &f);
    glViewport(0, 0, w, h);
    glUseProgram(p);
    glBindTexture(tt, t);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    int bad = readbad(w, h, salt, NULL, 0);
    glDeleteFramebuffers(1, &f);
    glDeleteTextures(1, &d);
    return bad;
}

static CFNumberRef num(int v) { return CFNumberCreate(NULL, kCFNumberIntType, &v); }

static IOSurfaceRef surface(int w, int h) {
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
                                                         &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(d, kIOSurfaceWidth, num(w));
    CFDictionarySetValue(d, kIOSurfaceHeight, num(h));
    CFDictionarySetValue(d, kIOSurfaceBytesPerElement, num(4));
    CFDictionarySetValue(d, kIOSurfacePixelFormat, num(0x42475241)); /* BGRA */
    return IOSurfaceCreate(d);
}

static int surface_bad(IOSurfaceRef s, int w, int h, int salt) {
    IOSurfaceLock(s, kIOSurfaceLockReadOnly, NULL);
    const unsigned char *b = IOSurfaceGetBaseAddress(s);
    size_t row = IOSurfaceGetBytesPerRow(s);
    unsigned char e[4];
    int bad = 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            px(e, x, y, salt);
            if (memcmp(b + (size_t)y * row + x * 4, e, 4)) bad++;
        }
    IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, NULL);
    return bad;
}

static void say(const char *what, int w, int h, int bad) {
    static const char *last;
    if (what != last) { printf("\n%-30s", what); last = what; }
    if (bad) { printf(" %dx%d:BAD(%d)", w, h, bad); failed++; }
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
    pgen = prog("#version 410\nuniform int salt;out vec4 c;void main(){ivec2 p=ivec2(gl_FragCoord.xy);"
                "c=vec4(p.x&255,p.y&255,(salt+(p.x>>8)*17+(p.y>>8)*61)&255,255)/255.0;}");
    pcopy = prog("#version 410\nuniform sampler2D s;out vec4 c;void main(){c=texelFetch(s,ivec2(gl_FragCoord.xy),0);}");
    prect = prog("#version 410\nuniform sampler2DRect s;out vec4 c;void main(){c=texelFetch(s,ivec2(gl_FragCoord.xy));}");

    for (int i = 0; i < ND; i++) {               /* render, sample */
        int w = dim[i][0], h = dim[i][1];
        GLuint f, t = target(w, h, &f);
        gen(w, h, 5);
        say("render, then sample", w, h, sampled_bad(pcopy, GL_TEXTURE_2D, t, w, h, 5));
        glDeleteFramebuffers(1, &f); glDeleteTextures(1, &t);
    }
    for (int i = 0; i < ND; i++) {               /* scissored redraw keeps the rest */
        int w = dim[i][0], h = dim[i][1], box[4] = {w / 3 + 1, h / 3 + 1, w / 4, h / 4};
        GLuint f, t = target(w, h, &f);
        gen(w, h, 5);
        glFlush();
        glEnable(GL_SCISSOR_TEST);
        glScissor(box[0], box[1], box[2], box[3]);
        gen(w, h, 99);
        glDisable(GL_SCISSOR_TEST);
        say("partial redraw", w, h, readbad(w, h, 5, box, 99));
        glDeleteFramebuffers(1, &f); glDeleteTextures(1, &t);
    }
    for (int i = 0; i < ND; i++) {               /* copy and blit */
        int w = dim[i][0], h = dim[i][1];
        GLuint f, t = target(w, h, &f);
        gen(w, h, 7);
        GLuint c = target(w, h, NULL);
        glBindFramebuffer(GL_FRAMEBUFFER, f);
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
        say("copy to texture", w, h, sampled_bad(pcopy, GL_TEXTURE_2D, c, w, h, 7));
        GLuint f2, b = target(w, h, &f2);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, f);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, f2);
        glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        say("blit", w, h, sampled_bad(pcopy, GL_TEXTURE_2D, b, w, h, 7));
        glDeleteFramebuffers(1, &f); glDeleteFramebuffers(1, &f2);
        glDeleteTextures(1, &t); glDeleteTextures(1, &c); glDeleteTextures(1, &b);
    }
    for (int i = 0; i < ND; i++) {               /* IOSurface: CPU writes, GPU samples */
        int w = dim[i][0], h = dim[i][1];
        IOSurfaceRef s = surface(w, h);
        IOSurfaceLock(s, 0, NULL);
        unsigned char *m = IOSurfaceGetBaseAddress(s);
        size_t row = IOSurfaceGetBytesPerRow(s);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) px(m + (size_t)y * row + x * 4, x, y, 21);
        IOSurfaceUnlock(s, 0, NULL);
        GLuint t;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_RECTANGLE, t);
        CGLError e = CGLTexImageIOSurface2D(ctx, GL_TEXTURE_RECTANGLE, GL_RGBA8, w, h, GL_BGRA,
                                            GL_UNSIGNED_INT_8_8_8_8_REV, s, 0);
        say("IOSurface cpu to gpu", w, h, e ? -1 : sampled_bad(prect, GL_TEXTURE_RECTANGLE, t, w, h, 21));
        /* and the other way: render into it, CPU reads */
        GLuint f;
        glGenFramebuffers(1, &f);
        glBindFramebuffer(GL_FRAMEBUFFER, f);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_RECTANGLE, t, 0);
        gen(w, h, 33);
        glFinish();
        say("IOSurface gpu to cpu", w, h, e ? -1 : surface_bad(s, w, h, 33));
        glDeleteFramebuffers(1, &f); glDeleteTextures(1, &t);
        CFRelease(s);
    }
    printf("\n\n%d failing cases, gl error 0x%x\n", failed, glGetError());
    return failed != 0;
}
