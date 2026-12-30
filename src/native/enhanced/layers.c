#include "layers.h"
#include <GL/glew.h>
#include <stdio.h>
#include <stdlib.h>

static GLuint program, vao, pictures[LAYERS], colors[LAYERS];
static GLint height_place, layer_place;
static int widths[LAYERS], heights[LAYERS];

static const char vertex_text[] = "#version 330 core\n"
                                  "void main(){"
                                  " vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);"
                                  " gl_Position=vec4(2.0*p-1.0,0,1);"
                                  "}";
// layer: the place of its corner in the window, and its scale.
static const char fragment_text[] =
    "#version 330 core\n"
    "uniform usampler2D picture; uniform sampler2D colors;"
    "uniform int height; uniform ivec3 layer; out vec4 color;"
    "void main(){"
    " ivec2 at=ivec2(int(gl_FragCoord.x),height-1-int(gl_FragCoord.y));"
    " int i=int(texelFetch(picture,(at-layer.xy)/layer.z,0).r);"
    " color=texelFetch(colors,ivec2(i,0),0);"
    "}";

static bool attach(GLenum stage, const char *text) {
    GLuint shader = glCreateShader(stage);
    GLint good;
    glShaderSource(shader, 1, &text, NULL);
    glCompileShader(shader);
    glGetShaderiv(shader, GL_COMPILE_STATUS, &good);
    if (good)
        glAttachShader(program, shader);
    else {
        char log[1024] = {0};
        glGetShaderInfoLog(shader, sizeof log, NULL, log);
        fprintf(stderr, "Shader compilation failed: %s\n", log);
    }
    glDeleteShader(shader);
    return good;
}

static void take_texture(int unit, GLuint texture) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, texture);
}

bool layers_init(void) {
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK || !GLEW_VERSION_3_3)
        return false;
    glGetError(); // GLEW can probe a removed enum on a core context.
    glDisable(GL_DITHER);
    program = glCreateProgram();
    if (!attach(GL_VERTEX_SHADER, vertex_text) || !attach(GL_FRAGMENT_SHADER, fragment_text))
        return false;
    glLinkProgram(program);
    GLint good;
    glGetProgramiv(program, GL_LINK_STATUS, &good);
    if (!good)
        return false;
    glUseProgram(program);
    glUniform1i(glGetUniformLocation(program, "picture"), 0);
    glUniform1i(glGetUniformLocation(program, "colors"), 1);
    height_place = glGetUniformLocation(program, "height");
    layer_place = glGetUniformLocation(program, "layer");
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glGenTextures(LAYERS, pictures);
    glGenTextures(LAYERS, colors);
    for (int i = 0; i < 2 * LAYERS; i++) {
        take_texture(0, i < LAYERS ? pictures[i] : colors[i - LAYERS]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        if (i >= LAYERS)
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 256, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    }
    for (int i = 0; i < LAYERS; i++)
        widths[i] = heights[i] = 0;
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    return glGetError() == GL_NO_ERROR;
}

bool layers_show(const View *v) {
    glViewport(0, 0, v->width, v->height);
    glUniform1i(height_place, v->height);
    for (int i = 0; i < LAYERS; i++) {
        const Layer *l = v->layers + i;
        const Surface s = l->picture;
        if (!s.width)
            continue;
        take_texture(1, colors[i]);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 1, GL_RGBA, GL_UNSIGNED_BYTE, l->colors);
        take_texture(0, pictures[i]);
        if (widths[i] != s.width || heights[i] != s.height)
            glTexImage2D(GL_TEXTURE_2D, 0, GL_R8UI, widths[i] = s.width, heights[i] = s.height, 0,
                         GL_RED_INTEGER, GL_UNSIGNED_BYTE, s.pixels);
        else
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, s.width, s.height, GL_RED_INTEGER,
                            GL_UNSIGNED_BYTE, s.pixels);
        glUniform3i(layer_place, l->x, l->y, l->scale);
        if (i)
            glEnable(GL_BLEND);
        else
            glDisable(GL_BLEND);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    return glGetError() == GL_NO_ERROR;
}

bool layers_right(const View *v) {
    const size_t line = (size_t)v->width * 3;
    uint8_t *shown = match_room(NULL, v->height, line), *wanted = match_room(NULL, v->height, line);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, v->width, v->height, GL_RGB, GL_UNSIGNED_BYTE, shown);
    view_compose(v, wanted);
    int most = 0; // OpenGL may round a mixed colour the other way
    for (int y = 0; y < v->height; y++)
        for (size_t x = 0; x < line; x++) {
            int off = abs(shown[(v->height - 1 - y) * line + x] - wanted[y * line + x]);
            most = off > most ? off : most;
        }
    free(shown);
    free(wanted);
    printf("the window is off by %d of 255 at most\n", most);
    return most <= 1 && glGetError() == GL_NO_ERROR;
}

void layers_shutdown(void) {
    glDisable(GL_BLEND); // the launcher goes on in the same window
    glDeleteTextures(LAYERS, pictures);
    glDeleteTextures(LAYERS, colors);
    glDeleteVertexArrays(1, &vao);
    glDeleteProgram(program);
}
