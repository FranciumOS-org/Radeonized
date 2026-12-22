/* How long does one indexed draw take in OpenGL, and what changes it?
 * Offscreen, core profile. clang -arch x86_64 -fobjc-arc tools/gldrawperf.m -framework Cocoa -framework OpenGL -o build/out/gldrawperf */
#import <Cocoa/Cocoa.h>
#import <OpenGL/OpenGL.h>
#import <OpenGL/gl3.h>
#include <mach/mach_time.h>
static double now(void) { static mach_timebase_info_data_t tb; if (!tb.denom) mach_timebase_info(&tb);
    return (double)mach_absolute_time() * tb.numer / tb.denom / 1e9; }
static GLuint sh(GLenum t, const char *s) { GLuint o = glCreateShader(t); glShaderSource(o, 1, &s, 0); glCompileShader(o); return o; }
static void run(const char *name, GLenum usage, GLenum type, int count, int kind, int draws, int update) {
    static uint32_t i32[400000]; static uint16_t i16[400000];
    for (int i = 0; i < count; i++) { i32[i] = (uint32_t)(i % 3000); i16[i] = (uint16_t)(i % 3000); }
    GLuint ib; glGenBuffers(1, &ib); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib);
    size_t bytes = (size_t)count * (type == GL_UNSIGNED_INT ? 4 : 2);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)bytes, type == GL_UNSIGNED_INT ? (void *)i32 : (void *)i16, usage);
    for (int pass = 0; pass < 2; pass++) {
        double a = now();
        for (int d = 0; d < draws; d++) {
            if (update && d % 64 == 0) glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, 4, i32);
            if (kind == 0) glDrawElements(GL_TRIANGLES, count, type, 0);
            else if (kind == 1) glDrawElementsBaseVertex(GL_TRIANGLES, count, type, 0, d % 16);
            else glDrawElementsInstancedBaseVertex(GL_TRIANGLES, count, type, 0, 1, d % 16);
        }
        double b = now(); glFinish(); double c = now();
        if (pass) printf("%-34s count %6d  cpu %7.1f us/draw  total %7.1f  err 0x%x\n", name, count,
                         (b - a) * 1e6 / draws, (c - a) * 1e6 / draws, glGetError());
    }
    glDeleteBuffers(1, &ib);
}
int main(void) {
    CGLPixelFormatAttribute at[] = { kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_GL4_Core,
                                     kCGLPFAAccelerated, 0 };
    CGLPixelFormatObj pf; GLint n; CGLContextObj cx;
    if (CGLChoosePixelFormat(at, &pf, &n) || CGLCreateContext(pf, 0, &cx)) { puts("no context"); return 1; }
    CGLSetCurrentContext(cx);
    printf("%s\n", glGetString(GL_RENDERER));
    GLuint fb, rb; glGenFramebuffers(1, &fb); glBindFramebuffer(GL_FRAMEBUFFER, fb);
    glGenRenderbuffers(1, &rb); glBindRenderbuffer(GL_RENDERBUFFER, rb); glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, 64, 64);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb); glViewport(0, 0, 64, 64);
    GLuint p = glCreateProgram();
    glAttachShader(p, sh(GL_VERTEX_SHADER, "#version 410 core\nlayout(location=0) in vec3 v; void main(){gl_Position=vec4(v,1);}"));
    glAttachShader(p, sh(GL_FRAGMENT_SHADER, "#version 410 core\nout vec4 c; void main(){c=vec4(1);}"));
    glLinkProgram(p); glUseProgram(p);
    GLuint va, vb; glGenVertexArrays(1, &va); glBindVertexArray(va);
    static float verts[3 * 4096];
    glGenBuffers(1, &vb); glBindBuffer(GL_ARRAY_BUFFER, vb); glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, 0); glEnableVertexAttribArray(0);
#define T(name, on, off) on; run(name, GL_STATIC_DRAW, GL_UNSIGNED_INT, 3000, 2, 2000, 0); off
    T("baseline", (void)0, (void)0);
    T("provoking first vertex", glProvokingVertex(GL_FIRST_VERTEX_CONVENTION), glProvokingVertex(GL_LAST_VERTEX_CONVENTION));
    T("primitive restart", (glEnable(GL_PRIMITIVE_RESTART), glPrimitiveRestartIndex(0xffffffffu)), glDisable(GL_PRIMITIVE_RESTART));
    T("depth clamp", glEnable(GL_DEPTH_CLAMP), glDisable(GL_DEPTH_CLAMP));
    T("polygon offset", glEnable(GL_POLYGON_OFFSET_FILL), glDisable(GL_POLYGON_OFFSET_FILL));
    T("rasterizer discard", glEnable(GL_RASTERIZER_DISCARD), glDisable(GL_RASTERIZER_DISCARD));
    GLuint q; glGenQueries(1, &q);
    T("occlusion query", glBeginQuery(GL_SAMPLES_PASSED, q), glEndQuery(GL_SAMPLES_PASSED));
    T("flat varying", (void)0, (void)0);
    /* a vertex shader that reads its ids, and a flat output */
    GLuint p2 = glCreateProgram();
    glAttachShader(p2, sh(GL_VERTEX_SHADER, "#version 410 core\nlayout(location=0) in vec3 v; flat out int id; void main(){id=gl_VertexID+gl_InstanceID; gl_Position=vec4(v,1);}"));
    glAttachShader(p2, sh(GL_FRAGMENT_SHADER, "#version 410 core\nflat in int id; out vec4 c; void main(){c=vec4(float(id&1));}"));
    glLinkProgram(p2); glUseProgram(p2);
    T("flat int out + gl_VertexID", (void)0, (void)0);
    glUseProgram(p);
    static float colors[4 * 4096]; GLuint vb2; glGenBuffers(1, &vb2); glBindBuffer(GL_ARRAY_BUFFER, vb2);
    glBufferData(GL_ARRAY_BUFFER, sizeof(colors), colors, GL_STATIC_DRAW);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 0, 0); glEnableVertexAttribArray(1); glVertexAttribDivisor(1, 1);
    T("instanced attribute", (void)0, (void)0);
    glDisableVertexAttribArray(1);
    return 0;
}
