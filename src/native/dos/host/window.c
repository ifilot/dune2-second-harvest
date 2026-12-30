/* The window: shows MachineFrame with OpenGL and turns events of GLFW into
 * scan codes and mouse events.
 *
 * The picture and its
 * palette are two textures, joined in the shader; moves of the mouse are
 * kept back and passed on once, but always before a button or key; on
 * Windows the events are fetched for at most 2 ms (platform/events.c); F11
 * is obeyed after the events, not in the callback.
 *
 * TIME. The machine calls window_present 70 times a second and waits for
 * it. So the swap interval is 0, a picture equal to the last one is not
 * drawn, and after a slow swap pictures are left out until as much time has
 * gone by as it took. A picture left out is made up for by the next call. */
#include "host.h"

#ifndef HOST_NO_WINDOW
#include "../../platform/events.h"
#include <GL/glew.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int x, y, w, h;
} Rect;

static struct {
    GLFWwindow *window;
    bool tall;
    GLuint program, vao, textures[2];

    MachineFrame shown;
    bool any;   /* shown holds a picture */
    bool stale; /* the window has lost it */
    int shown_w, shown_h;
    double rest; /* no drawing before this time */
#ifdef WINDOW_TEST /* scroll_real.py; on Windows the window is never shown */
    unsigned pictures;
    double drawing;
#endif

    bool given; /* the window is the launcher's */
    HostPlace *place;
    HostPlace own;
    bool toggle;
    uint8_t down[GLFW_KEY_LAST + 1];

    /* A move not passed on yet, in window units. */
    bool moved;
    double x, y;

    bool lock_pressed; /* a lock key came in this round of events */
} w;

static void report(int code, const char *message)
{
    fprintf(stderr, "GLFW %d: %s\n", code, message);
}

/* ---- The place of the picture ---- */

/* Whole window pixels for one of the screen, in the middle. A tall picture
 * has 6/5 of the height, so its rows are not all equally high. */
static Rect picture(int width, int height)
{
    int high = w.tall ? 240 : MACHINE_HEIGHT;
    int scale = width / MACHINE_WIDTH < height / high ? width / MACHINE_WIDTH
                                                      : height / high;
    Rect r;

    if (scale < 1) scale = 1;
    r.w = MACHINE_WIDTH * scale;
    r.h = high * scale;
    r.x = (width - r.w) / 2;
    r.y = (height - r.h) / 2;
    return r;
}

static int cut(int value, int most)
{
    return value < 0 ? 0 : value > most ? most : value;
}

/* The screen place of a place in the window. The pointer of DOS could not
 * leave the screen, so a place outside becomes the nearest one inside. */
static void screen_place(double x, double y, int *sx, int *sy)
{
    int ww, wh, fw, fh;
    Rect r;

    glfwGetWindowSize(w.window, &ww, &wh);
    glfwGetFramebufferSize(w.window, &fw, &fh);
    if (!ww || !wh || !fw || !fh) {
        host_pointer(sx, sy, &(unsigned){0});
        return;
    }
    r = picture(fw, fh);
    x = x * fw / ww - r.x;
    y = y * fh / wh - r.y;
    *sx = x < 0 ? 0 : cut((int)(x * MACHINE_WIDTH / r.w), MACHINE_WIDTH - 1);
    *sy = y < 0 ? 0 : cut((int)(y * MACHINE_HEIGHT / r.h), MACHINE_HEIGHT - 1);
}

void window_pointer(int x, int y)
{
    int ww, wh, fw, fh;
    Rect r;

    w.moved = false;
    if (!glfwGetWindowAttrib(w.window, GLFW_FOCUSED)) return;
    glfwGetWindowSize(w.window, &ww, &wh);
    glfwGetFramebufferSize(w.window, &fw, &fh);
    if (!fw || !fh) return;
    r = picture(fw, fh);
    glfwSetCursorPos(w.window,
                     (r.x + (x + .5) * r.w / MACHINE_WIDTH) * ww / fw,
                     (r.y + (y + .5) * r.h / MACHINE_HEIGHT) * wh / fh);
}

/* ---- Mouse ---- */

static void flush_motion(void)
{
    int x, y, old_x, old_y;
    unsigned buttons;

    if (!w.moved) return;
    w.moved = false;
    screen_place(w.x, w.y, &x, &y);
    host_pointer(&old_x, &old_y, &buttons);
    if (x != old_x || y != old_y) host_mouse(x, y, buttons);
}

static void motion(GLFWwindow *window, double x, double y)
{
    (void)window;
    w.moved = true;
    w.x = x;
    w.y = y;
}

static void mouse(GLFWwindow *window, int key, int mode, int mods)
{
    int x, y;
    unsigned buttons, bit;

    (void)window, (void)mods;
    if (key > GLFW_MOUSE_BUTTON_MIDDLE) return;
    flush_motion();
    host_pointer(&x, &y, &buttons);
    bit = 1u << key; /* left, right, middle: as INT 33h counts */
    host_mouse(x, y, mode == GLFW_PRESS ? buttons | bit : buttons & ~bit);
}

/* ---- Keyboard ---- */

#define E0 0x100

/* Scan codes of set 1. GLFW names a key by its place on a US keyboard, as
 * the scan code does. */
static const uint16_t codes[GLFW_KEY_LAST + 1] = {
    [GLFW_KEY_ESCAPE] = 0x01,
    [GLFW_KEY_1] = 0x02,
    [GLFW_KEY_2] = 0x03,
    [GLFW_KEY_3] = 0x04,
    [GLFW_KEY_4] = 0x05,
    [GLFW_KEY_5] = 0x06,
    [GLFW_KEY_6] = 0x07,
    [GLFW_KEY_7] = 0x08,
    [GLFW_KEY_8] = 0x09,
    [GLFW_KEY_9] = 0x0a,
    [GLFW_KEY_0] = 0x0b,
    [GLFW_KEY_MINUS] = 0x0c,
    [GLFW_KEY_EQUAL] = 0x0d,
    [GLFW_KEY_BACKSPACE] = 0x0e,
    [GLFW_KEY_TAB] = 0x0f,
    [GLFW_KEY_Q] = 0x10,
    [GLFW_KEY_W] = 0x11,
    [GLFW_KEY_E] = 0x12,
    [GLFW_KEY_R] = 0x13,
    [GLFW_KEY_T] = 0x14,
    [GLFW_KEY_Y] = 0x15,
    [GLFW_KEY_U] = 0x16,
    [GLFW_KEY_I] = 0x17,
    [GLFW_KEY_O] = 0x18,
    [GLFW_KEY_P] = 0x19,
    [GLFW_KEY_LEFT_BRACKET] = 0x1a,
    [GLFW_KEY_RIGHT_BRACKET] = 0x1b,
    [GLFW_KEY_ENTER] = 0x1c,
    [GLFW_KEY_LEFT_CONTROL] = 0x1d,
    [GLFW_KEY_A] = 0x1e,
    [GLFW_KEY_S] = 0x1f,
    [GLFW_KEY_D] = 0x20,
    [GLFW_KEY_F] = 0x21,
    [GLFW_KEY_G] = 0x22,
    [GLFW_KEY_H] = 0x23,
    [GLFW_KEY_J] = 0x24,
    [GLFW_KEY_K] = 0x25,
    [GLFW_KEY_L] = 0x26,
    [GLFW_KEY_SEMICOLON] = 0x27,
    [GLFW_KEY_APOSTROPHE] = 0x28,
    [GLFW_KEY_GRAVE_ACCENT] = 0x29,
    [GLFW_KEY_LEFT_SHIFT] = 0x2a,
    [GLFW_KEY_BACKSLASH] = 0x2b,
    [GLFW_KEY_Z] = 0x2c,
    [GLFW_KEY_X] = 0x2d,
    [GLFW_KEY_C] = 0x2e,
    [GLFW_KEY_V] = 0x2f,
    [GLFW_KEY_B] = 0x30,
    [GLFW_KEY_N] = 0x31,
    [GLFW_KEY_M] = 0x32,
    [GLFW_KEY_COMMA] = 0x33,
    [GLFW_KEY_PERIOD] = 0x34,
    [GLFW_KEY_SLASH] = 0x35,
    [GLFW_KEY_RIGHT_SHIFT] = 0x36,
    [GLFW_KEY_KP_MULTIPLY] = 0x37,
    [GLFW_KEY_LEFT_ALT] = 0x38,
    [GLFW_KEY_SPACE] = 0x39,
    [GLFW_KEY_CAPS_LOCK] = 0x3a,
    [GLFW_KEY_F1] = 0x3b,
    [GLFW_KEY_F2] = 0x3c,
    [GLFW_KEY_F3] = 0x3d,
    [GLFW_KEY_F4] = 0x3e,
    [GLFW_KEY_F5] = 0x3f,
    [GLFW_KEY_F6] = 0x40,
    [GLFW_KEY_F7] = 0x41,
    [GLFW_KEY_F8] = 0x42,
    [GLFW_KEY_F9] = 0x43,
    [GLFW_KEY_F10] = 0x44,
    [GLFW_KEY_NUM_LOCK] = 0x45,
    [GLFW_KEY_SCROLL_LOCK] = 0x46,
    [GLFW_KEY_KP_7] = 0x47,
    [GLFW_KEY_KP_8] = 0x48,
    [GLFW_KEY_KP_9] = 0x49,
    [GLFW_KEY_KP_SUBTRACT] = 0x4a,
    [GLFW_KEY_KP_4] = 0x4b,
    [GLFW_KEY_KP_5] = 0x4c,
    [GLFW_KEY_KP_6] = 0x4d,
    [GLFW_KEY_KP_ADD] = 0x4e,
    [GLFW_KEY_KP_1] = 0x4f,
    [GLFW_KEY_KP_2] = 0x50,
    [GLFW_KEY_KP_3] = 0x51,
    [GLFW_KEY_KP_0] = 0x52,
    [GLFW_KEY_KP_DECIMAL] = 0x53,
    [GLFW_KEY_WORLD_2] = 0x56,
    [GLFW_KEY_F12] = 0x58,
    [GLFW_KEY_KP_ENTER] = E0 | 0x1c,
    [GLFW_KEY_RIGHT_CONTROL] = E0 | 0x1d,
    [GLFW_KEY_KP_DIVIDE] = E0 | 0x35,
    [GLFW_KEY_RIGHT_ALT] = E0 | 0x38,
    [GLFW_KEY_HOME] = E0 | 0x47,
    [GLFW_KEY_UP] = E0 | 0x48,
    [GLFW_KEY_PAGE_UP] = E0 | 0x49,
    [GLFW_KEY_LEFT] = E0 | 0x4b,
    [GLFW_KEY_RIGHT] = E0 | 0x4d,
    [GLFW_KEY_END] = E0 | 0x4f,
    [GLFW_KEY_DOWN] = E0 | 0x50,
    [GLFW_KEY_PAGE_DOWN] = E0 | 0x51,
    [GLFW_KEY_INSERT] = E0 | 0x52,
    [GLFW_KEY_DELETE] = E0 | 0x53,
};

static void send(const uint8_t *bytes, int count)
{
    while (count--) host_key(*bytes++);
}

/* The two keys that are more than a code and its break code. */
static bool special_key(int key, int mode, int mods)
{
    static const uint8_t pause[] = {0xe1, 0x1d, 0x45, 0xe1, 0x9d, 0xc5};
    static const uint8_t control_pause[] = {0xe0, 0x46, 0xe0, 0xc6};
    static const uint8_t print_down[] = {0xe0, 0x2a, 0xe0, 0x37};
    static const uint8_t print_up[] = {0xe0, 0xb7, 0xe0, 0xaa};

    if (key == GLFW_KEY_PAUSE) {
        if (mode != GLFW_PRESS) return true;
        if (mods & GLFW_MOD_CONTROL)
            send(control_pause, sizeof control_pause);
        else
            send(pause, sizeof pause);
        return true;
    }
    if (key == GLFW_KEY_PRINT_SCREEN) {
        if (mode == GLFW_RELEASE)
            send(print_up, sizeof print_up);
        else
            send(print_down, sizeof print_down);
        return true;
    }
    return false;
}

/* Caps Lock and Num Lock may have been turned before the start or in
 * another window. The bits of the BIOS follow the host with each key,
 * except while a press of a lock key is on its way to the machine, which
 * turns the bit itself. */
static void follow_locks(int key, int mods)
{
    uint8_t bits = 0;

    if (key == GLFW_KEY_CAPS_LOCK || key == GLFW_KEY_NUM_LOCK)
        w.lock_pressed = true;
    if (w.lock_pressed) return;
    if (mods & GLFW_MOD_CAPS_LOCK) bits |= 0x40;
    if (mods & GLFW_MOD_NUM_LOCK) bits |= 0x20;
    dos_bios_data[0x17] = (uint8_t)((dos_bios_data[0x17] & ~0x60) | bits);
}

/* GLFW repeats a key as the host does, and releases all keys when the
 * window loses the focus. */
static void keyboard(GLFWwindow *window, int key, int scan, int mode, int mods)
{
    uint16_t code;

    (void)window, (void)scan;
    flush_motion();
    if (key == GLFW_KEY_F11) {
        if (mode == GLFW_PRESS) w.toggle = !w.toggle;
        return;
    }
    if (key < 0 || key > GLFW_KEY_LAST) return;
    /* A key held since before the start, as the one that chose this engine
     * in the launcher, was not pressed here. */
    if (mode != GLFW_PRESS && !w.down[key]) return;
    w.down[key] = mode != GLFW_RELEASE;
    follow_locks(key, mods);
    if (special_key(key, mode, mods)) return;
    code = codes[key];
    if (!code) return;
    if (code & E0) host_key(0xe0);
    host_key((uint8_t)((code & 0x7f) | (mode == GLFW_RELEASE ? 0x80 : 0)));
}

/* ---- Window and whole screen ---- */

/* The monitor that shows most of the window. */
static GLFWmonitor *window_monitor(void)
{
    int count, x, y, width, height, area = 0;
    GLFWmonitor **list = glfwGetMonitors(&count);
    GLFWmonitor *best = glfwGetPrimaryMonitor();

    glfwGetWindowPos(w.window, &x, &y);
    glfwGetWindowSize(w.window, &width, &height);
    for (int i = 0; i < count; i++) {
        const GLFWvidmode *mode = glfwGetVideoMode(list[i]);
        int mx, my, right, bottom, dx, dy;

        if (!mode) continue;
        glfwGetMonitorPos(list[i], &mx, &my);
        right = x + width < mx + mode->width ? x + width : mx + mode->width;
        bottom = y + height < my + mode->height ? y + height : my + mode->height;
        dx = right - (x > mx ? x : mx);
        dy = bottom - (y > my ? y : my);
        if (dx > 0 && dy > 0 && dx * dy > area) {
            area = dx * dy;
            best = list[i];
        }
    }
    return best;
}

static void switch_display(void)
{
    HostPlace *r = w.place;

    if (glfwGetWindowMonitor(w.window)) {
        glfwSetWindowMonitor(w.window, NULL, r->x, r->y, r->w, r->h,
                             GLFW_DONT_CARE);
        if (r->maximized) glfwMaximizeWindow(w.window);
    } else {
        GLFWmonitor *monitor = window_monitor();
        const GLFWvidmode *mode = monitor ? glfwGetVideoMode(monitor) : NULL;

        if (!mode) return;
        r->maximized = glfwGetWindowAttrib(w.window, GLFW_MAXIMIZED);
        if (r->maximized) glfwRestoreWindow(w.window);
        glfwGetWindowPos(w.window, &r->x, &r->y);
        glfwGetWindowSize(w.window, &r->w, &r->h);
        glfwSetWindowMonitor(w.window, monitor, 0, 0, mode->width, mode->height,
                             mode->refreshRate);
    }
    glfwSwapInterval(0);
    w.stale = true;
}

bool window_poll(void)
{
    w.lock_pressed = false;
    poll_window_events(w.window);
    flush_motion();
    if (w.toggle) {
        w.toggle = false;
        switch_display();
    }
    return !glfwWindowShouldClose(w.window);
}

/* The window has to be drawn again. */
static void refresh(GLFWwindow *window)
{
    (void)window;
    w.stale = true;
}

/* ---- The picture ---- */

static bool attach(GLenum stage, const char *source)
{
    GLuint shader = glCreateShader(stage);
    GLint good;

    glShaderSource(shader, 1, &source, NULL);
    glCompileShader(shader);
    glGetShaderiv(shader, GL_COMPILE_STATUS, &good);
    if (good)
        glAttachShader(w.program, shader);
    else {
        char log[1024] = {0};

        glGetShaderInfoLog(shader, sizeof log, NULL, log);
        fprintf(stderr, "Shader: %s\n", log);
    }
    glDeleteShader(shader);
    return good;
}

static bool video_init(void)
{
    GLint good;

    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK || !GLEW_VERSION_3_3) return false;
    glGetError(); /* GLEW can ask for a removed name on a core context */
    glDisable(GL_DITHER);
    w.program = glCreateProgram();
    if (!attach(GL_VERTEX_SHADER,
                "#version 330 core\n"
                "out vec2 uv;"
                "void main(){"
                " vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);"
                " gl_Position=vec4(2.0*p-1.0,0,1);"
                " uv=vec2(p.x,1.0-p.y);"
                "}") ||
        !attach(GL_FRAGMENT_SHADER,
                "#version 330 core\n"
                "in vec2 uv; out vec4 color;"
                "uniform usampler2D indices; uniform sampler2D colors;"
                "void main(){"
                " int i=int(texture(indices,uv).r);"
                " color=texelFetch(colors,ivec2(i,0),0);"
                "}"))
        return false;
    glLinkProgram(w.program);
    glGetProgramiv(w.program, GL_LINK_STATUS, &good);
    if (!good) return false;
    glUseProgram(w.program);
    glUniform1i(glGetUniformLocation(w.program, "indices"), 0);
    glUniform1i(glGetUniformLocation(w.program, "colors"), 1);
    glGenVertexArrays(1, &w.vao);
    glBindVertexArray(w.vao);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glGenTextures(2, w.textures);
    for (int i = 0; i < 2; i++) {
        glActiveTexture(GL_TEXTURE0 + (GLenum)i);
        glBindTexture(GL_TEXTURE_2D, w.textures[i]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    }
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, 256, 1, 0, GL_RGB, GL_UNSIGNED_BYTE,
                 NULL);
    glActiveTexture(GL_TEXTURE0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8UI, MACHINE_WIDTH, MACHINE_HEIGHT, 0,
                 GL_RED_INTEGER, GL_UNSIGNED_BYTE, NULL);
    return glGetError() == GL_NO_ERROR;
}

static void draw(const MachineFrame *frame, int width, int height)
{
    Rect r = picture(width, height);

    glClear(GL_COLOR_BUFFER_BIT);
    glViewport(r.x, height - r.y - r.h, r.w, r.h);
    glActiveTexture(GL_TEXTURE0);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, MACHINE_WIDTH, MACHINE_HEIGHT,
                    GL_RED_INTEGER, GL_UNSIGNED_BYTE, frame->pixels);
    glActiveTexture(GL_TEXTURE1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 1, GL_RGB, GL_UNSIGNED_BYTE,
                    frame->rgb);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

void window_present(const MachineFrame *frame)
{
    int width, height;
    double start = glfwGetTime();

    if (start < w.rest) return;
    glfwGetFramebufferSize(w.window, &width, &height);
    if (!width || !height) return; /* minimized */
    if (w.any && !w.stale && width == w.shown_w && height == w.shown_h &&
        !memcmp(frame->pixels, w.shown.pixels, sizeof frame->pixels) &&
        !memcmp(frame->rgb, w.shown.rgb, sizeof frame->rgb))
        return;
    draw(frame, width, height);
    glfwSwapBuffers(w.window);
    w.shown = *frame;
    w.shown_w = width;
    w.shown_h = height;
    w.any = true;
    w.stale = false;
    w.rest = 2 * glfwGetTime() - start;
#ifdef WINDOW_TEST
    w.pictures++;
    w.drawing += glfwGetTime() - start;
#endif
}

/* The colour that a pixel of the window must have, y from the top. */
static const uint8_t *expected(const Rect *r, int x, int y)
{
    static const uint8_t black[3];

    x -= r->x;
    y -= r->y;
    if (x < 0 || y < 0 || x >= r->w || y >= r->h) return black;
    x = x * MACHINE_WIDTH / r->w;
    y = (2 * y + 1) * MACHINE_HEIGHT / (2 * r->h); /* middle of the pixel */
    return w.shown.rgb + 3 * w.shown.pixels[y * MACHINE_WIDTH + x];
}

bool window_check(int *width, int *height)
{
    uint8_t *read;
    Rect r;
    bool good = true;

    glfwGetFramebufferSize(w.window, width, height);
    if (!*width || !*height || !w.any) return false;
    read = malloc((size_t)*width * (size_t)*height * 3);
    if (!read) return false;
    r = picture(*width, *height);
    draw(&w.shown, *width, *height);
    glReadPixels(0, 0, *width, *height, GL_RGB, GL_UNSIGNED_BYTE, read);
    for (int y = 0; y < *height && good; y++)
        for (int x = 0; x < *width && good; x++)
            good = !memcmp(read + 3 * ((*height - 1 - y) * *width + x),
                           expected(&r, x, y), 3);
    free(read);
    return good && glGetError() == GL_NO_ERROR;
}

/* ---- Start and end ---- */

/* Callbacks and OpenGL for a window whose context is or will be current. */
static bool use_window(int high)
{
    glfwSetWindowSizeLimits(w.window, MACHINE_WIDTH, high, GLFW_DONT_CARE,
                            GLFW_DONT_CARE);
    glfwMakeContextCurrent(w.window);
    glfwSwapInterval(0);
    if (!video_init()) {
        window_close();
        return false;
    }
    glfwSetInputMode(w.window, GLFW_LOCK_KEY_MODS, GLFW_TRUE);
    glfwSetInputMode(w.window, GLFW_CURSOR, GLFW_CURSOR_HIDDEN);
    glfwSetKeyCallback(w.window, keyboard);
    glfwSetMouseButtonCallback(w.window, mouse);
    glfwSetCursorPosCallback(w.window, motion);
    glfwSetWindowRefreshCallback(w.window, refresh);
    return true;
}

bool window_open(const WindowOptions *options)
{
    int high = options->tall ? 240 : MACHINE_HEIGHT, scale = options->scale;
    GLFWmonitor *monitor;

    w.tall = options->tall;
    w.place = options->place ? options->place : &w.own;
    if (options->given) {
        w.given = true;
        w.window = options->given;
        return use_window(high);
    }
    glfwSetErrorCallback(report);
    if (!glfwInit()) return false;
    if (!scale) {
        int width, height;

        scale = 3;
        monitor = glfwGetPrimaryMonitor();
        if (monitor) {
            /* Leave some room for the frame of the window. */
            glfwGetMonitorWorkarea(monitor, NULL, NULL, &width, &height);
            for (scale = 6; scale > 1; scale--)
                if (MACHINE_WIDTH * scale + 16 <= width &&
                    high * scale + 44 <= height)
                    break;
        }
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#if defined WINDOW_TEST && defined _WIN32
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
#endif
    w.window = glfwCreateWindow(MACHINE_WIDTH * scale, high * scale, "Dune II",
                                NULL, NULL);
    if (!w.window) {
        glfwTerminate();
        return false;
    }
    return use_window(high);
}

void window_close(void)
{
    if (!w.window) return;
#ifdef WINDOW_TEST
    fprintf(stderr, "window: %u pictures, %.3f ms for each\n", w.pictures, 1000 * w.drawing / w.pictures);
#endif
    if (w.given) {
        glDeleteTextures(2, w.textures);
        glDeleteVertexArrays(1, &w.vao);
        glDeleteProgram(w.program);
    } else {
        glfwDestroyWindow(w.window);
        glfwTerminate();
    }
    w.window = NULL;
}
#endif
