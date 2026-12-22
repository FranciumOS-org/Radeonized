/* gltest: offscreen OpenGL checked by reading pixels back.
 * cc tools/gltest.c -framework OpenGL -Wno-deprecated-declarations -o build/out/gltest
 * gltest [core]   — stops itself after 10 s. Prints each step before running it. */
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define W 256
static unsigned char px[W * W * 4];
static int fails;

static void step(const char *s) { printf("%-28s", s); fflush(stdout); }

/* count pixels that differ from want by more than 2 in any channel */
static void check(int x0, int y0, int x1, int y1, int r, int g, int b) {
    glReadPixels(0, 0, W, W, GL_RGBA, GL_UNSIGNED_BYTE, px);
    int bad = 0;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            unsigned char *p = px + (y * W + x) * 4;
            if (abs(p[0] - r) > 2 || abs(p[1] - g) > 2 || abs(p[2] - b) > 2) bad++;
        }
    unsigned char *c = px + (y0 * W + x0) * 4;
    printf("%s wrong=%d/%d first=%d,%d,%d err=0x%x\n", bad ? "FAIL" : "ok",
           bad, (x1 - x0) * (y1 - y0), c[0], c[1], c[2], glGetError());
    fails += bad != 0;
}

static void quad(float z) {
    glBegin(GL_TRIANGLE_STRIP);
    glTexCoord2f(0, 0); glVertex3f(-1, -1, z);
    glTexCoord2f(1, 0); glVertex3f(1, -1, z);
    glTexCoord2f(0, 1); glVertex3f(-1, 1, z);
    glTexCoord2f(1, 1); glVertex3f(1, 1, z);
    glEnd();
}

int main(int argc, char **argv) {
    int core = argc > 1 && !strcmp(argv[1], "core");
    alarm(10);
    CGLPixelFormatAttribute a[] = {
        kCGLPFAAccelerated, kCGLPFAOpenGLProfile,
        (CGLPixelFormatAttribute)(core ? kCGLOGLPVersion_3_2_Core : kCGLOGLPVersion_Legacy), 0};
    CGLPixelFormatObj pf; GLint n; CGLContextObj ctx;
    CGLError e = CGLChoosePixelFormat(a, &pf, &n);
    if (e || !pf) { printf("no accelerated pixel format: %s\n", CGLErrorString(e)); return 2; }
    e = CGLCreateContext(pf, NULL, &ctx);
    if (e) { printf("no context: %s\n", CGLErrorString(e)); return 2; }
    CGLSetCurrentContext(ctx);
    printf("renderer: %s\nversion:  %s\n", glGetString(GL_RENDERER), glGetString(GL_VERSION));

    GLuint fbo, rb, depth;
    glGenFramebuffers(1, &fbo); glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glGenRenderbuffers(1, &rb); glBindRenderbuffer(GL_RENDERBUFFER, rb);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, W, W);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb);
    glGenRenderbuffers(1, &depth); glBindRenderbuffer(GL_RENDERBUFFER, depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, W, W);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
    printf("fbo status: 0x%x\n", glCheckFramebufferStatus(GL_FRAMEBUFFER));
    glViewport(0, 0, W, W);

    step("clear"); glClearColor(1, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    check(0, 0, W, W, 255, 0, 0);

    if (core) { printf("core: clear only\n"); return fails != 0; }

    step("draw"); glColor3f(0, 1, 0); quad(0);
    check(0, 0, W, W, 0, 255, 0);

    step("depth test");
    glEnable(GL_DEPTH_TEST); glClear(GL_DEPTH_BUFFER_BIT);
    glColor3f(0, 0, 1); quad(-0.5f);
    glColor3f(1, 1, 0); quad(0.5f);      /* farther: must not show */
    glDisable(GL_DEPTH_TEST);
    check(0, 0, W, W, 0, 0, 255);

    static unsigned char tex[W * W * 4];
    for (int y = 0; y < W; y++)
        for (int x = 0; x < W; x++) {
            unsigned char *p = tex + (y * W + x) * 4;
            p[0] = x; p[1] = y; p[2] = 7; p[3] = 255;
        }
    GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, W, 0, GL_RGBA, GL_UNSIGNED_BYTE, tex);
    glEnable(GL_TEXTURE_2D); glColor3f(1, 1, 1);
    step("texture"); quad(0);
    glReadPixels(0, 0, W, W, GL_RGBA, GL_UNSIGNED_BYTE, px);
    int bad = 0;
    for (int i = 0; i < W * W * 4; i++) bad += px[i] != tex[i];
    printf("%s wrong bytes=%d err=0x%x\n", bad ? "FAIL" : "ok", bad, glGetError());
    fails += bad != 0;
    glDisable(GL_TEXTURE_2D);

    step("shader");
    const char *fs = "void main(){gl_FragColor=vec4(0.0,1.0,1.0,1.0);}";
    GLuint s = glCreateShader(GL_FRAGMENT_SHADER), pr = glCreateProgram();
    glShaderSource(s, 1, &fs, NULL); glCompileShader(s);
    glAttachShader(pr, s); glLinkProgram(pr); glUseProgram(pr); quad(0);
    check(0, 0, W, W, 0, 255, 255);

    printf("%d failed\n", fails);
    return fails != 0;
}
