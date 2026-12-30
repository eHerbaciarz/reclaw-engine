/* PlayStation Classic: the console's own SDL2 is 2.0.5 (only it knows the
   console's old Wayland shell, wl_shell). The functions the game, SDL2_image,
   SDL2_mixer and SDL2_ttf use from newer versions are here; what the program
   defines itself is taken before the library's. The list:
     comm -23 <(SDL_ symbols the program needs) <(those libSDL2 2.0.5 has)
   package-psclassic.sh checks it at every build (psc_sdl_symbols.txt). */
#include <SDL.h>
#include <math.h>

/* ---- small ones ---- */

float SDL_ceilf(float x) { return ceilf(x); }

SDL_bool SDL_GetHintBoolean(const char *name, SDL_bool default_value)
{
    const char *v = SDL_GetHint(name);
    if (!v || !*v) return default_value;
    return (*v == '0' || SDL_strcasecmp(v, "false") == 0) ? SDL_FALSE : SDL_TRUE;
}

SDL_Thread *SDL_CreateThreadWithStackSize(SDL_ThreadFunction fn, const char *name, const size_t stacksize, void *data)
{
    (void)stacksize; /* Linux: 8 MB each, taken only as used */
    return SDL_CreateThread(fn, name, data);
}

SDL_Surface *SDL_CreateRGBSurfaceWithFormat(Uint32 flags, int width, int height, int depth, Uint32 format)
{
    int bpp;
    Uint32 r, g, b, a;
    (void)depth;
    if (!SDL_PixelFormatEnumToMasks(format, &bpp, &r, &g, &b, &a)) return NULL;
    return SDL_CreateRGBSurface(flags, width, height, bpp, r, g, b, a);
}

SDL_Surface *SDL_CreateRGBSurfaceWithFormatFrom(void *pixels, int width, int height, int depth, int pitch, Uint32 format)
{
    int bpp;
    Uint32 r, g, b, a;
    (void)depth;
    if (!SDL_PixelFormatEnumToMasks(format, &bpp, &r, &g, &b, &a)) return NULL;
    return SDL_CreateRGBSurfaceFrom(pixels, width, height, bpp, pitch, r, g, b, a);
}

/* ---- files: macros over the same struct in 2.0.5 ---- */

Sint64 SDL_RWsize(SDL_RWops *c) { return c->size(c); }
Sint64 SDL_RWseek(SDL_RWops *c, Sint64 offset, int whence) { return c->seek(c, offset, whence); }
Sint64 SDL_RWtell(SDL_RWops *c) { return c->seek(c, 0, RW_SEEK_CUR); }
size_t SDL_RWread(SDL_RWops *c, void *ptr, size_t size, size_t maxnum) { return c->read(c, ptr, size, maxnum); }
size_t SDL_RWwrite(SDL_RWops *c, const void *ptr, size_t size, size_t num) { return c->write(c, ptr, size, num); }
int SDL_RWclose(SDL_RWops *c) { return c->close(c); }

/* ---- controllers ---- */

SDL_GameControllerType SDL_GameControllerGetType(SDL_GameController *c)
{
    (void)c;
    return SDL_CONTROLLER_TYPE_UNKNOWN;
}

int SDL_GameControllerRumble(SDL_GameController *c, Uint16 low, Uint16 high, Uint32 ms)
{
    (void)c; (void)low; (void)high; (void)ms;
    return -1; /* the console's pads have no motors */
}

SDL_JoystickID SDL_JoystickGetDeviceInstanceID(int device_index)
{
    SDL_JoystickID id = -1;
    SDL_Joystick *j = SDL_JoystickOpen(device_index);
    if (j) {
        id = SDL_JoystickInstanceID(j);
        SDL_JoystickClose(j); /* counted: one opened elsewhere stays open */
    }
    return id;
}

/* ---- smooth scaling of one texture (2.0.5 fixes it at creation) ---- */

int SDL_SetTextureScaleMode(SDL_Texture *texture, SDL_ScaleMode mode)
{
    enum { TEX_2D = 0x0DE1, MAG = 0x2800, MIN = 0x2801, NEAREST = 0x2600, LINEAR = 0x2601 };
    typedef void (*TexParameteri)(unsigned int, unsigned int, int);
    static TexParameteri texParameteri;
    const int filter = mode == SDL_ScaleModeNearest ? NEAREST : LINEAR;
    if (!texParameteri) texParameteri = (TexParameteri)SDL_GL_GetProcAddress("glTexParameteri");
    if (!texParameteri || SDL_GL_BindTexture(texture, NULL, NULL) != 0) return -1;
    texParameteri(TEX_2D, MIN, filter);
    texParameteri(TEX_2D, MAG, filter);
    SDL_GL_UnbindTexture(texture);
    return 0;
}

/* ---- audio streams (SDL2_mixer's WAV music): linear resampling ---- */

struct _SDL_AudioStream
{
    SDL_AudioFormat src_format, dst_format;
    int src_channels, dst_channels;
    double step;        /* source frames per output frame */
    double pos;         /* of the next output frame: 0 = prev, 1 = the next one put */
    float prev[8];      /* the last source frame, in output channels */
    int have_prev;
    Uint8 *buf;         /* converted sound waiting: [head, tail) */
    size_t head, tail, cap;
    Uint8 part[64];     /* a source frame put in pieces */
    int part_len;
};

static float ReadSample(const Uint8 *p, SDL_AudioFormat f)
{
    switch (f) {
    case AUDIO_U8: return (*p - 128) / 128.0f;
    case AUDIO_S8: return *(const Sint8 *)p / 128.0f;
    case AUDIO_S16LSB: { Sint16 v; SDL_memcpy(&v, p, 2); return v / 32768.0f; }
    case AUDIO_S32LSB: { Sint32 v; SDL_memcpy(&v, p, 4); return (float)(v / 2147483648.0); }
    default: { float v; SDL_memcpy(&v, p, 4); return v; }
    }
}

static void WriteSample(Uint8 *p, SDL_AudioFormat f, float v)
{
    v = v > 1.0f ? 1.0f : (v < -1.0f ? -1.0f : v);
    switch (f) {
    case AUDIO_U8: *p = (Uint8)(v * 127.0f + 128.0f); break;
    case AUDIO_S8: *(Sint8 *)p = (Sint8)(v * 127.0f); break;
    case AUDIO_S16LSB: { Sint16 s = (Sint16)(v * 32767.0f); SDL_memcpy(p, &s, 2); break; }
    case AUDIO_S32LSB: { Sint32 s = (Sint32)(v * 2147483392.0); SDL_memcpy(p, &s, 4); break; }
    default: SDL_memcpy(p, &v, 4); break;
    }
}

static int KnownFormat(SDL_AudioFormat f)
{
    return f == AUDIO_U8 || f == AUDIO_S8 || f == AUDIO_S16LSB || f == AUDIO_S32LSB || f == AUDIO_F32LSB;
}

SDL_AudioStream *SDL_NewAudioStream(const SDL_AudioFormat src_format, const Uint8 src_channels, const int src_rate,
                                    const SDL_AudioFormat dst_format, const Uint8 dst_channels, const int dst_rate)
{
    SDL_AudioStream *s;
    if (!KnownFormat(src_format) || !KnownFormat(dst_format) || !src_channels || src_channels > 8 ||
        !dst_channels || dst_channels > 8 || src_rate <= 0 || dst_rate <= 0) {
        SDL_SetError("audio stream: format not supported");
        return NULL;
    }
    s = (SDL_AudioStream *)SDL_calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->src_format = src_format; s->dst_format = dst_format;
    s->src_channels = src_channels; s->dst_channels = dst_channels;
    s->step = (double)src_rate / dst_rate;
    return s;
}

static int Reserve(SDL_AudioStream *s, size_t more)
{
    if (s->head) {
        SDL_memmove(s->buf, s->buf + s->head, s->tail - s->head);
        s->tail -= s->head;
        s->head = 0;
    }
    if (s->tail + more > s->cap) {
        const size_t cap = (s->tail + more) * 2;
        Uint8 *b = (Uint8 *)SDL_realloc(s->buf, cap);
        if (!b) return SDL_OutOfMemory();
        s->buf = b;
        s->cap = cap;
    }
    return 0;
}

static void PutFrame(SDL_AudioStream *s, const Uint8 *in)
{
    const int ssize = SDL_AUDIO_BITSIZE(s->src_format) / 8, dsize = SDL_AUDIO_BITSIZE(s->dst_format) / 8;
    float src[8], cur[8];
    int c;
    for (c = 0; c < s->src_channels; ++c) src[c] = ReadSample(in + c * ssize, s->src_format);
    if (s->dst_channels == 1 && s->src_channels > 1) cur[0] = (src[0] + src[1]) * 0.5f;
    else for (c = 0; c < s->dst_channels; ++c) cur[c] = src[c < s->src_channels ? c : c % s->src_channels];
    if (!s->have_prev) { /* the very first frame: starts at it */
        SDL_memcpy(s->prev, cur, sizeof(cur));
        s->have_prev = 1;
        s->pos = 1.0;
    }
    while (s->pos <= 1.0) {
        for (c = 0; c < s->dst_channels; ++c) {
            WriteSample(s->buf + s->tail, s->dst_format, s->prev[c] + (cur[c] - s->prev[c]) * (float)s->pos);
            s->tail += dsize;
        }
        s->pos += s->step;
    }
    s->pos -= 1.0;
    SDL_memcpy(s->prev, cur, sizeof(cur));
}

int SDL_AudioStreamPut(SDL_AudioStream *s, const void *data, int len)
{
    const Uint8 *in = (const Uint8 *)data;
    int frame, frames;
    if (!s || !in || len < 0) return SDL_SetError("audio stream: bad data");
    frame = SDL_AUDIO_BITSIZE(s->src_format) / 8 * s->src_channels;
    frames = (len + s->part_len) / frame;
    if (Reserve(s, (size_t)(frames / s->step + 2) * (SDL_AUDIO_BITSIZE(s->dst_format) / 8) * s->dst_channels) < 0) return -1;
    while (len > 0) {
        if (s->part_len || len < frame) {
            const int n = SDL_min(frame - s->part_len, len);
            SDL_memcpy(s->part + s->part_len, in, n);
            s->part_len += n; in += n; len -= n;
            if (s->part_len < frame) break;
            PutFrame(s, s->part);
            s->part_len = 0;
        } else {
            PutFrame(s, in);
            in += frame; len -= frame;
        }
    }
    return 0;
}

int SDL_AudioStreamAvailable(SDL_AudioStream *s) { return s ? (int)(s->tail - s->head) : 0; }

void SDL_AudioStreamClear(SDL_AudioStream *s)
{
    if (!s) return;
    s->head = s->tail = 0;
    s->part_len = s->have_prev = 0;
    s->pos = 0;
}

int SDL_AudioStreamGet(SDL_AudioStream *s, void *out, int len)
{
    int frame, n;
    if (!s || !out || len < 0) return SDL_SetError("audio stream: bad buffer");
    frame = SDL_AUDIO_BITSIZE(s->dst_format) / 8 * s->dst_channels;
    n = SDL_min(len, SDL_AudioStreamAvailable(s));
    n -= n % frame;
    SDL_memcpy(out, s->buf + s->head, n);
    s->head += n;
    return n;
}

int SDL_AudioStreamFlush(SDL_AudioStream *s) { (void)s; return 0; } /* nothing is held back */

void SDL_FreeAudioStream(SDL_AudioStream *s)
{
    if (!s) return;
    SDL_free(s->buf);
    SDL_free(s);
}
