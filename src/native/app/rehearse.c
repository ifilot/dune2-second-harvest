#include "rehearse.h"
#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FILE *lines;
static int waiting;
static bool wrong;

bool rehearse_open(const char *file) { return (lines = fopen(file, "r")) != NULL; }
bool rehearse_active(void) { return lines != NULL; }
bool rehearse_failed(void) { return wrong; }

static void press(GLFWwindow *window, int key, int mods) {
    GLFWkeyfun act = glfwSetKeyCallback(window, NULL);
    glfwSetKeyCallback(window, act);
    act(window, key, 0, GLFW_PRESS, mods);
    act(window, key, 0, GLFW_RELEASE, mods);
}

static bool key(GLFWwindow *window, const char *name) {
    static const struct {
        const char *name;
        int key;
    } keys[] = {
        {"Up", GLFW_KEY_UP},       {"Down", GLFW_KEY_DOWN},           {"Left", GLFW_KEY_LEFT},
        {"Right", GLFW_KEY_RIGHT}, {"Enter", GLFW_KEY_ENTER},         {"Escape", GLFW_KEY_ESCAPE},
        {"Q", GLFW_KEY_Q},         {"Backspace", GLFW_KEY_BACKSPACE}, {"F11", GLFW_KEY_F11}};
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++)
        if (!strcmp(keys[i].name, name)) {
            press(window, keys[i].key, 0);
            return true;
        }
    return false;
}

static void type(GLFWwindow *window, const char *text) {
    GLFWcharfun act = glfwSetCharCallback(window, NULL);
    glfwSetCharCallback(window, act);
    for (const unsigned char *p = (const unsigned char *)text; *p;) {
        unsigned c = *p++, more = c < 0x80 ? 0 : c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
        c &= more ? 0x3fu >> more : 0x7f;
        while (more-- && *p)
            c = c << 6 | (*p++ & 0x3f);
        act(window, c);
    }
}

static FILE *ppm(const char *file, int width, int height) {
    FILE *f = fopen(file, "wb");
    if (f)
        fprintf(f, "P6\n%d %d\n255\n", width, height);
    return f;
}

static bool finish(FILE *f) {
    bool good = f && !ferror(f);
    return f && !fclose(f) && good;
}

static bool picture(const char *file, Surface s, const uint8_t colors[1024],
                    const uint8_t ground[3]) {
    FILE *f = ppm(file, s.width, s.height);
    for (int i = 0; f && i < s.width * s.height; i++) {
        const uint8_t *c = colors + 4 * s.pixels[i / s.width * s.pitch + i % s.width];
        for (int part = 0; part < 3; part++)
            fputc((c[part] * c[3] + ground[part] * (255 - c[3]) + 127) / 255, f);
    }
    return finish(f);
}

static bool whole_window(GLFWwindow *window, const char *file) {
    int w, h;
    glfwGetFramebufferSize(window, &w, &h);
    uint8_t *rgb = malloc((size_t)w * h * 3);
    FILE *f = rgb ? ppm(file, w, h) : NULL;
    if (f)
        glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, rgb);
    for (int y = h; f && y--;)
        fwrite(rgb + (size_t)y * w * 3, 3, w, f);
    free(rgb);
    return finish(f);
}

bool rehearse_step(GLFWwindow *window, Surface screen, const uint8_t colors[1024],
                   const uint8_t ground[3]) {
    char line[4200];
    if (waiting) {
        waiting--;
        return true;
    }
    if (!fgets(line, sizeof line, lines))
        return false;
    line[strcspn(line, "\r\n")] = 0;
    char *rest = line + strcspn(line, " ");
    if (*rest)
        *rest++ = 0;
    bool good = true;
    if (!strcmp(line, "wait"))
        waiting = atoi(rest);
    else if (!strcmp(line, "stall"))
        for (double end = glfwGetTime() + atoi(rest) / 1000.0; glfwGetTime() < end;)
            ;
    else if (!strcmp(line, "key"))
        good = key(window, rest);
    else if (!strcmp(line, "type"))
        type(window, rest);
    else if (!strcmp(line, "paste"))
        press(window, GLFW_KEY_V, GLFW_MOD_CONTROL);
    else if (!strcmp(line, "drop")) {
        GLFWdropfun act = glfwSetDropCallback(window, NULL);
        glfwSetDropCallback(window, act);
        act(window, 1, &(const char *){rest});
    } else if (!strcmp(line, "picture"))
        good = picture(rest, screen, colors, ground);
    else if (!strcmp(line, "window"))
        good = whole_window(window, rest);
    else
        good = !*line;
    if (!good) {
        fprintf(stderr, "--rehearse: \"%s %s\" cannot be done\n", line, rest);
        wrong = true;
    }
    return good;
}
