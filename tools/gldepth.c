/* gldepth: does a depth clear reach every pixel, per size and format?
 * Clears, reads the whole buffer back, then depth-tests a full-screen triangle
 * in front of the clear value: a pixel stays black if the test sees wrong depth.
 * cc tools/gldepth.c -framework OpenGL -Wno-deprecated-declarations -o build/out/gldepth */
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static GLuint draw_pr, samp_pr;

/* what a shader sees: copy the depth texture through a sampler into R32F */
static long sampled(GLuint d, GLuint fbo, int w, int h, float clear) {
    GLuint f2, r;
    glGenFramebuffers(1, &f2); glBindFramebuffer(GL_FRAMEBUFFER, f2);
    glGenTextures(1, &r); glBindTexture(GL_TEXTURE_2D, r);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, w, h, 0, GL_RED, GL_FLOAT, NULL);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, r, 0);
    glBindTexture(GL_TEXTURE_2D, d);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glUseProgram(samp_pr); glDrawArrays(GL_TRIANGLES, 0, 3);
    float *z = malloc((size_t)w * h * 4);
    glReadPixels(0, 0, w, h, GL_RED, GL_FLOAT, z);
    long bad = 0;
    for (long i = 0; i < (long)w * h; i++) bad += fabsf(z[i] - clear) > 0.001f;
    free(z);
    glDeleteFramebuffers(1, &f2); glDeleteTextures(1, &r);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    return bad;
}

static void run(GLenum depth, int w, int h, float clear) {
    GLuint fbo, c, d;
    glGenFramebuffers(1, &fbo); glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glGenTextures(1, &c); glBindTexture(GL_TEXTURE_2D, c);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, c, 0);
    int s = depth == GL_DEPTH24_STENCIL8;
    glGenTextures(1, &d); glBindTexture(GL_TEXTURE_2D, d);
    glTexImage2D(GL_TEXTURE_2D, 0, depth, w, h, 0, s ? GL_DEPTH_STENCIL : GL_DEPTH_COMPONENT,
                 s ? GL_UNSIGNED_INT_24_8 : GL_FLOAT, NULL);
    glFramebufferTexture2D(GL_FRAMEBUFFER, s ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT,
                           GL_TEXTURE_2D, d, 0);
    glViewport(0, 0, w, h);
    glClearColor(0, 0, 0, 1); glClearDepth(clear);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glFinish();
    long samp = sampled(d, fbo, w, h, clear);   /* first: nothing has read it yet */

    float *z = malloc((size_t)w * h * 4);
    glReadPixels(0, 0, w, h, GL_DEPTH_COMPONENT, GL_FLOAT, z);
    long bad = 0; int x0 = w, y0 = h, x1 = -1, y1 = -1; float got = clear;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (fabsf(z[y * w + x] - clear) > 0.001f) {
                bad++; got = z[y * w + x];
                if (x < x0) x0 = x; if (x > x1) x1 = x;
                if (y < y0) y0 = y; if (y > y1) y1 = y;
            }

    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS); glUseProgram(draw_pr);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisable(GL_DEPTH_TEST);
    unsigned char *p = malloc((size_t)w * h * 4);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, p);
    long black = 0;
    for (long i = 0; i < (long)w * h; i++) black += p[i * 4 + 1] < 128;

    printf("%-5s %4dx%-4d clear=%.1f  sampled wrong=%-8ld readback wrong=%-8ld", s ? "d24s8" : "d32f",
           w, h, clear, samp, bad);
    if (bad) printf(" (x %d..%d y %d..%d, got %.3f)", x0, x1, y0, y1, got);
    printf("  draw rejected=%ld err=0x%x\n", black, glGetError());
    fflush(stdout);
    free(z); free(p);
    glDeleteFramebuffers(1, &fbo); glDeleteTextures(1, &c); glDeleteTextures(1, &d);
}

static GLuint shader(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL); glCompileShader(s);
    return s;
}

int main(void) {
    alarm(40);
    CGLPixelFormatAttribute a[] = {
        kCGLPFAAccelerated, kCGLPFAOpenGLProfile,
        (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core, 0};
    CGLPixelFormatObj pf; GLint n; CGLContextObj ctx;
    if (CGLChoosePixelFormat(a, &pf, &n) || !pf || CGLCreateContext(pf, NULL, &ctx)) return 2;
    CGLSetCurrentContext(ctx);
    /* triangle covering the screen at window depth 0.25 */
    GLuint pr = glCreateProgram();
    glAttachShader(pr, shader(GL_VERTEX_SHADER,
        "#version 150\nvoid main(){vec2 p=vec2((gl_VertexID&1)*4-1,(gl_VertexID&2)*2-1);"
        "gl_Position=vec4(p,-0.5,1.0);}"));
    glAttachShader(pr, shader(GL_FRAGMENT_SHADER,
        "#version 150\nout vec4 o;void main(){o=vec4(0,1,0,1);}"));
    glLinkProgram(pr); draw_pr = pr;
    samp_pr = glCreateProgram();
    glAttachShader(samp_pr, shader(GL_VERTEX_SHADER,
        "#version 150\nvoid main(){vec2 p=vec2((gl_VertexID&1)*4-1,(gl_VertexID&2)*2-1);"
        "gl_Position=vec4(p,0.0,1.0);}"));
    glAttachShader(samp_pr, shader(GL_FRAGMENT_SHADER,
        "#version 150\nuniform sampler2D t;out float o;"
        "void main(){o=texelFetch(t,ivec2(gl_FragCoord.xy),0).r;}"));
    glLinkProgram(samp_pr);
    GLuint vao; glGenVertexArrays(1, &vao); glBindVertexArray(vao);

    static const int size[][2] = {{256, 256}, {1024, 1024}, {1280, 720}, {1600, 900},
        {1920, 1080}, {1920, 1200}, {2048, 2048}, {2560, 1440}, {3840, 2160}};
    for (int f = 0; f < 2; f++)
        for (int i = 0; i < 9; i++)
            run(f ? GL_DEPTH24_STENCIL8 : GL_DEPTH_COMPONENT32F, size[i][0], size[i][1], 0.5f);
    run(GL_DEPTH_COMPONENT32F, 1920, 1080, 1.0f);
    return 0;
}
