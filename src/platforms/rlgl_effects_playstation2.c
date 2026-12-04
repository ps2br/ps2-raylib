/**********************************************************************************************
*
*   rlgl_effects_playstation2 - Shaders on PlayStation 2: screen effects
*
*   The GS (the PS2 graphics chip) has no programmable pixel stage, GLSL can't run on it.
*   Instead of GLSL, a shader file for the PS2 names one of the effects implemented here
*   with what the GS can do (render textures, filtering, blending):
*
*       ps2-effect bloom            // first line: the effect
*       param intensity 1.0         // optional: default value of a uniform
*
*   The same game code loads resources/shaders/glsl330/bloom.fs on desktop and
*   resources/shaders/ps2/bloom.fs on PS2, the uniforms have the same names, so
*   GetShaderLocation()/SetShaderValue() work the same.
*
*   Effects apply to what is drawn between BeginShaderMode() and EndShaderMode(): it is
*   drawn normally, then at EndShaderMode() the effect processes the rectangle covered
*   by it, like a post-processing shader drawing a render texture.
*
*   Effects:
*       bloom       the image + its blur (as bloom.fs), uniform: intensity (1.0)
*       blur        blurred image (as blur.fs)
*       pixelizer   big pixels (as pixelizer.fs), uniforms: pixelWidth, pixelHeight (5.0)
*       grayscale   gray image (as grayscale.fs, NTSC weights)
*       posterization  fewer colors per channel (as posterization.fs), uniforms:
*                   numColors (8.0), gamma (0.6)
*       predator    blue-yellow-red heat colors from the luminance (as predator.fs)
*
*   The color effects read each channel of the image through color tables (ps2-gl
*   GL_PS2_channel_lut): out = table_red[R] + table_green[G] + table_blue[B]. Any effect
*   that is a sum of per-channel functions (color matrices, curves) fits; the result is
*   opaque, like the raylib shaders.
*
*   Any other shader loads as a shader that does nothing: the game runs without the effect.
*
*   Included in the rlgl implementation (GRAPHICS_API_OPENGL_11 + PLATFORM_PLAYSTATION2),
*   uses ps2-gl and its GL_EXT_framebuffer_object, GL_PS2_screen_texture,
*   GL_PS2_draw_bounds and GL_PS2_channel_lut extensions.
*
**********************************************************************************************/

#include <ctype.h>

#define RLPS2_MAX_EFFECTS       32
#define RLPS2_MAX_PARAMS        4

typedef enum {
    RLPS2_EFFECT_NONE = 0,
    RLPS2_EFFECT_BLOOM,
    RLPS2_EFFECT_BLUR,
    RLPS2_EFFECT_PIXELIZER,
    RLPS2_EFFECT_GRAYSCALE,
    RLPS2_EFFECT_POSTERIZATION,
    RLPS2_EFFECT_PREDATOR,
} rlPs2EffectType;

typedef struct {
    const char *name;
    rlPs2EffectType type;
    const char *params[RLPS2_MAX_PARAMS];   // Uniform names
    float defaults[RLPS2_MAX_PARAMS];
} rlPs2EffectInfo;

static const rlPs2EffectInfo rlPs2Effects[] = {
    { "bloom", RLPS2_EFFECT_BLOOM, { "intensity" }, { 1.0f } },
    { "blur", RLPS2_EFFECT_BLUR, { 0 }, { 0 } },
    { "pixelizer", RLPS2_EFFECT_PIXELIZER, { "pixelWidth", "pixelHeight" }, { 5.0f, 5.0f } },
    { "grayscale", RLPS2_EFFECT_GRAYSCALE, { 0 }, { 0 } },
    { "posterization", RLPS2_EFFECT_POSTERIZATION, { "numColors", "gamma" }, { 8.0f, 0.6f } },
    { "predator", RLPS2_EFFECT_PREDATOR, { 0 }, { 0 } },
};

typedef struct {
    const rlPs2EffectInfo *info;            // NULL: free slot
    float params[RLPS2_MAX_PARAMS];
} rlPs2Effect;

// Render targets used by the effects (VRAM is scarce: kept while an effect is loaded, recreated
// when the size changes), each effect uses its own so several effects in a frame don't fight
#define RLPS2_TARGET_BLOOM      0   // and 1
#define RLPS2_TARGET_BLUR       2
#define RLPS2_TARGET_PIXELIZER  3
#define RLPS2_TARGET_COLOR      4   // and 5: strips of the image for the color tables
#define RLPS2_MAX_TARGETS       6
#define RLPS2_STRIP_HEIGHT      32  // Rows per strip (one GS page)
typedef struct {
    unsigned int fbo, tex;
    int width, height;
} rlPs2Target;

static struct {
    rlPs2Effect effects[RLPS2_MAX_EFFECTS]; // Shader id = index + 1
    unsigned int uniformShader;             // Shader set with rlEnableShader(), receives uniforms
    unsigned int activeShader;              // Shader between BeginShaderMode() and EndShaderMode()
    unsigned int screenTexture;             // GL_PS2_screen_texture
    rlPs2Target targets[RLPS2_MAX_TARGETS];
} rlPs2Fx = { 0 };

static rlPs2Effect *rlPs2GetEffect(unsigned int id)
{
    if ((id == 0) || (id > RLPS2_MAX_EFFECTS) || (rlPs2Fx.effects[id - 1].info == NULL)) return NULL;
    return &rlPs2Fx.effects[id - 1];
}

// Reads the next word of a line, returns its length
static int rlPs2Word(const char **text, char *word, int size)
{
    const char *p = *text;
    int len = 0;

    while ((*p == ' ') || (*p == '\t')) p++;
    while ((*p != '\0') && !isspace((unsigned char)*p))
    {
        if (len < (size - 1)) word[len++] = *p;
        p++;
    }
    word[len] = '\0';
    *text = p;

    return len;
}

// Loads a "ps2-effect" shader, returns its id or 0
static unsigned int rlPs2LoadEffect(const char *code)
{
    if (code == NULL) return 0;

    const rlPs2EffectInfo *info = NULL;
    float params[RLPS2_MAX_PARAMS] = { 0 };
    char word[64];

    for (const char *line = code; *line != '\0'; )
    {
        const char *p = line;
        rlPs2Word(&p, word, sizeof(word));

        if ((info == NULL) && (word[0] != '\0') && (word[0] != '#') && (strncmp(word, "//", 2) != 0))
        {
            // The first word of the file must be "ps2-effect"
            if (strcmp(word, "ps2-effect") != 0)
            {
                TRACELOG(RL_LOG_WARNING, "SHADER: GLSL shaders can't run on PS2, load a \"ps2-effect\" file instead (shader ignored)");
                return 0;
            }

            rlPs2Word(&p, word, sizeof(word));
            for (int i = 0; i < (int)(sizeof(rlPs2Effects)/sizeof(rlPs2Effects[0])); i++)
            {
                if (strcmp(word, rlPs2Effects[i].name) == 0) info = &rlPs2Effects[i];
            }

            if (info == NULL)
            {
                TRACELOG(RL_LOG_WARNING, "SHADER: Unknown PS2 effect \"%s\" (shader ignored)", word);
                return 0;
            }

            for (int i = 0; i < RLPS2_MAX_PARAMS; i++) params[i] = info->defaults[i];
        }
        else if ((info != NULL) && (strcmp(word, "param") == 0))
        {
            rlPs2Word(&p, word, sizeof(word));
            for (int i = 0; i < RLPS2_MAX_PARAMS; i++)
            {
                if ((info->params[i] != NULL) && (strcmp(word, info->params[i]) == 0)) params[i] = (float)atof(p);
            }
        }

        // Next line
        while ((*line != '\0') && (*line != '\n')) line++;
        if (*line == '\n') line++;
    }

    if (info == NULL) return 0;

    for (int i = 0; i < RLPS2_MAX_EFFECTS; i++)
    {
        if (rlPs2Fx.effects[i].info == NULL)
        {
            rlPs2Fx.effects[i].info = info;
            for (int k = 0; k < RLPS2_MAX_PARAMS; k++) rlPs2Fx.effects[i].params[k] = params[k];
            TRACELOG(RL_LOG_INFO, "SHADER: [ID %i] PS2 effect \"%s\" loaded", i + 1, info->name);
            return (unsigned int)(i + 1);
        }
    }

    TRACELOG(RL_LOG_WARNING, "SHADER: Too many PS2 effects loaded");
    return 0;
}

static void rlPs2UnloadTarget(rlPs2Target *target)
{
    if (target->fbo != 0) glDeleteFramebuffersEXT(1, &target->fbo);
    if (target->tex != 0) glDeleteTextures(1, &target->tex);
    *target = (rlPs2Target){ 0 };
}

static void rlPs2UnloadEffect(unsigned int id)
{
    if (rlPs2GetEffect(id) == NULL) return;

    rlPs2Fx.effects[id - 1].info = NULL;
    if (rlPs2Fx.activeShader == id) rlPs2Fx.activeShader = 0;
    if (rlPs2Fx.uniformShader == id) rlPs2Fx.uniformShader = 0;

    // The VRAM of the render targets goes back to the textures with the last effect
    for (int i = 0; i < RLPS2_MAX_EFFECTS; i++) if (rlPs2Fx.effects[i].info != NULL) return;
    for (int i = 0; i < RLPS2_MAX_TARGETS; i++) rlPs2UnloadTarget(&rlPs2Fx.targets[i]);
    if (rlPs2Fx.screenTexture != 0) glDeleteTextures(1, &rlPs2Fx.screenTexture);
    rlPs2Fx.screenTexture = 0;
}

static void rlPs2EnableShader(unsigned int id)
{
    rlPs2Fx.uniformShader = id;
}

static int rlPs2GetParamLocation(unsigned int id, const char *name)
{
    rlPs2Effect *effect = rlPs2GetEffect(id);
    if ((effect == NULL) || (name == NULL)) return -1;

    for (int i = 0; i < RLPS2_MAX_PARAMS; i++)
    {
        if ((effect->info->params[i] != NULL) && (strcmp(name, effect->info->params[i]) == 0)) return i;
    }

    return -1;
}

static void rlPs2SetParam(int locIndex, const void *value, int uniformType, int count)
{
    rlPs2Effect *effect = rlPs2GetEffect(rlPs2Fx.uniformShader);
    if ((effect == NULL) || (locIndex < 0) || (value == NULL)) return;

    int components = 0;
    bool integer = false;
    switch (uniformType)
    {
        case RL_SHADER_UNIFORM_FLOAT: components = 1; break;
        case RL_SHADER_UNIFORM_VEC2: components = 2; break;
        case RL_SHADER_UNIFORM_VEC3: components = 3; break;
        case RL_SHADER_UNIFORM_VEC4: components = 4; break;
        case RL_SHADER_UNIFORM_INT: components = 1; integer = true; break;
        case RL_SHADER_UNIFORM_IVEC2: components = 2; integer = true; break;
        case RL_SHADER_UNIFORM_IVEC3: components = 3; integer = true; break;
        case RL_SHADER_UNIFORM_IVEC4: components = 4; integer = true; break;
        default: return;
    }

    // Each component of the value goes to the next parameter
    for (int i = 0; (i < components*count) && ((locIndex + i) < RLPS2_MAX_PARAMS); i++)
    {
        effect->params[locIndex + i] = integer? (float)((const int *)value)[i] : ((const float *)value)[i];
    }
}

// Render target of the given size for the effects, 0 when there is not enough VRAM
static unsigned int rlPs2GetTarget(int index, int width, int height)
{
    rlPs2Target *target = &rlPs2Fx.targets[index];

    if ((target->fbo != 0) && (target->width == width) && (target->height == height)) return target->fbo;
    rlPs2UnloadTarget(target);

    glGenTextures(1, &target->tex);
    glBindTexture(GL_TEXTURE_2D, target->tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    // The GS texture is a power of 2 size: never filter in the texels past the image
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glGenFramebuffersEXT(1, &target->fbo);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, target->fbo);
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, target->tex, 0);

    if (glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT) != GL_FRAMEBUFFER_COMPLETE_EXT)
    {
        TRACELOG(RL_LOG_WARNING, "SHADER: Not enough VRAM for a %ix%i PS2 effect render target", width, height);
        rlPs2UnloadTarget(target);
        return 0;
    }

    target->width = width;
    target->height = height;

    // Logged: a target made again every frame (size changing) costs VRAM moves and time
    static int created = 0;
    if (created < 24) TRACELOG(RL_LOG_INFO, "SHADER: PS2 effect target %i: %ix%i (%i)", index, width, height, ++created);

    return target->fbo;
}

static void rlPs2SetFilter(unsigned int texture, GLint filter)
{
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
}

// Draws the src rectangle of a texture into the dst rectangle of a framebuffer (0: screen)
// Coordinates are pixels from the top-left corner of the GS buffers (rows go down)
static void rlPs2Pass(unsigned int fbo, int fboWidth, int fboHeight,
                      unsigned int texture, int texWidth, int texHeight,
                      float sx, float sy, float sw, float sh,
                      float dx, float dy, float dw, float dh, float color, bool additive)
{
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, fbo);
    glViewport(0, 0, fboWidth, fboHeight);

    // ps2-gl flips Y on the screen only: both projections put row 0 at y = 0
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    if (fbo == 0) glOrtho(0, fboWidth, fboHeight, 0, -1, 1);
    else glOrtho(0, fboWidth, 0, fboHeight, -1, 1);
    glMatrixMode(GL_MODELVIEW);

    if (additive)
    {
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glBlendEquation(GL_FUNC_ADD);
    }
    else glDisable(GL_BLEND);

    float u0 = sx/texWidth, v0 = sy/texHeight;
    float u1 = (sx + sw)/texWidth, v1 = (sy + sh)/texHeight;

    glBindTexture(GL_TEXTURE_2D, texture);
    glColor4f(color, color, color, 1.0f);
    glBegin(GL_QUADS);
        glTexCoord2f(u0, v0); glVertex2f(dx, dy);
        glTexCoord2f(u0, v1); glVertex2f(dx, dy + dh);
        glTexCoord2f(u1, v1); glVertex2f(dx + dw, dy + dh);
        glTexCoord2f(u1, v0); glVertex2f(dx + dw, dy);
    glEnd();
}

static unsigned char rlPs2Clamp255(float value)
{
    return (value <= 0.0f)? 0 : (value >= 255.0f)? 255 : (unsigned char)(value + 0.5f);
}

// Color tables of GL_PS2_channel_lut: 256 RGBA colors per source channel (red, green, blue)
typedef unsigned char rlPs2ColorTables[3][256*4];

// Tables of a color matrix: out = R*m[0] + G*m[1] + B*m[2] (rows: weights of the source channel)
static void rlPs2MatrixTables(rlPs2ColorTables tables, const float m[3][3])
{
    for (int ch = 0; ch < 3; ch++)
    {
        for (int i = 0; i < 256; i++)
        {
            for (int k = 0; k < 3; k++) tables[ch][i*4 + k] = rlPs2Clamp255(m[ch][k]*(float)i);
            tables[ch][i*4 + 3] = (ch == 0)? 255 : 0;  // Opaque (alphas are added too)
        }
    }
}

static void rlPs2SetTables(rlPs2ColorTables tables)
{
    glChannelLutPS2(GL_RED, tables[0]);
    glChannelLutPS2(GL_GREEN, tables[1]);
    glChannelLutPS2(GL_BLUE, tables[2]);
}

// Draws the rectangle of the source texture through the color tables (then through the second
// tables, if any) into the framebuffer. Strip by strip: an image can't be read and drawn at
// the same time, and strips need little VRAM
static void rlPs2ApplyColorTables(unsigned int fbo, int width, int height, unsigned int source,
                                  int x, int y, int w, int h,
                                  rlPs2ColorTables first, rlPs2ColorTables second)
{
    int sh = (h < RLPS2_STRIP_HEIGHT)? h : RLPS2_STRIP_HEIGHT;
    // Strips reused while big enough: panels of other sizes never reallocate VRAM each frame
    rlPs2Target *ra = &rlPs2Fx.targets[RLPS2_TARGET_COLOR], *rb = &rlPs2Fx.targets[RLPS2_TARGET_COLOR + 1];
    int tw = (ra->fbo != 0)? ra->width : 0, th = (ra->fbo != 0)? ra->height : 0;
    if ((rb->fbo == 0) || (rb->width != tw) || (rb->height != th)) tw = th = 0;
    if ((tw < w) || (th < sh))
    {
        tw = (tw > w)? tw : w;
        th = (th > sh)? th : sh;
    }
    unsigned int a = rlPs2GetTarget(RLPS2_TARGET_COLOR, tw, th);
    unsigned int b = (a != 0)? rlPs2GetTarget(RLPS2_TARGET_COLOR + 1, tw, th) : 0;
    static int failures = 0;
    if (b == 0)
    {
        if (failures++ < 24) TRACELOG(RL_LOG_WARNING, "SHADER: PS2 color effect skipped: no %ix%i target", w, sh);
        return;
    }
    unsigned int ta = rlPs2Fx.targets[RLPS2_TARGET_COLOR].tex, tb = rlPs2Fx.targets[RLPS2_TARGET_COLOR + 1].tex;

    rlPs2SetFilter(ta, GL_NEAREST);
    rlPs2SetFilter(tb, GL_NEAREST);
    if (source == rlPs2Fx.screenTexture) rlPs2SetFilter(source, GL_NEAREST);

    // 16-bit render textures can't be read by channel: copied to a 32-bit strip first
    bool copy = false;

    for (int row = 0; row < h; row += sh)
    {
        int rh = ((h - row) < sh)? (h - row) : sh;

        rlPs2SetTables(first);
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, a);
        glGetError();
        if (!copy)
        {
            glBindTexture(GL_TEXTURE_2D, source);
            glDrawChannelLutPS2(x, y + row, w, rh, 0, 0);
            if (glGetError() != GL_NO_ERROR)
            {
                static int copies = 0;
                if (copies++ < 8) TRACELOG(RL_LOG_INFO, "SHADER: PS2 color effect source copied first (row %i)", row);
                copy = true;
            }
        }
        if (copy)
        {
            rlPs2Pass(b, tw, th, source, width, height, x, y + row, w, rh, 0, 0, w, rh, 1.0f, false);
            glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, a);
            glBindTexture(GL_TEXTURE_2D, tb);
            glDrawChannelLutPS2(0, 0, w, rh, 0, 0);
            if (glGetError() != GL_NO_ERROR)
            {
                if (failures++ < 24) TRACELOG(RL_LOG_WARNING, "SHADER: PS2 color effect failed at row %i", row);
                return;
            }
        }

        unsigned int result = ta;
        if (second != NULL)
        {
            rlPs2SetTables(second);
            glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, b);
            glBindTexture(GL_TEXTURE_2D, ta);
            glGetError();
            glDrawChannelLutPS2(0, 0, w, rh, 0, 0);
            if ((glGetError() != GL_NO_ERROR) && (failures++ < 24)) TRACELOG(RL_LOG_WARNING, "SHADER: PS2 color effect second pass failed at row %i", row);
            result = tb;
        }

        rlPs2Pass(fbo, width, height, result, tw, th, 0, 0, w, rh, x, y + row, w, rh, 1.0f, false);
    }
}

// Applies an effect to the rectangle rect (x, y, width, height) of the current framebuffer
static void rlPs2ApplyEffect(const rlPs2Effect *effect, const GLint *rect)
{
    GLint viewport[4] = { 0 };
    GLint fbo = 0, boundTexture = 0;
    glGetIntegerv(GL_VIEWPORT, viewport);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING_EXT, &fbo);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &boundTexture);

    // Size of the buffer drawn into: the render texture or the screen (the viewport of raylib)
    const int width = viewport[2], height = viewport[3];

    // What was drawn: the render texture, or the screen buffer being drawn
    GLuint source = 0;
    if (fbo != 0)
    {
        GLint name = 0;
        glGetFramebufferAttachmentParameterivEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME_EXT, &name);
        source = (GLuint)name;
    }
    else
    {
        if (rlPs2Fx.screenTexture == 0)
        {
            glGenTextures(1, &rlPs2Fx.screenTexture);
            glBindTexture(GL_TEXTURE_2D, rlPs2Fx.screenTexture);
            glTexImageScreenPS2(GL_TEXTURE_2D);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
        source = rlPs2Fx.screenTexture;
    }
    if (source == 0) return;

    GLboolean blend = glIsEnabled(GL_BLEND), depth = glIsEnabled(GL_DEPTH_TEST);
    GLboolean cull = glIsEnabled(GL_CULL_FACE), scissor = glIsEnabled(GL_SCISSOR_TEST);
    GLboolean texture2d = glIsEnabled(GL_TEXTURE_2D);

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_TEXTURE_2D);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    const float x = (float)rect[0], y = (float)rect[1], w = (float)rect[2], h = (float)rect[3];


    switch (effect->info->type)
    {
        case RLPS2_EFFECT_BLOOM:
        {
            // Image + its blur, added on top. The blur is made at 1/4 of the size (5 taps).
            // The image is reduced in two 2x steps: a bilinear sample at the corner of
            // 4 texels is their exact average, a single 4x step would skip 3/4 of the pixels
            int hw = (rect[2] + 1)/2, hh = (rect[3] + 1)/2;
            int bw = (hw + 1)/2, bh = (hh + 1)/2;
            unsigned int half = rlPs2GetTarget(RLPS2_TARGET_BLUR, hw, hh);
            unsigned int a = (half != 0)? rlPs2GetTarget(RLPS2_TARGET_BLOOM, bw, bh) : 0;
            unsigned int b = (a != 0)? rlPs2GetTarget(RLPS2_TARGET_BLOOM + 1, bw, bh) : 0;
            if (b == 0) break;
            unsigned int th = rlPs2Fx.targets[RLPS2_TARGET_BLUR].tex;
            unsigned int ta = rlPs2Fx.targets[RLPS2_TARGET_BLOOM].tex, tb = rlPs2Fx.targets[RLPS2_TARGET_BLOOM + 1].tex;

            if (source == rlPs2Fx.screenTexture) rlPs2SetFilter(source, GL_LINEAR);
            rlPs2Pass(half, hw, hh, source, width, height, x, y, 2*hw, 2*hh, 0, 0, hw, hh, 1.0f, false);
            rlPs2Pass(a, bw, bh, th, hw, hh, 0, 0, 2*bw, 2*bh, 0, 0, bw, bh, 1.0f, false);

            // Center + 4 neighbours, each one a copy moved by 1 texel. The copies only
            // read inside of the image: ps2-gl clamps texture coordinates per vertex
            rlPs2Pass(b, bw, bh, ta, bw, bh, 0, 0, bw, bh, 0, 0, bw, bh, 0.2f, false);
            rlPs2Pass(b, bw, bh, ta, bw, bh, 1, 0, bw - 1, bh, 0, 0, bw - 1, bh, 0.2f, true);
            rlPs2Pass(b, bw, bh, ta, bw, bh, 0, 0, bw - 1, bh, 1, 0, bw - 1, bh, 0.2f, true);
            rlPs2Pass(b, bw, bh, ta, bw, bh, 0, 1, bw, bh - 1, 0, 0, bw, bh - 1, 0.2f, true);
            rlPs2Pass(b, bw, bh, ta, bw, bh, 0, 0, bw, bh - 1, 0, 1, bw, bh - 1, 0.2f, true);

            rlPs2Pass(fbo, width, height, tb, bw, bh, 0, 0, w/4.0f, h/4.0f, x, y, w, h, effect->params[0], true);
        } break;
        case RLPS2_EFFECT_BLUR:
        {
            // Filtered down to half the size and back
            int bw = (rect[2] + 1)/2, bh = (rect[3] + 1)/2;
            unsigned int a = rlPs2GetTarget(RLPS2_TARGET_BLUR, bw, bh);
            if (a == 0) break;

            if (source == rlPs2Fx.screenTexture) rlPs2SetFilter(source, GL_LINEAR);
            rlPs2Pass(a, bw, bh, source, width, height, x, y, 2*bw, 2*bh, 0, 0, bw, bh, 1.0f, false);
            rlPs2Pass(fbo, width, height, rlPs2Fx.targets[RLPS2_TARGET_BLUR].tex, bw, bh, 0, 0, w/2.0f, h/2.0f, x, y, w, h, 1.0f, false);
        } break;
        case RLPS2_EFFECT_PIXELIZER:
        {
            // One texel per big pixel (its center), drawn back without filtering
            float pw = (effect->params[0] >= 1.0f)? effect->params[0] : 1.0f;
            float ph = (effect->params[1] >= 1.0f)? effect->params[1] : 1.0f;
            int bw = (int)ceilf(w/pw), bh = (int)ceilf(h/ph);
            unsigned int a = rlPs2GetTarget(RLPS2_TARGET_PIXELIZER, bw, bh);
            if (a == 0) break;
            unsigned int ta = rlPs2Fx.targets[RLPS2_TARGET_PIXELIZER].tex;

            if (source == rlPs2Fx.screenTexture) rlPs2SetFilter(source, GL_NEAREST);
            rlPs2SetFilter(ta, GL_NEAREST);
            rlPs2Pass(a, bw, bh, source, width, height, x, y, bw*pw, bh*ph, 0, 0, bw, bh, 1.0f, false);
            rlPs2Pass(fbo, width, height, ta, bw, bh, 0, 0, bw, bh, x, y, bw*pw, bh*ph, 1.0f, false);
        } break;
        case RLPS2_EFFECT_GRAYSCALE:
        {
            static const float m[3][3] = {
                { 0.299f, 0.299f, 0.299f }, { 0.587f, 0.587f, 0.587f }, { 0.114f, 0.114f, 0.114f } };
            static rlPs2ColorTables tables;
            rlPs2MatrixTables(tables, m);
            rlPs2ApplyColorTables(fbo, width, height, source, rect[0], rect[1], rect[2], rect[3], tables, NULL);
        } break;
        case RLPS2_EFFECT_POSTERIZATION:
        {
            // Each channel on its own: c = pow(floor(pow(c, gamma)*numColors)/numColors, 1/gamma)
            float numColors = (effect->params[0] >= 1.0f)? effect->params[0] : 1.0f;
            float gamma = (effect->params[1] > 0.0f)? effect->params[1] : 1.0f;
            static rlPs2ColorTables tables;
            memset(tables, 0, sizeof(tables));
            for (int i = 0; i < 256; i++)
            {
                float c = floorf(powf(i/255.0f, gamma)*numColors)/numColors;
                unsigned char v = rlPs2Clamp255(powf(c, 1.0f/gamma)*255.0f);
                for (int ch = 0; ch < 3; ch++) tables[ch][i*4 + ch] = v;
                tables[0][i*4 + 3] = 255;
            }
            rlPs2ApplyColorTables(fbo, width, height, source, rect[0], rect[1], rect[2], rect[3], tables, NULL);
        } break;
        case RLPS2_EFFECT_PREDATOR:
        {
            // Luminance (r + g + b)/3 in every channel, then the red channel through the
            // blue -> yellow -> red colors
            static const float m[3][3] = {
                { 1/3.0f, 1/3.0f, 1/3.0f }, { 1/3.0f, 1/3.0f, 1/3.0f }, { 1/3.0f, 1/3.0f, 1/3.0f } };
            static rlPs2ColorTables lum, heat;
            rlPs2MatrixTables(lum, m);
            memset(heat, 0, sizeof(heat));
            for (int i = 0; i < 256; i++)
            {
                float l = i/255.0f;
                float r, g, b;
                if (l < 0.5f) { float t = l/0.5f; r = t; g = t; b = 1.0f - t; }
                else { float t = (l - 0.5f)/0.5f; r = 1.0f; g = 1.0f - t; b = 0.0f; }
                heat[0][i*4 + 0] = rlPs2Clamp255(r*255.0f);
                heat[0][i*4 + 1] = rlPs2Clamp255(g*255.0f);
                heat[0][i*4 + 2] = rlPs2Clamp255(b*255.0f);
                heat[0][i*4 + 3] = 255;
            }
            rlPs2ApplyColorTables(fbo, width, height, source, rect[0], rect[1], rect[2], rect[3], lum, heat);
        } break;
        default: break;
    }

    // Back to the state of raylib
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, (GLuint)fbo);
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glBindTexture(GL_TEXTURE_2D, (GLuint)boundTexture);
    // Blend mode of raylib (BeginBlendMode) back
    int blendMode = rlPs2Blend.mode;
    rlPs2Blend.mode = -1;
    rlSetBlendMode(blendMode);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    if (blend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
    if (depth) glEnable(GL_DEPTH_TEST);
    if (cull) glEnable(GL_CULL_FACE);
    if (scissor) glEnable(GL_SCISSOR_TEST);
    if (!texture2d) glDisable(GL_TEXTURE_2D);
}

// BeginShaderMode()/EndShaderMode(): tracks what is drawn with an effect, applies it at the end
static void rlPs2SetShader(unsigned int id)
{
    if (id == rlPs2Fx.activeShader) return;

    rlPs2Effect *previous = rlPs2GetEffect(rlPs2Fx.activeShader);
    if (previous != NULL)
    {
        GLint rect[4];
        if (glEndBoundsPS2(rect)) rlPs2ApplyEffect(previous, rect);
    }

    rlPs2Fx.activeShader = 0;
    if (rlPs2GetEffect(id) != NULL)
    {
        rlPs2Fx.activeShader = id;
        glBeginBoundsPS2();
    }
}
