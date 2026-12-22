/* gldraw: which window setup makes the kernel refuse to map the drawable?
 * Each case runs in its own process, so a client kill is one FAIL line.
 * cc -fobjc-arc tools/gldraw.m -framework Cocoa -framework OpenGL \
 *    -Wno-deprecated-declarations -o build/out/gldraw
 * gldraw            all cases
 * gldraw <n>        one case */
#import <Cocoa/Cocoa.h>
#import <OpenGL/gl3.h>
#include <spawn.h>
#include <sys/wait.h>
#include <mach-o/dyld.h>

extern char **environ;

enum { CORE = 1, DEPTH = 2, STENCIL = 4, HIDDEN = 8, MSAA = 16, RESIZE = 32, SYNC = 64 };
static const struct { int w, h, f; } cases[] = {
    {320, 240, 0},
    {854, 480, 0},
    {856, 480, 0},
    {320, 240, CORE},
    {854, 480, CORE},
    {320, 240, DEPTH},
    {854, 480, CORE | DEPTH},
    {854, 480, CORE | DEPTH | STENCIL},
    {854, 480, CORE | DEPTH | STENCIL | SYNC},
    {854, 480, CORE | DEPTH | STENCIL | HIDDEN},
    {854, 480, CORE | DEPTH | STENCIL | RESIZE},
    {1280, 720, CORE | DEPTH | STENCIL},
    {1920, 1000, CORE | DEPTH | STENCIL},
    {854, 480, CORE | MSAA},
};
#define NCASES ((int)(sizeof cases / sizeof cases[0]))

static void pump(double s) {
    NSDate *end = [NSDate dateWithTimeIntervalSinceNow:s];
    while ([end timeIntervalSinceNow] > 0) {
        NSEvent *e = [NSApp nextEventMatchingMask:NSEventMaskAny
            untilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]
               inMode:NSDefaultRunLoopMode dequeue:YES];
        if (e) [NSApp sendEvent:e];
    }
}

static int one(int n) {
    int f = cases[n].f, w = cases[n].w, h = cases[n].h;
    alarm(10);
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
    NSOpenGLPixelFormatAttribute a[24];
    int i = 0;
    a[i++] = NSOpenGLPFAAccelerated; a[i++] = NSOpenGLPFADoubleBuffer;
    a[i++] = NSOpenGLPFAColorSize; a[i++] = 24;
    a[i++] = NSOpenGLPFAAlphaSize; a[i++] = 8;
    if (f & CORE) { a[i++] = NSOpenGLPFAOpenGLProfile; a[i++] = NSOpenGLProfileVersion4_1Core; }
    if (f & DEPTH) { a[i++] = NSOpenGLPFADepthSize; a[i++] = 24; }
    if (f & STENCIL) { a[i++] = NSOpenGLPFAStencilSize; a[i++] = 8; }
    if (f & MSAA) {
        a[i++] = NSOpenGLPFASampleBuffers; a[i++] = 1;
        a[i++] = NSOpenGLPFASamples; a[i++] = 4;
    }
    a[i] = 0;
    NSWindow *win = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, w, h)
        styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskResizable
          backing:NSBackingStoreBuffered defer:NO];
    win.releasedWhenClosed = NO;
    win.level = NSFloatingWindowLevel;
    if (!(f & HIDDEN)) { [win makeKeyAndOrderFront:nil]; [NSApp activateIgnoringOtherApps:YES]; }
    NSOpenGLPixelFormat *pf = [[NSOpenGLPixelFormat alloc] initWithAttributes:a];
    NSOpenGLContext *gl = pf ? [[NSOpenGLContext alloc] initWithFormat:pf shareContext:nil] : nil;
    if (!gl) return 3;
    gl.view = win.contentView;
    [gl makeCurrentContext];
    GLint interval = (f & SYNC) != 0;
    [gl setValues:&interval forParameter:NSOpenGLContextParameterSwapInterval];
    int first = -1;
    GLenum err = GL_NO_ERROR, e;
    const char *where = "setup";
#define CHECK(x) while ((e = glGetError())) if (!err) err = e, where = x, first = frame
    int frame = 0;
    CHECK("setup");
    for (; frame < 30; frame++) {
        if ((f & RESIZE) && frame == 10) [win setContentSize:NSMakeSize(1001, 563)];
        [gl update];
        glClearColor(0, 0.6f, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
        CHECK("clear");
        [gl flushBuffer];
        CHECK("present");
        pump(0.016);
    }
    glFinish();
    CHECK("finish");
    if (err) printf("    case %d: error 0x%x after %s, frame %d, fbo 0x%x\n", n, err, where, first,
                    glCheckFramebufferStatus(GL_FRAMEBUFFER));
    fflush(stdout);
    [gl clearDrawable];
    [win close];
    return err == GL_NO_ERROR ? 0 : 4;
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc > 1) {
            int n = atoi(argv[1]);
            return n >= 0 && n < NCASES ? one(n) : 2;
        }
        char self[1024];
        uint32_t len = sizeof self;
        if (_NSGetExecutablePath(self, &len)) return 2;
        int bad = 0;
        for (int n = 0; n < NCASES; n++) {
            char num[8];
            snprintf(num, sizeof num, "%d", n);
            char *av[] = {self, num, NULL};
            pid_t pid;
            int st = 0;
            if (posix_spawn(&pid, self, NULL, NULL, av, environ)) return 2;
            waitpid(pid, &st, 0);
            int f = cases[n].f;
            printf("%2d %4dx%-4d%s%s%s%s%s%s%s  ", n, cases[n].w, cases[n].h,
                   f & CORE ? " core" : "", f & DEPTH ? " depth" : "",
                   f & STENCIL ? " stencil" : "", f & MSAA ? " msaa4" : "",
                   f & SYNC ? " vsync" : "", f & HIDDEN ? " hidden" : "",
                   f & RESIZE ? " resize" : "");
            if (WIFEXITED(st) && !WEXITSTATUS(st)) printf("ok\n");
            else if (WIFSIGNALED(st)) printf("FAIL signal %d\n", WTERMSIG(st)), bad++;
            else printf("FAIL exit %d\n", WEXITSTATUS(st)), bad++;
            fflush(stdout);
        }
        printf("%d of %d failed\n", bad, NCASES);
        return bad != 0;
    }
}
