#include "screen.h"
#include <GL/glew.h>
#include <stdio.h>

enum { MENU, COLORS, BACK, BEFORE, TEXTURES };
static const double RISE = .8; // seconds for a new battle to come up
static GLuint program, vao, textures[TEXTURES];
static GLint window_place, view_place, camera_place, light_place, level_place, share_place;
static int menu_width, menu_height, back_width, back_height;
static double since; // the first picture of this battle was shown; < 0: not yet
static bool any, ground_there;
static float camera[4] = {0, 0, 1, 1};

static const char vertex_text[] = "#version 330 core\n"
                                  "void main(){"
                                  " vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);"
                                  " gl_Position=vec4(2.0*p-1.0,0,1);"
                                  "}";
static const char fragment_text[] =
    "#version 330 core\n"
    "uniform usampler2D menu; uniform sampler2D colors, back, before;"
    "uniform vec2 window; uniform vec4 view, camera;"
    "uniform float light, level, share;"
    "out vec4 color;"
    // By a cubic B-spline, from four taps between the pixels. It weighs the
    // same wherever the place falls, so a slow movement has no steps and
    // nothing in it flickers. p is in pixels of the picture.
    "vec3 smoothly(sampler2D t,vec2 p){"
    " vec2 size=vec2(textureSize(t,0)), i=floor(p-0.5), f=p-0.5-i, g=1.0-f;"
    " vec2 b=(4.0-6.0*f*f+3.0*f*f*f)/6.0, d=f*f*f/6.0;"
    " vec2 left=g*g*g/6.0+b, right=1.0-left;"
    " vec4 at=vec4(i-0.5+b/left,i+1.5+d/right)/size.xyxy;"
    " return mix(mix(texture(t,at.zw).rgb,texture(t,at.xw).rgb,left.x),"
    "  mix(texture(t,at.zy).rgb,texture(t,at.xy).rgb,left.x),left.y);"
    "}"
    "void main(){"
    " vec2 at=vec2(gl_FragCoord.x,window.y-gl_FragCoord.y);"
    " vec2 uv=at/window-0.5;"
    // Over all of the window: what is too much of it falls away.
    " float wide=window.x*camera.w/(window.y*camera.z);"
    " if(wide>1.0) uv.y/=wide; else uv.x*=wide;"
    " vec2 p=camera.xy+(uv+0.5)*camera.zw;"
    " vec3 c=share>0.0?smoothly(back,p):vec3(0);"
    " if(share<1.0) c=mix(smoothly(before,p),c,share);"
    " c*=light*(1.0-0.47*at.y/window.y);"
    // Beside the menu its edge goes on: so does the bar.
    " ivec2 size=textureSize(menu,0);"
    " ivec2 q=clamp(ivec2(floor((at-view.xy)/view.zw*vec2(size))),ivec2(0),size-1);"
    " vec4 front=texelFetch(colors,ivec2(int(texelFetch(menu,q,0).r),0),0);"
    " color=vec4(level*mix(c,front.rgb,front.a),1.0);"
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

static void select_texture(int which) {
    glActiveTexture(GL_TEXTURE0 + which);
    glBindTexture(GL_TEXTURE_2D, textures[which]);
}

bool screen_init(void) {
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
    if (!good) {
        char log[1024] = {0};
        glGetProgramInfoLog(program, sizeof log, NULL, log);
        fprintf(stderr, "GL link failed: %s\n", log);
        return false;
    }
    glUseProgram(program);
    static const char *const names[TEXTURES] = {"menu", "colors", "back", "before"};
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenTextures(TEXTURES, textures);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    for (int i = 0; i < TEXTURES; i++) {
        glUniform1i(glGetUniformLocation(program, names[i]), i);
        select_texture(i);
        const GLint filter = i == MENU || i == COLORS ? GL_NEAREST : GL_LINEAR;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    select_texture(COLORS);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 256, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    window_place = glGetUniformLocation(program, "window");
    view_place = glGetUniformLocation(program, "view");
    camera_place = glGetUniformLocation(program, "camera");
    light_place = glGetUniformLocation(program, "light");
    level_place = glGetUniformLocation(program, "level");
    share_place = glGetUniformLocation(program, "share");
    menu_width = menu_height = back_width = back_height = 0;
    any = ground_there = false;
    since = -1;
    return glGetError() == GL_NO_ERROR;
}

void screen_back(const uint8_t *rgb, int width, int height, bool fresh) {
    if (any && fresh) { // the last one stays where it is, below
        GLuint last = textures[BACK];
        textures[BACK] = textures[BEFORE];
        textures[BEFORE] = last;
        select_texture(BEFORE);
        back_width = 0;
    }
    if (!any || fresh)
        since = -1;
    any = true;
    select_texture(BACK);
    if (width != back_width || height != back_height)
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, width, height, 0, GL_RGB, GL_UNSIGNED_BYTE, rgb);
    else
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, rgb);
    back_width = width;
    back_height = height;
}

void screen_camera(float x, float y, float width, float height) {
    camera[0] = x;
    camera[1] = y;
    camera[2] = width;
    camera[3] = height;
}

bool screen_draw(int w, int h, Surface menu, const uint8_t colors[1024], const uint8_t ground[3],
                 float light, float level, double now) {
    Rect v = viewport(w, h, menu.width, menu.height);
    if (!v.w) // a window too small for it: what fits
        v = (Rect){0, 0, menu.width, menu.height};
    if (!ground_there) {
        select_texture(BEFORE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, 1, 1, 0, GL_RGB, GL_UNSIGNED_BYTE, ground);
        ground_there = true;
    }
    if (any && since < 0)
        since = now;
    float share = any ? (float)((now - since) / RISE) : 0;
    glViewport(0, 0, w, h);
    select_texture(MENU);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, menu.pitch);
    if (menu_width != menu.width || menu_height != menu.height)
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8UI, menu.width, menu.height, 0, GL_RED_INTEGER,
                     GL_UNSIGNED_BYTE, menu.pixels);
    else
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, menu.width, menu.height, GL_RED_INTEGER,
                        GL_UNSIGNED_BYTE, menu.pixels);
    menu_width = menu.width;
    menu_height = menu.height;
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    select_texture(COLORS);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 1, GL_RGBA, GL_UNSIGNED_BYTE, colors);
    glUniform2f(window_place, (float)w, (float)h);
    glUniform4f(view_place, (float)v.x, (float)v.y, (float)v.w, (float)v.h);
    glUniform4fv(camera_place, 1, camera);
    glUniform1f(light_place, light);
    glUniform1f(level_place, level);
    glUniform1f(share_place, share > 1 ? 1 : share);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    return glGetError() == GL_NO_ERROR;
}

void screen_shutdown(void) {
    glDeleteTextures(TEXTURES, textures);
    glDeleteVertexArrays(1, &vao);
    glDeleteProgram(program);
}
