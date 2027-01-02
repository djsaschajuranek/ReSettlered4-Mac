/* The living map: ground, figures, light and weather over what the game draws (patches/s4/world.c).
 * Goes on where tl_fine_msl.h ends, in one library. Everything is made of the same pixels as the sharp
 * pictures, two to one of the game's, and stands still on the map while it scrolls. */

struct World {
    float4 view;        /* time, zoom, night, dusk */
    float4 place;       /* where map cell 0,0 lies on the target, the target's size */
    float4 season;      /* spring, autumn, winter, high summer */
    float4 weather;     /* rain, falling snow, mist, clouds */
    float4 wind;        /* strength, storm, lightning, puddles */
    float4 ambient;     /* the light's colour, strength of the colours */
    float4 on;          /* nature, water, village, day and night */
    float4 more;        /* rainbow, mirror, whether a ship is in view, how dark the shadows are */
    float4 sun;         /* where they fall: to the side and up the screen, for each pixel of height */
    float4 dawn;        /* mist on the water, how the breakers glow, how many of homes */
    float4 homes[8];    /* the players' starts in view: where, in the game's pixels, the people, a turn of its own */
};
struct Own {
    float4 mode;        /* flat, specular, fine filter, smooth figures */
    float4 slot;        /* the picture on the game's sheet: x, y, width, height */
    float4 sharp;       /* its place on the sharp sheet, there, winter there */
    float4 what;        /* kind, object, sway, value */
    float4 turn, turn2; /* where a mill's sails turn: x, y and the ellipse's three numbers; whether it casts a shadow; its turn in a field's waves, or the column a house begins in; the light it lacks */
    float4 made;        /* a ball: its colour and 1; a building site: 0, the pieces set, 0 and 2 */
};
struct Sprite { Own own; World w; uint4 tiles[48]; };    /* tiles: SharpPic's */
struct Both { float4 c [[color(0)]]; float4 glow [[color(1)]]; };

constexpr sampler soft(filter::linear, address::clamp_to_edge);
constant float3 GREY = float3(0.3, 0.59, 0.11);

static float lum(float3 c) { return dot(c, GREY); }
static float hash(float2 p)
{
    uint2 q = uint2(int2(floor(p)));
    uint h = q.x * 0x9e3779b1u ^ q.y * 0x85ebca77u;
    h = (h ^ h >> 15) * 0x2c1b3c6du;
    h = (h ^ h >> 12) * 0x297a2d39u;
    return float((h ^ h >> 15) & 0xffffff) / 16777216.0;
}
/* three numbers from one hash, for what is asked at every pixel */
static float3 hash3(float2 p)
{
    uint2 q = uint2(int2(floor(p)));
    uint h = q.x * 0x9e3779b1u ^ q.y * 0x85ebca77u;
    h = (h ^ h >> 15) * 0x2c1b3c6du;
    h = (h ^ h >> 12) * 0x297a2d39u;
    h ^= h >> 15;
    return float3(uint3(h, h >> 10, h >> 20) & 1023u) / 1024.0;
}
/* 4 x 4 ordered dither: few steps instead of soft blends */
static float bayer(float2 p)
{
    const int b[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    int2 q = int2(p) & 3;
    return (float(b[q.y * 4 + q.x]) + 0.5) / 16.0;
}
static float steps(float x, float n, float2 p) { return floor(x * n + bayer(p)) / n; }
/* The map's half pixel. The nudge keeps rounding from choosing a side by chance where a pixel's middle
 * lies between two, which made stripes. */
static float2 half_pixel(float2 frag, constant World &w) { return floor((frag - w.place.xy) / w.view.y * 2.0 + 0.015); }
/* The dither's own pixel. A half pixel smaller than the screen's skips places of its 4 x 4 pattern, and
 * what is left beats with the screen: large squares on snow. From far out it goes by the screen's. */
static float2 grain_of(float2 frag, float2 p, float2 origin, float zoom) { return zoom < 2.0 ? floor(frag - floor(origin)) : p; }
/* the noise texture, 1024 x 1024: r fine, g middle, b broad, a clouds */
static float4 cloudy(texture2d<float> noise, float2 p) { return noise.read(uint2(int2(floor(p)) & 1023)); }
constexpr sampler wraps(filter::linear, address::repeat);
/* the same between its points too: nothing drawn from it has corners */
static float4 drift(texture2d<float> noise, float2 p) { return noise.sample(wraps, p / 1024.0); }
static float vnoise(float2 p)
{
    float2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    /* hash() of the four corners at once: neighbours share their products, which cost the most */
    uint2 q = uint2(int2(floor(p))) * uint2(0x9e3779b1u, 0x85ebca77u);
    uint4 h = (q.x + uint4(0, 0x9e3779b1u, 0, 0x9e3779b1u)) ^ (q.y + uint4(0, 0, 0x85ebca77u, 0x85ebca77u));
    h = (h ^ h >> 15) * 0x2c1b3c6du;
    h = (h ^ h >> 12) * 0x297a2d39u;
    float4 v = float4((h ^ h >> 15) & 0xffffff) / 16777216.0;
    return mix(mix(v.x, v.y, f.x), mix(v.z, v.w, f.x), f.y);
}
static float gust(float t, float2 p) { float g = max(0.0, sin(t * 1.1 - p.x * 0.012 - p.y * 0.006)); return g * g; }

/* ---- figures ---- */

static float3 leaves(float3 c, float2 q, constant Sprite &s)
{
    float id = s.own.what.y, kind = s.own.what.x, spring = s.w.season.x, autumn = s.w.season.y;
    if ((spring <= 0.0 && autumn <= 0.0) || (kind != 2.0 && kind != 8.0) || c.g <= c.r * 1.12 || c.g <= c.b * 1.12)
        return c;
    float tone = hash(float2(id, 3.0)), l = lum(c), n = vnoise(q / 5.0), fine = hash(q + id);
    if (kind == 8.0) {
        /* bushes and tufts only fade */
        float3 dry = saturate((l * 0.95 + 0.05) * mix(float3(1.42, 1.16, 0.62), float3(1.46, 0.98, 0.56), tone));
        return mix(c, dry, 0.8 * step(0.6 * n + 0.4 * fine, autumn * 1.05));
    }
    if (spring > 0.0 && n * 0.85 + fine * 0.15 > 0.86 - 0.28 * spring) {      /* in tufts: single pixels flicker */
        float3 petal = tone > 0.5 ? float3(1.14, 0.86, 0.90) : float3(1.12, 1.03, 0.82);
        /* hardly any green below them, or pink turns grey */
        return mix(c, min(l * 0.95 + 0.36, 0.80) * petal, 0.94);
    }
    if (autumn > 0.0) {
        float h = tone + 0.35 * (n - 0.5);
        float3 t = h > 0.66 ? float3(1.50, 0.82, 0.56) : h > 0.33 ? float3(1.50, 1.04, 0.58) : float3(1.42, 1.24, 0.62);
        if (0.6 * n + 0.4 * fine < autumn * 1.05)
            return saturate((l * 0.95 + 0.05) * t);
    }
    return c;
}

/* thatch: the game's is as yellow as a lemon */
static float3 thatch(float3 c)
{
    float yellow = smoothstep(0.18, 0.45, min(c.r, c.g) - c.b) * smoothstep(0.62, 0.78, c.g / max(c.r, 0.02));
    return mix(c, lum(c) * float3(1.22, 1.00, 0.56), 0.70 * yellow);
}

/* The latest that turns_white and roof_white ever say. From then on everything is white: nobody needs to ask the
 * noise, which took a third of the time of all figures in deep winter. */
constant float ALL_WHITE = 0.901;

/* bough by bough, each object at its own time: pixel by pixel looks like dust */
static float turns_white(float id, float2 q)
{
    float n = 0.62 * vnoise(q / float2(15.0, 10.0) + id * 5.7) + 0.30 * vnoise(q / 6.0) + 0.08 * vnoise(q / 2.5);
    return 0.12 + 0.18 * hash(float2(id, 9.0)) + 0.6 * saturate((n - 0.2) * 1.6);
}

/* Snow on a house grows in patches from the high places down, not pixel by pixel: when it lies at q. what: the object. */
static float roof_white(float id, float2 q, float high)
{
    float n = 0.72 * vnoise(q / 40.0 + id * 7.3) + 0.24 * vnoise(q / float2(22.0, 13.0) + id * 3.1) + 0.04 * vnoise(q / 4.0);
    return 0.10 + 0.08 * hash(float2(id, 9.0)) + 0.62 * saturate((n - 0.22) * 1.6) + 0.10 * high;
}

/* Where the snow slid off this one house, below 0: two of a kind never look the same. Some lose little, some a third.
 * q: from the house's own corner, so that it lies still whoever steps out. */
static float slid_off(float id, float2 q)
{
    float n = 0.70 * vnoise(q / float2(38.0, 26.0) + id * 11.3) + 0.24 * vnoise(q / float2(15.0, 9.0) + id * 4.7) + 0.06 * vnoise(q / 3.0);
    return n - 0.27 - 0.20 * hash(float2(id, 21.0));
}

/* the season on the game's own picture, until the sharp one is there */
static float3 plain_season(float3 c, float2 q, constant Sprite &s)
{
    float kind = s.own.what.x;
    if (kind != 2.0 && kind != 3.0 && kind != 5.0 && kind != 8.0 && kind != 9.0 && kind != 11.0)
        return c;
    if (kind == 5.0)
        c = thatch(c);
    if (s.w.season.z <= ALL_WHITE && s.w.season.z <= (kind == 5.0 ? roof_white(s.own.what.y, q, q.y / (s.own.slot.w * 2.0)) : turns_white(s.own.what.y, q)))
        return leaves(c, q, s);
    float l = lum(c), n = 0.5 * vnoise(q / 4.0) + 0.6 * l;
    if (kind == 8.0 || kind == 11.0)        /* little stays on signs, reeds and grass */
        return mix(mix(float3(l), c, 0.55), float3(0.86, 0.91, 0.97) * (0.72 + 0.45 * l), 0.34);
    if (kind != 9.0 && c.g > c.r * 1.05 && c.g > c.b * 1.05)
        c = kind == 3.0 ? c : l * float3(1.30, 1.12, 0.90);     /* firs stay green */
    if (kind == 2.0)     /* calm: a crown in speckles looks dead */
        return mix(c, float3(0.86, 0.91, 0.97) * (0.72 + 0.45 * l), 0.62);
    if (kind == 3.0)     /* a fir that falls has no sharp picture yet: as white as the ones beside it */
        return mix(c, float3(0.88, 0.93, 0.98) * (0.74 + 0.45 * l), 0.88 * step(0.30, n));
    if (kind == 5.0) {
        /* windows, flags and what the sun does not reach stay free: where the walls are nobody knows yet */
        if (c.b > c.r * 1.15 && c.b > 0.30)
            return c;
        /* thinner from the roof down */
        float low = smoothstep(0.30, 0.72, q.y / (s.own.slot.w * 2.0) + 0.12 * vnoise(q / 7.0));
        return mix(c, float3(0.88, 0.94, 1.0) * (0.72 + 0.45 * l), 0.80 * smoothstep(0.30, 0.42, 0.55 * vnoise(q / 17.0 + s.own.what.y * 3.1) + 0.14 + 0.5 * l - 0.45 * low));
    }
    float white = 0.70 * step(0.38, n);
    return mix(c, float3(0.90, 0.95, 1.0) * (0.60 + 0.55 * l), white);
}

/* Three programs of one source: a graphics card sets aside for each pixel what the longest way through would
 * need, and the few coarse pictures need ten times as much as the sharp ones. */
enum { COARSE, SHARP, HOUSE };              /* gpu.c's order; HOUSE: with tiles */

/* one pixel of the sharp picture, premultiplied, with the season on it */
template <int HOW> static float4 texel(texture2d<float> tex, texture2d<float> hd, texture2d<float> snow, texture2d<float> tiles,
                    texture2d<float> white_tiles, constant Sprite &s, int2 at, thread float4 &glow)
{
    int2 size = int2(s.own.slot.zw) * 2;
    glow = 0.0;
    if (any(at < 0) || any(at >= size))
        return 0.0;
    int n = at.y / 64 * ((size.x + 63) / 64) + at.x / 64;
    uint tile = HOW == HOUSE && n < 192 ? s.tiles[n / 4][n % 4] : 0;
    if (HOW == HOUSE && tile == 1) {
        /* not there yet: the game's own pixel where it changed, else the house's */
        float4 own = tex.read(uint2(s.own.slot.xy) + uint2(at / 2));
        uint2 h = uint2((at & ~1) + int2(s.own.sharp.xy));
        float4 a = hd.read(h), b = hd.read(h + uint2(1, 0)), c = hd.read(h + uint2(0, 1)), d = hd.read(h + uint2(1, 1));
        float2 e = float2(at / 2) - s.own.turn.xy;
        /* beside the sails nothing moves until the picture is another one */
        bool sails = s.own.turn.z * e.x * e.x + 2.0 * s.own.turn.w * e.x * e.y + s.own.turn2.x * e.y * e.y < 1.0;
        bool same = !sails || (own.a > 0.9 && min(min(a.a, b.a), min(c.a, d.a)) > 0.9 &&
                    distance((a.rgb + b.rgb + c.rgb + d.rgb) / 4.0, own.rgb) < 0.16);
        if (!same) {
            glow.a = own.a > 0.9 ? 1.0 : 0.0;
            return float4(thatch(own.rgb) * own.a, own.a);
        }
        tile = 0;
    }
    uint2 p = tile ? uint2((tile - 2) % 64, (tile - 2) / 64) * 64 + uint2(at % 64) : uint2(at + int2(s.own.sharp.xy));
    float2 q = float2(at);
    float id = s.own.what.y, winter = s.w.season.z;
    bool both = s.own.sharp.w > 0.5 && winter > 0.0;
    float4 lies = both ? (tile ? white_tiles.read(p) : snow.read(p)) : 0.0;
    bool house = HOW == HOUSE || s.own.what.x == 5.0;
    float4 c = both && winter > ALL_WHITE && !house ? lies : tile ? tiles.read(p) : hd.read(p);
    if (c.a == 0.0 && lies.a == 0.0)
        return 0.0;
    if (both && house) {
        float2 a = q - float2(s.own.turn2.z, s.own.made.x) * 2.0;
        /* only what the snow covers may be without it; the rest of the winter picture stays */
        bool cover = lum(lies.rgb) - lum(c.rgb) > 0.10;
        float off = cover ? slid_off(id, a) : 1.0;
        if (off < 0.0) {
            /* wet, with a breath of frost, and in the shade of what still lies above */
            float wet = smoothstep(0.1, 0.5, winter), shade = slid_off(id, a - float2(0.0, 3.0)) > 0.0 ? 0.60 : 0.88;
            c.rgb = mix(c.rgb, mix(mix(c.rgb, float3(lum(c.rgb)), 0.22) * shade, float3(0.80, 0.87, 0.97), 0.08), wet);
        } else if (winter > ALL_WHITE) {
            /* a lip where it ends below */
            c = lies;
            c.rgb *= cover && slid_off(id, a + float2(0.0, 2.0)) < 0.0 ? float3(0.82, 0.87, 0.94) : float3(1.0);
        } else {
            a.y = q.y;
            float high = q.y / float(size.y), left = winter - roof_white(id, a, high);
            if (left > -0.12) {
                float more = lum(lies.rgb) - lum(c.rgb);
                if (left > 0.0) {
                    /* a lip where it ends below, in the shade there */
                    bool end = more > 0.10 && winter < roof_white(id, a + float2(0.0, 2.0), high);
                    c = lies;
                    c.rgb *= end ? float3(0.80, 0.86, 0.94) : float3(1.0);
                } else if (more > 0.10 && winter > roof_white(id, a - float2(0.0, 2.0), high))
                    c.rgb *= float3(0.52, 0.56, 0.68);
            }
        }
    } else if (both && winter <= ALL_WHITE) {
        if (winter > turns_white(id, q))
            c = lies;
        else
            c.rgb = leaves(c.rgb, q, s);
    } else if (!both) {
        c.rgb = leaves(c.rgb, q, s);
    }
    int code = int(c.a * 255.0 + 0.5);
    if (code >= 252 && code <= 254) {
        c.a = 1.0;
        float t = s.w.view.x;
        if (code == 253) {
            float f = 0.88 + 0.12 * sin(t * 11.0 + id + q.y * 0.2);
            glow.rgb = saturate(c.rgb * 1.1) * f;
        } else {
            float h = hash(float2(id, floor(q.x / 34.0)));
            float lit = smoothstep(0.22 + 0.35 * h, 0.26 + 0.35 * h, s.w.view.z);
            float3 pane = code == 254 ? float3(1.0, 0.80, 0.36) * (0.86 + 0.14 * float(at.y % 10 > 1)) : float3(0.62, 0.33, 0.10);
            glow.rgb = pane * lit * (0.97 + 0.03 * sin(t * 6.0 + h * 40.0));
        }
    }
    if ((HOW == HOUSE || s.own.what.x == 5.0) && code == 255)
        c.rgb = thatch(c.rgb);
    glow.a = c.a > 0.9 ? 1.0 : 0.0;
    c.rgb *= c.a;
    return c;
}

/* A house that is being built: block after block falls into its place, from the foot up, each course a little out of
 * order. at: a place in the picture in half pixels, moved to where the block there comes from; false: nothing yet. */
static bool built(texture2d<float> pieces, thread float2 &at, float2 size, float set, thread float &fresh)
{
    int2 p = int2(floor(at * 0.5)), most = int2(size * 0.5) - 1;
    float4 k = pieces.read(uint2(clamp(p, int2(0), most)));
    float left = 1.0 - fract(set), now = floor(set);
    if (k.a > 0.5 && dot(floor(k.rg * 255.0 + 0.5), float2(1.0, 256.0)) < now)
        return true;
    /* the next one, on its way down */
    float high = floor(left * left * 13.0);
    k = pieces.read(uint2(clamp(p + int2(0, int(high)), int2(0), most)));
    if (fract(set) == 0.0 || p.y + int(high) > most.y || k.a < 0.5 || dot(floor(k.rg * 255.0 + 0.5), float2(1.0, 256.0)) != now)
        return false;
    at.y += high * 2.0;
    fresh = left;
    return true;
}

static bool painted_shadow(texture2d<float> tex, float2 at)
{
    float4 c = tex.read(uint2(at));
    return c.a > 0.02 && c.a < 0.8 && max(c.r, max(c.g, c.b)) < 0.02;
}

/* where one can build: a ball in the game's colour, round at every size */
static float4 ball(float2 q, float3 tint, float edge)
{
    float2 p = (q - float2(0.46, 0.44)) / 0.36;
    float r = length(p), in = smoothstep(1.0 + edge, 1.0 - edge, r);
    float shade = 0.42 * smoothstep(1.25, 0.55, length((q - float2(0.56, 0.62)) / float2(0.40, 0.30)));
    float3 n = float3(p, sqrt(max(0.0, 1.0 - r * r)));
    float lit = saturate(dot(n, normalize(float3(-0.45, -0.60, 0.70))));
    float3 c = tint * (0.40 + 0.75 * lit) + 0.45 * pow(lit, 14.0);
    c *= 1.0 - 0.35 * smoothstep(0.72, 1.0, r);
    float a = in + shade * (1.0 - in);
    return a > 0.0 ? float4(saturate(c) * in / a, a) : float4(0.0);
}

template <int HOW> static Both sprite(In in, constant Sprite &s, texture2d<float> tex, sampler smp, texture2d<float> hd,
                                      texture2d<float> snow, texture2d<float> tiles, texture2d<float> white_tiles, texture2d<float> pieces)
{
    constant Own &o = s.own;
    float2 size = float2(tex.get_width(), tex.get_height());
    float4 d = o.mode.x > 0.5 ? in.fd : in.vd, sp = o.mode.x > 0.5 ? in.fs : in.vs;
    float2 step = fwidth(in.uv) * size;
    float reach = max(step.x, step.y);
    float4 t, glow = 0.0;
    float bow = 0.0, fresh = 0.0;
    if (o.made.w > 1.5) {
        /* the shadow painted into it is that of the whole house: a site goes without */
        float2 at = (in.uv * size - o.slot.xy) * 2.0;
        if (!built(pieces, at, o.slot.zw * 2.0, o.made.y, fresh) || painted_shadow(tex, at * 0.5 + o.slot.xy))
            return {float4(0.0), float4(0.0)};
        in.uv = (at * 0.5 + o.slot.xy) / size;
    }
    if (HOW != COARSE) {
        float2 p = (in.uv * size - o.slot.xy) * 2.0, w = max(step * 2.0, 1e-4);
        if (o.what.z > 0.0) {
            float up = saturate(1.0 - p.y / (o.slot.w * 2.0)), time = s.w.view.x, id = o.what.y;
            float sway = 0.45 * sin(time * 1.5 + id * 1.7) + 0.2 * sin(time * 4.1 + p.y * 0.09 + id) * (1.0 - s.w.season.z) +
                         1.1 * gust(time, float2(id * 13.0, 0.0));
            if (o.turn2.z > 0.0) {
                /* waves through the stalks: they bow one after the other, and shine as they do */
                bow = max(0.0, sin(time * 1.7 - o.turn2.z - p.x * 0.030 - p.y * 0.012));
                bow *= bow * (1.0 - 0.8 * s.w.season.z);
                sway = 0.9 * bow + 0.12 * sin(time * 3.7 + p.x * 0.11);
                up = saturate(up * 3.0);
            }
            /* not in whole pixels: the rows would jump one by one and tear the boughs */
            p.x -= sway * o.what.z * up * up * s.w.wind.x * 2.0 * (1.0 - 0.6 * s.w.season.z);    /* stiff with frost */
        }
        int many = max(w.x, w.y) > 3.2 ? 3 : 2;
        if (max(w.x, w.y) > 1.2) {
            /* seen from far out several of its pixels fall on one of the screen: all of them count, or it flickers */
            t = 0.0;
            for (int k = 0; k < many * many; k++) {
                float4 g;
                t += texel<HOW>(tex, hd, snow, tiles, white_tiles, s, int2(floor(p + ((float2(k % many, k / many) + 0.5) / float(many) - 0.5) * w)), g);
                glow += g;
            }
            t /= float(many * many), glow /= float(many * many);
        } else {
        float2 seam = floor(p + 0.5), at = seam + clamp((p - seam) / w, -0.5, 0.5) - 0.5;
        int2 i = int2(floor(at));
        float2 f = at - floor(at);
        /* only on a seam between the map's pixels do its neighbours show; elsewhere one is enough */
        t = texel<HOW>(tex, hd, snow, tiles, white_tiles, s, i, glow);
        if (f.x > 0.004) {
            float4 g;
            t = mix(t, texel<HOW>(tex, hd, snow, tiles, white_tiles, s, i + int2(1, 0), g), f.x);
            glow = mix(glow, g, f.x);
        }
        if (f.y > 0.004) {
            float4 g, below = texel<HOW>(tex, hd, snow, tiles, white_tiles, s, i + int2(0, 1), g);
            if (f.x > 0.004) {
                float4 g2;
                below = mix(below, texel<HOW>(tex, hd, snow, tiles, white_tiles, s, i + int2(1, 1), g2), f.x);
                g = mix(g, g2, f.x);
            }
            t = mix(t, below, f.y);
            glow = mix(glow, g, f.y);
        }
        }
        t = t.a > 0.0 ? float4(min(t.rgb / t.a, 1.0), t.a) : float4(0.0);
        /* the painted shadow, nothing but black, gives way to the sun's */
        if (o.turn2.y > 0.5 && t.a < 0.8 && max(t.r, max(t.g, t.b)) < 0.02)
            t.a = 0.0;
    } else if (o.made.w > 0.5 && o.made.w < 1.5) {
        float2 q = (in.uv * size - o.slot.xy) / o.slot.zw;
        t = ball(q, o.made.rgb, max(step.x, step.y) / o.slot.z * 1.6);
        glow.a = t.a > 0.9 ? 1.0 : 0.0;
    } else if (o.what.x >= 12.0) {
        /* our own little pictures: animals, torches, birds */
        float2 p = in.uv * size;
        t = tex.read(uint2(clamp(p, 0.0, size - 1.0)));
        int code = int(t.a * 255.0 + 0.5);
        glow.a = t.a > 0.9 ? 1.0 : 0.0;
        if (code == 253 || code == 254) {
            t.a = 1.0;
            glow.rgb = t.rgb * (code == 253 ? 1.0 : smoothstep(0.15, 0.4, s.w.view.z));
        }
        t.a *= d.a;
    } else {
        t = o.mode.z > 0.5 && reach < 0.99 ? fine(tex, smp, in.uv) : tex.sample(smp, in.uv);
        if (o.mode.z > 0.5 && o.mode.w > 0.5 && reach < 0.99) {
            float4 x = smooth_edges(tex, smp, in.uv, reach);
            float4 m = mix(float4(t.rgb * t.a, t.a), x, SMOOTH_SHARE);
            t = m.a > 0.0 ? float4(min(m.rgb / m.a, 1.0), m.a) : float4(0.0);
        }
        glow.a = o.what.x > 0.0 && t.a > 0.9 ? 1.0 : 0.0;
        if (o.turn2.y > 0.5 && t.a < 0.8 && max(t.r, max(t.g, t.b)) < 0.02)
            t.a = 0.0;
        if (t.a > 0.9)
            t.rgb = plain_season(t.rgb, floor((in.uv * size - o.slot.xy) * 2.0), s);
    }
    float3 rgb = t.rgb * d.rgb * (1.0 + 0.30 * bow + 0.25 * fresh) * (1.0 - o.turn2.w);
    if (o.made.w > 1.5)
        glow.rgb = 0.0;         /* nobody lives there yet */
    if (o.mode.y > 0.5)
        rgb = min(rgb + sp.rgb, float3(1.0));
    Both b;
    b.c = float4(rgb, t.a);
    /* a shadow only dims what glows below it */
    b.glow = float4(glow.rgb * lum(d.rgb), t.a > 0.9 ? 1.0 : t.a * 0.5);
    if (glow.a < 0.5)
        b.glow = float4(0.0, 0.0, 0.0, t.a > 0.9 ? 0.0 : t.a * 0.3);
    if (glow.a >= 0.5 && t.a > 0.9)
        b.glow.a = 1.0;
    return b;
}

#define WORLD_SPRITE(name, HOW) \
    fragment Both name(In in [[stage_in]], constant Sprite &s [[buffer(0)]], \
                       texture2d<float> tex [[texture(0)]], sampler smp [[sampler(0)]], \
                       texture2d<float> hd [[texture(1)]], sampler s1 [[sampler(1)]], \
                       texture2d<float> snow [[texture(2)]], sampler s2 [[sampler(2)]], \
                       texture2d<float> tiles [[texture(3)]], sampler s3 [[sampler(3)]], \
                       texture2d<float> white_tiles [[texture(4)]], sampler s4 [[sampler(4)]], \
                       texture2d<float> pieces [[texture(5)]], sampler s5 [[sampler(5)]]) \
    { return sprite<HOW>(in, s, tex, smp, hd, snow, tiles, white_tiles, pieces); }
WORLD_SPRITE(world_sprite, COARSE)
WORLD_SPRITE(world_sharp, SHARP)
WORLD_SPRITE(world_house, HOUSE)

/* the ground's three masks from one net of corners (GpuCorner in rt.h); pixels to clip space as in tl.vert */
struct Corner { float2 p [[attribute(0)]]; float4 a [[attribute(1)]], b [[attribute(2)]], c [[attribute(3)]]; };
struct Masks { float4 p [[position]]; float4 a [[user(m0)]], b [[user(m1)]], c [[user(m2)]]; };
struct MasksIn { float4 a [[user(m0)]], b [[user(m1)]], c [[user(m2)]]; };
vertex Masks world_corner(Corner in [[stage_in]], constant float4 &size [[buffer(0)]])
{
    float2 p = (in.p + 0.5) / size.xy * 2.0 - 1.0;
    return {float4(p.x, -p.y, 0.0, 1.0), in.a.zyxw, in.b.zyxw, in.c.zyxw};
}
fragment Out world_mask(MasksIn in [[stage_in]], constant float4 &which [[buffer(0)]])
{
    return {which.x < 0.5 ? in.a : which.x < 1.5 ? in.b : in.c};
}

/* a round light, brightest in the middle; wider than high like everything that lies on the ground */
fragment Out world_spot(In in [[stage_in]], constant float4 &none [[buffer(0)]])
{
    float2 p = in.uv * 2.0 - 1.0;
    float r = dot(p, p);
    return {float4(in.vd.rgb * (exp(-r * 4.5) - 0.011) * step(r, 1.0), 0.0)};
}

/* a shadow on the ground: all or nothing, so that two over each other are no darker */
fragment Out world_shade(In in [[stage_in]], constant float4 &none [[buffer(0)]], texture2d<float> tex [[texture(0)]], sampler smp [[sampler(0)]])
{
    if (tex.sample(smp, in.uv).a < 0.8)
        discard_fragment();
    return {float4(0.0, 0.0, 0.0, 1.0)};
}

fragment Out world_copy(In in [[stage_in]], constant World &w [[buffer(0)]],
                        texture2d<float> a [[texture(0)]], sampler sa [[sampler(0)]],
                        texture2d<float> b [[texture(1)]], sampler sb [[sampler(1)]],
                        texture2d<float> c [[texture(2)]], sampler sc [[sampler(2)]],
                        texture2d<float> d [[texture(3)]], sampler sd [[sampler(3)]],
                        texture2d<float> e [[texture(4)]], sampler se [[sampler(4)]])
{
    return {a.read(uint2(in.uv * w.place.zw))};
}

/* the small view's ground, which has no masks: white by its colour alone, but not water and the dark of the fog */
fragment Out world_snowed(In in [[stage_in]], constant World &w [[buffer(0)]],
                          texture2d<float> a [[texture(0)]], sampler sa [[sampler(0)]],
                          texture2d<float> b [[texture(1)]], sampler sb [[sampler(1)]],
                          texture2d<float> c [[texture(2)]], sampler sc [[sampler(2)]],
                          texture2d<float> d [[texture(3)]], sampler sd [[sampler(3)]],
                          texture2d<float> e [[texture(4)]], sampler se [[sampler(4)]])
{
    float4 t = a.read(uint2(in.uv * w.place.zw));
    float l = dot(t.rgb, GREY), water = smoothstep(0.0, 0.08, t.b - max(t.r, t.g * 0.95));
    float grass = smoothstep(-0.06, 0.04, t.g - t.r);
    float3 snow = float3(0.84, 0.90, 0.98) * (0.62 + 0.9 * l) * smoothstep(0.02, 0.22, l);
    /* the ground is white long before the trees are */
    float lies = smoothstep(0.02, 0.45, w.season.z);
    return {float4(mix(t.rgb, snow, lies * (1.0 - water) * (0.35 + 0.6 * grass)), t.a)};
}

/* the finished small view: what is green there takes the season's colour, and night falls on all of it */
fragment Out world_small(In in [[stage_in]], constant World &w [[buffer(0)]],
                         texture2d<float> a [[texture(0)]], sampler sa [[sampler(0)]],
                         texture2d<float> b [[texture(1)]], sampler sb [[sampler(1)]],
                         texture2d<float> c [[texture(2)]], sampler sc [[sampler(2)]],
                         texture2d<float> d [[texture(3)]], sampler sd [[sampler(3)]],
                         texture2d<float> e [[texture(4)]], sampler se [[sampler(4)]])
{
    float4 t = a.read(uint2(in.uv * w.place.zw));
    float l = lum(t.rgb), green = smoothstep(0.0, 0.10, t.g - 1.05 * max(t.r, t.b));
    float3 dry = saturate((l * 0.95 + 0.05) * float3(1.55, 1.12, 0.54)), frost = float3(0.86, 0.91, 0.97) * (0.62 + 0.6 * l);
    t.rgb = mix(t.rgb, dry, max(0.60 * w.season.y, 0.22 * w.season.w) * green);
    t.rgb = mix(t.rgb, frost, 0.60 * w.season.z * green);
    t.rgb = mix(t.rgb, float3(lum(t.rgb)), 0.35 * w.view.z) * w.ambient.rgb;
    return {float4(saturate(t.rgb), t.a)};
}

/* ---- the ground ---- */

struct Ground {
    texture2d<float> scene, mask, more, noise;
    float time, zoom;
    float2 origin, size, grain;
    /* where a pixel of the map lies on the textures */
    float2 uv(float2 p) const { return ((p + 0.5) * 0.5 * zoom + origin) / size; }
};

constant float3 SEA[9] = {
    float3(8, 26, 58) / 255, float3(11, 38, 76) / 255, float3(14, 53, 95) / 255,
    float3(19, 72, 114) / 255, float3(27, 94, 132) / 255, float3(42, 120, 148) / 255,
    float3(68, 150, 164) / 255, float3(108, 182, 182) / 255, float3(160, 214, 204) / 255,
};
constant float3 FOAM[3] = {float3(222, 238, 238) / 255, float3(182, 216, 221) / 255, float3(128, 184, 197) / 255};

/* The coast runs along the cells of the map, with a corner in each: a wide look at the distance rounds them, and
 * a slow noise bends the long straight pieces. sea_side: the way to the water. */
static float round_shore(Ground g, float2 p, float d, thread float2 &sea_side)
{
    float near = 0.0, far = 0.0;
    sea_side = 0.0;
    if (d >= 40.0)      /* out here the mix below gives d itself */
        return d;
    for (int k = 0; k < 8; k++) {
        float2 o = float2(cos(float(k) * 0.785), sin(float(k) * 0.785));
        float a = g.mask.sample(soft, g.uv(p + o * 17.0)).r, b = g.mask.sample(soft, g.uv(p + o.yx * 34.0)).r;
        near += a * 0.125, far += b * 0.125;
        sea_side += o * a + o.yx * b;
    }
    float is = (g.mask.sample(soft, g.uv(p)).r * 0.15 + near * 0.35 + far * 0.50 - 0.502) * 510.0;
    is += 6.0 * (drift(g.noise, p * 0.22).b - 0.5);
    return mix(is, d, smoothstep(24.0, 40.0, abs(d)));
}

/* A reef along some stretches of the coast: coral heads in shallow, clear water, by their place on the map. in: how much
 * of one is here */
static float3 reef(Ground g, float2 p, float d, float t, thread float &in)
{
    float where = drift(g.noise, p * 0.085 + 310.0).a;
    in = smoothstep(0.56, 0.63, where + 0.05 * (drift(g.noise, p * 0.5 + 40.0).b - 0.5)) * smoothstep(12.0, 26.0, d) * (1.0 - smoothstep(76.0, 104.0, d + 24.0 * (drift(g.noise, p * 0.4 + 200.0).b - 0.5)));
    if (in <= 0.0)
        return 0.0;
    /* the water moves what lies under it */
    float2 q = p + float2(1.6 * sin(t * 1.3 + p.y * 0.11), 0.8 * sin(t * 1.7 + p.x * 0.09));
    float3 c = mix(float3(0.30, 0.62, 0.62), float3(0.50, 0.74, 0.62), drift(g.noise, p * 0.7 + 90.0).b);     /* sand below */
    float3 heads = c;
    float2 cell = float2(27.0, 17.0), at = q / cell;
    float over = -1.0;
    for (int j = -1; j <= 1; j++)
        for (int i = -1; i <= 1; i++) {
            float2 k = floor(at) + float2(i, j), o = float2(hash(k * 3.0 + 7.0), hash(k * 3.0 + 19.0));
            float own = hash(k * 3.0 + 31.0), size = 0.26 + 0.60 * hash(k * 3.0 + 43.0) * hash(k * 3.0 + 57.0);
            /* they stand in groups, with bare sand between */
            float2 mid = (k + 0.2 + 0.6 * o) * cell;
            if (own > 1.6 * (drift(g.noise, mid * 0.9 + 60.0).b - 0.18))
                continue;
            float2 v = (at - k - 0.2 - 0.6 * o) * cell / 17.0;
            float r = length(v * float2(0.85, 1.25)) / size + 0.07 * sin(atan2(v.y, v.x) * 5.0 + own * 40.0) + 0.05 * sin(atan2(v.y, v.x) * 9.0 + own * 90.0);
            if (r > 1.0 || k.y + o.y < over)
                continue;
            over = k.y + o.y;
            /* one kind to a group, brown and dull green for the most part, and the water takes the red out of them */
            float kind = drift(g.noise, mid * 0.35 + 150.0).b + 0.16 * (own - 0.4);
            float3 hue = kind < 0.42 ? float3(0.40, 0.56, 0.40) : kind < 0.50 ? float3(0.62, 0.52, 0.36) : kind < 0.56 ? float3(0.80, 0.48, 0.42) :
                         kind < 0.62 ? float3(0.62, 0.48, 0.66) : float3(0.76, 0.66, 0.40);
            float light = 0.92 - 0.35 * (v.x + v.y) / size - 0.30 * smoothstep(0.62, 1.0, r);
            heads = mix(hue, c, 0.18) * floor((light + 0.22 * (hash(floor(q / 2.0) + 5.0) - 0.5)) * 6.0 + 0.5) / 6.0;
        }
    /* from far off only its colour */
    return mix(c, heads, 0.35 + 0.65 * smoothstep(0.45, 0.9, g.zoom));
}

/* where the ice breaks: x how far from the nearest crack, y a number for each floe */
static float2 floes(float2 a)
{
    float2 at = a / float2(40.0, 25.0), id = floor(at);
    float one = 9.0, two = 9.0, own = 0.0;
    for (int j = -1; j <= 1; j++)
        for (int i = -1; i <= 1; i++) {
            float2 k = id + float2(i, j);
            float far = length(at - k - 0.15 - 0.7 * hash3(k + 23.5).xy);
            if (far < one)
                two = one, one = far, own = hash(k + 5.5);
            else
                two = min(two, far);
        }
    return float2(two - one, own);
}

/* swell that runs to the shore, breaks, and washes up the sand; d in the game's pixels, land below 0 */
static float3 sea(Ground g, float3 land, float2 p, float d, float bright, float winter, float lake)
{
    float q = floor(g.time * 12.0) / 12.0;      /* drawn twelve times a second, like the game's own figures */
    float2 a = p * 0.5;
    float n = drift(g.noise, a - float2(q * 8.0, q * 3.0)).b, n2 = drift(g.noise, a + float2(q * 10.0, -q * 5.0)).g;
    float n3 = drift(g.noise, a - float2(q * 6.0, -q * 4.0)).r;
    float dither = bayer(g.grain);
    float along = drift(g.noise, float2(a.x, a.x * 0.31 + a.y * 0.2)).b;
    float beat = 2.0267, c = sin(beat * q + (a.x + a.y * 0.4) / 85.0 + 3.0 * (along - 0.5));
    if (d < 0.0) {
        float l = -d, wash = drift(g.noise, float2(a.x, 100.0 + a.y * 0.3)).g - 0.5;
        float run = (1.5 + 5.0 * (c * 0.5 + 0.5) + 3.0 * wash) * (1.0 - 0.7 * lake) * (1.0 - smoothstep(0.08, 0.35, winter)), top = 8.5 + 3.0 * wash;
        float3 x = land;
        /* wet sand; in winter a seam that breaks off and widens again */
        float seam = top * mix(1.0, smoothstep(0.38, 0.62, drift(g.noise, a * 0.9 + 260.0).b), winter);
        if (l < seam + (n3 - 0.5) * 3.0)
            x *= mix(float3(0.60, 0.62, 0.68), float3(0.78, 0.83, 0.90), winter);
        if (l < run) {
            x = x * 0.35 + SEA[7] * 0.65 * bright;
            x = mix(x, mix(FOAM[1], FOAM[0], smoothstep(0.56, 0.62, n3)) * bright, smoothstep(0.52, 0.57, n3));
        }
        float rim = (0.80 - 0.60 * lake) * (1.0 - smoothstep(0.08, 0.35, winter)) * smoothstep(run + 1.4, run + 0.4, l) * smoothstep(-0.6, 0.4, l - run + 1.2 + 1.6 * smoothstep(0.46, 0.54, n3));
        return mix(x, FOAM[0] * bright, rim);
    }
    /* from a wider look at the distance: round crests, and none where two shores are equally far */
    float2 r = float2(16, 0);
    float4 side = float4(g.mask.sample(soft, g.uv(p + r)).r, g.mask.sample(soft, g.uv(p - r)).r,
                         g.mask.sample(soft, g.uv(p + r.yx)).r, g.mask.sample(soft, g.uv(p - r.yx)).r);
    bool crest = length(float2(side.x - side.y, side.z - side.w)) * 510.0 > 6.0;
    d = mix(d, (dot(side, float4(0.25)) - 0.502) * 510.0, 0.8 * smoothstep(9.0, 24.0, d));
    float phase = (d + 32.0 * (n - 0.5) + q * 17.0) / 34.0, f = fract(phase);
    float far = smoothstep(20.0, 150.0, d), depth = 7.2 * (1.0 - smoothstep(2.0, 150.0, d));
    float h = depth * 0.72 + 1.0 + (n2 - 0.5) * 2.4 + (n3 - 0.5) * 1.6 +
              far * 1.6 * (smoothstep(0.55, 0.95, f) - smoothstep(0.95, 1.0, f) - 0.35);
    int i = clamp(int(floor(h + (dither - 0.5) * 0.9 + 0.5)), 0, 7);
    /* the pattern of the dither alone is a chequered cloth from near by */
    float3 x = mix(SEA[i], mix(SEA[clamp(int(floor(h)), 0, 7)], SEA[clamp(int(floor(h)) + 1, 0, 7)], fract(h)), 0.7);
    if (lake < 0.5 && winter < 0.9) {
        float there;
        float3 coral = reef(g, p, d, q, there);
        /* clear and light over it, and the light plays on the ground */
        float play = smoothstep(0.045, 0.0, abs(n3 - 0.5)) * 0.16;
        x = mix(x, mix(x + 0.06, coral * float3(0.84, 1.02, 1.04) + play, 0.86), there);
    }
    float wide = 0.0, line = a.y + floor(n * 20.0);
    for (int k = -2; k <= 2; k++)
        wide += drift(g.noise, float2(a.x - q * 14.0 + float(k), floor(a.y))).r * 0.2;
    if (fmod(line + 5000.0, 5.0) < 1.0 && wide > 0.60)
        x = SEA[min(i + 2, 8)];
    if (fmod(line + 5001.0, 5.0) < 1.0 && wide > 0.63)
        x = SEA[max(i - 1, 0)];
    float torn = drift(g.noise, float2(a.x * 0.8 + q * 6.0, a.y * 2.6 - q * 4.0)).r;
    float rolls = drift(g.noise, a - float2(q * 5.0, 0.0)).b - 0.44 - 0.10 * smoothstep(30.0, 110.0, d);
    if (crest && lake < 0.5 && rolls > 0.0 && d < 118.0 && d > 9.0) {
        /* a crest begins and ends thin, and is torn where it is highest */
        float whole = smoothstep(0.0, 0.10, rolls);
        if (f > 0.90 - 0.055 * whole && f <= 0.90)
            x = mix(x, SEA[max(i - 2, 0)], 0.35 + 0.35 * whole);
        if ((f < 0.34 || f > 0.97) && torn > 0.54 + 0.34 * fract(f + 0.03))
            x = torn > 0.63 + 0.4 * fract(f + 0.03) ? FOAM[1] : FOAM[2] * 0.45 + x * 0.55;
        float thick = (0.018 + 0.105 * whole * whole) * (0.25 + 1.5 * smoothstep(0.34, 0.66, n3)) + 0.03 * whole * (torn - 0.5);
        x = mix(x, mix(FOAM[1], FOAM[0], smoothstep(0.38, 0.46, n3)), (0.45 + 0.37 * whole) * smoothstep(0.40, 0.47, torn + 0.10 * whole) * smoothstep(0.888, 0.905, f) * smoothstep(0.908 + thick, 0.892 + thick, f));
    }
    if (d > 60.0 && drift(g.noise, a + float2(q * 6.0, -q * 2.0)).b > 0.50 && fmod(a.y + 3000.0, 3.0) < 1.5 &&
        drift(g.noise, float2(a.x * 0.8 + q * 14.0, a.y * 2.6 + q * 6.0)).g > 0.735)
        x = FOAM[1];
    x = mix(x, mix(FOAM[1], FOAM[0], smoothstep(0.55, 0.64, n3)),
            smoothstep(10.0 + 4.0 * c, 7.5 + 4.0 * c, d) * smoothstep(-0.02, 0.04, n3 - 0.44 - 0.024 * d) * (0.85 - 0.75 * lake));
    x *= mix(float3(1.0), float3(0.94, 0.96, 0.82), lake);      /* still water is greener */
    if (winter > 0.0) {
        /* ice from the shore outwards */
        float reach = winter * 46.0 + 26.0 * (drift(g.noise, a).b - 0.5) + 6.0 * (drift(g.noise, a).r - 0.5);
        float edge = reach - d;
        if (winter > 0.25 && edge > -26.0) {
            float2 floe = floes(a + 7.0 * (float2(n3, drift(g.noise, a + 50.0).r) - 0.5));
            float old = drift(g.noise, a * 0.7 + 77.0).b;
            float3 ice = float3(0.60, 0.77, 0.88) * (0.80 + 0.30 * drift(g.noise, a + 200.0).g + 0.10 * floe.y);
            /* snow has blown over it from the land */
            ice = mix(ice, float3(0.84, 0.90, 0.98), 0.75 * smoothstep(0.47, 0.60, old + 0.16 * smoothstep(22.0, 0.0, d) + 0.10 * (n3 - 0.5)));
            /* cracks run out, and gape towards the open water */
            float gape = 0.022 + 0.10 * smoothstep(16.0, 0.0, edge);
            if (floe.x < gape && (edge < 14.0 || drift(g.noise, a * 0.8 + 140.0).g > 0.50))
                ice = mix(ice, edge < 9.0 ? x : float3(0.36, 0.56, 0.70), edge < 9.0 ? 1.0 : 0.65);
            else if (floe.x < gape + 0.035 && edge < 16.0)
                ice = float3(0.90, 0.95, 1.0);
            if (edge > 0.0)
                x = ice;
            else if (floe.y < 0.55 + edge * 0.018 && floe.x > 0.13 - edge * 0.008)     /* single floes beyond the edge */
                x = floe.x < 0.19 - edge * 0.008 ? float3(0.88, 0.94, 1.0) : ice * 0.97;
            else if (edge > -3.0 && winter > 0.5)
                x *= 0.86;
        }
    }
    return x * bright;
}

/* running water: rivers and ponds a few cells wide */
static float3 stream(Ground g, float3 land, float2 p, float d, float bright, float winter)
{
    float2 a = p * 0.5;
    float t = g.time;
    /* the cells' bank has a corner in every cell: a wider look at the distance rounds them */
    float around = 0.0, above = 0.0;
    for (int k = 0; k < 8; k++) {
        float2 o = float2(cos(float(k) * 0.785), sin(float(k) * 0.785)) * 15.0;
        float v = g.mask.sample(soft, g.uv(p + o)).r;
        around += v * 0.125;
        above += o.y < -5.0 ? v / 3.0 : 0.0;
    }
    float4 still = cloudy(g.noise, a * 1.3);
    d = mix(d, (around - 0.502) * 510.0, 0.62) + 2.6 + 2.4 * (still.g - 0.5);
    if (d < 0.0) {
        /* wet earth and stones; the game's own water shows where the round bank cuts a corner */
        float3 raw = g.scene.sample(soft, g.uv(p)).rgb;
        float bank = max(smoothstep(-5.5, -1.0, d + 5.0 * (still.r - 0.5)), smoothstep(0.0, 0.06, raw.b - raw.g));
        float stone = cloudy(g.noise, a * 2.3 + 60.0).r;
        float3 earth = float3(0.33, 0.25, 0.15) * (0.65 + 0.8 * still.b);
        if (stone > 0.57)
            earth = float3(0.50, 0.48, 0.43) * (0.45 + 1.0 * smoothstep(0.55, 0.70, stone));
        earth *= 1.0 - 0.35 * smoothstep(-2.0, 0.0, d);
        /* snow hangs over the edge, blue where it falls off to the ice; a stone looks out here and there */
        float3 drift = mix(float3(0.60, 0.72, 0.86), float3(0.86, 0.91, 0.99), smoothstep(-0.4, -3.4, d + 1.6 * (still.b - 0.5)));
        earth = mix(earth, drift, winter * (stone > 0.61 && d > -2.6 ? 0.25 : 1.0));
        return mix(land, earth * bright, steps(bank, 6.0, g.grain));
    }
    /* the current: along the river by the place, across it by the distance to the bank, so that its lines
     * follow every bend */
    float s = a.x + a.y * 0.6, bend = 5.0 * (cloudy(g.noise, a * 0.6 - float2(t * 5.0, 0.0)).b - 0.5);
    float slow = cloudy(g.noise, float2(s * 0.34 - t * 9.0, d * 2.3 + bend + 20.0)).r;
    float quick = cloudy(g.noise, float2(s * 0.55 - t * 17.0, d * 3.4 - bend + 90.0)).g;
    float deep = smoothstep(0.0, 10.0, d + 3.0 * (slow - 0.5));
    float3 c = mix(float3(0.23, 0.50, 0.50), float3(0.05, 0.27, 0.46), steps(deep, 7.0, g.grain));
    /* the bed shows through where it is shallow */
    float bed = cloudy(g.noise, a * 2.0 + 140.0 + 1.5 * (quick - 0.5)).r;
    c = mix(c, float3(0.42, 0.40, 0.29) * (0.55 + 0.9 * bed), 0.60 * smoothstep(4.5, 0.0, d));
    c += float3(0.03, 0.08, 0.09) * steps(smoothstep(0.44, 0.60, slow), 5.0, g.grain);
    c -= float3(0.02, 0.06, 0.07) * smoothstep(0.50, 0.38, quick);
    /* light on the ripples: thin lines along the current, never a whole patch */
    float line = smoothstep(0.022, 0.006, abs(quick - 0.52)) * smoothstep(0.40, 0.56, slow);
    c = mix(c, float3(0.62, 0.87, 0.92), 0.55 * steps(line, 4.0, g.grain) * smoothstep(1.0, 4.0, d));
    /* the far bank's shade, and a thin line of foam that comes and goes at the near one */
    float shade = smoothstep(2.0, -9.0, (above - 0.502) * 510.0);
    c *= 1.0 - 0.42 * shade;
    float foam = cloudy(g.noise, float2(s * 0.8 - t * 7.0, d * 2.0 + 40.0)).b;
    c = mix(c, float3(0.88, 0.97, 0.98), 0.55 * (1.0 - shade) * steps(smoothstep(0.50, 0.60, foam) * smoothstep(2.6, 0.8, d), 4.0, g.grain));
    if (hash(floor(p / 2.0) + floor(t * 4.0) * 7.0) > 0.9975 && d > 2.0)
        c = float3(0.93, 1.0, 1.0);
    if (winter > 0.0) {
        /* ice from the bank inwards, the middle stays open for a while */
        float ice = smoothstep(0.0, 0.12, winter * 1.5 - 0.55 * smoothstep(0.0, 9.0, d) - 0.5 * still.g - 0.05 * hash(p));
        float3 sheet = float3(0.62, 0.78, 0.88) * (0.84 + 0.32 * cloudy(g.noise, a + 50.0).g);
        if (abs(cloudy(g.noise, a * 1.5 + 77.0).g - 0.5) < 0.012)
            sheet *= 0.72;
        c = mix(c, sheet, steps(ice, 4.0, g.grain));
    }
    return saturate(c) * bright;
}

static float3 snowed(float l, float low, float n)
{
    float s = saturate(0.93 + 0.45 * (l - low) + 0.20 * (n - 0.5));
    return saturate(s * float3(0.90, 0.955, 1.03) + (1.0 - s) * float3(0.10, 0.16, 0.26));
}

/* The game's own snow on the mountains is full of blue specks and frays out into grey sticks. How much of it
 * lies here: whole above, then tongues in the hollows, then patches that get smaller and fewer. Each has a firm
 * edge. The sticks give way to the rock from further down. */
static float summit(Ground g, texture2d<float> rocks, thread float3 &c, float2 a, float2 uv, float fade, float bright, float4 n)
{
    float2 px = g.zoom / g.size;
    float4 at = rocks.sample(soft, uv);
    float here = saturate(at.b - at.g);
    if (here < 0.01)
        return 0.0;
    float hollow = 0.0;
    if (here < 0.95) {
        for (int k = 0; k < 6; k++)
            hollow += lum(g.scene.sample(soft, uv + float2(cos(float(k) * 1.047), sin(float(k) * 1.047)) * 11.0 * px).rgb) / 6.0;
        hollow = clamp((hollow - lum(g.scene.sample(soft, uv).rgb)) * fade / max(bright, 0.02), -0.15, 0.15);
    }
    float rough = 0.80 * (cloudy(g.noise, a * float2(1.5, 2.1) + 90.0).b - 0.5) + 0.45 * (cloudy(g.noise, a * float2(3.4, 4.6) + 15.0).a - 0.5) +
                  0.30 * (n.g - 0.5) + 0.12 * (n.r - 0.5) + 0.6 * hollow;
    float cover = here > 0.95 ? 1.0 : steps(smoothstep(0.42, 0.52, here + rough * smoothstep(0.0, 0.12, here)), 4.0, g.grain);
    if (cover < 1.0) {
        float2 x = float2(14, 0) * px, y = float2(0, 14) * px;
        float2 down = float2(rocks.sample(soft, uv - x).b - rocks.sample(soft, uv + x).b, rocks.sample(soft, uv - y).b - rocks.sample(soft, uv + y).b);
        float white = smoothstep(0.30, 0.46, lum(c) / max(bright, 0.02));
        if (dot(down, down) > 1e-5)
            c = mix(c, min(c, g.scene.sample(soft, uv + normalize(down) * 46.0 * px).rgb * fade), white);
        c *= 1.0 - 0.28 * step(0.45, rocks.sample(soft, uv - float2(0, 3) * px).b + rough) * (1.0 - cover);
    }
    return cover;
}

/* Calm snow in its place, with the slopes' shade, some of its grain and low drifts across the wind. white: how much of
 * the land is, too. The summit is then no other snow than the patches below it, which show no slope. */
static float3 summit_snow(Ground g, float here, float2 a, float2 uv, float fade, float bright, float4 n, float white)
{
    float2 px = g.zoom / g.size;
    float near = 0.0, wide = 0.0;
    for (int k = 0; k < 8; k++) {
        float2 d = float2(cos(float(k) * 0.785 + 0.3), sin(float(k) * 0.785 + 0.3));
        near += lum(g.scene.sample(soft, uv + d * 7.0 * px).rgb) * 0.125;
        wide += lum(g.scene.sample(soft, uv + d.yx * 24.0 * px).rgb) * 0.125;
    }
    float to = fade / max(bright, 0.02), lit = mix(0.80, (0.4 * near + 0.6 * wide) * to, smoothstep(0.40, 0.70, here));   /* a patch lies on dark rock */
    float grain = clamp((lum(g.scene.sample(soft, uv).rgb) - near) * to, -0.12, 0.12);
    float2 b = float2(a.x * 0.9 + a.y * 0.5, a.y * 2.3 - a.x * 0.5);
    float ridge = drift(g.noise, b).g, lee = drift(g.noise, b + float2(3.0, 7.0)).g;
    float3 snow = snowed(0.5 + 0.35 * grain + (0.9 - 0.6 * white) * (ridge - lee) + 0.10 * (n.b - 0.5), 0.5, cloudy(g.noise, a + float2(120, 40)).b);
    float3 shade = mix(float3(0.74, 0.81, 0.91), float3(0.93, 0.955, 0.985), white);
    return snow * mix(shade, float3(1.0), smoothstep(0.25, 0.85, lit)) * bright;
}

static float snow_field(texture2d<float> noise, float2 a) { return 0.50 * drift(noise, a * 0.7).b + 0.50 * drift(noise, a).g; }

constant float3 PETAL[5] = {float3(1, 0.92, 0.25), float3(1, 1, 1), float3(0.93, 0.22, 0.18), float3(0.62, 0.45, 1), float3(1, 0.55, 0.78)};
constant float3 HEART[5] = {float3(0.9, 0.55, 0.1), float3(1, 0.8, 0.2), float3(0.25, 0.08, 0.05), float3(1, 0.9, 0.4), float3(1, 0.9, 0.5)};

static bool flowers(Ground g, constant World &w, float2 p, thread float3 &out)
{
    float2 cell = float2(26, 20), at = floor(p / cell);
    for (int r = 1; r >= 0; r--)
        for (int k = -1; k <= 1; k++) {
            float2 id = at + float2(k, r);
            float2 bed = floor(id / 5.0);
            if (hash(bed + 7.5) < 0.62)
                continue;
            float3 dice = hash3(id + 17.5);
            float c = dice.x, c2 = dice.y, c3 = dice.z;
            if (c > 0.42 * w.on.w * (1.0 - 0.6 * w.season.w))
                continue;
            float2 foot = floor((id + float2(c2, c3)) * cell);
            float tall = 8.0 + floor(8.0 * hash(id + 5.5)), s = foot.y - p.y;
            if (s < -1.0 || s > tall + 5.0)
                continue;
            float2 uv = g.uv(foot);
            float4 m = g.mask.sample(soft, uv);
            if (m.g < 0.75 || m.a > 0.2 || m.r > 0.48 || g.more.sample(soft, uv).g > 0.1)
                continue;
            float wind = (1.4 * sin(g.time * 2.3 - foot.x * 0.015) + 3.4 * gust(g.time, foot * 0.5)) * w.wind.x;
            float2 head = float2(foot.x + round(wind), foot.y - tall), d = p - head;
            float lit = pow(m.b, 1.6);              /* as the ground */
            int kind = min(int(hash(bed + 29.5) * 5.0), 4);
            float2 far = abs(d);
            if (max(far.x, far.y) <= 1.0 && far.x + far.y < 2.0) {
                out = HEART[kind] * lit;
                return true;
            }
            /* round petals, each darker where the next one begins; seen a little from the side */
            float round_ = length(d * float2(1.0, 1.15)), petal = cos((kind == 1 ? 8.0 : 5.0) * atan2(d.y, d.x) + 1.6 + 6.0 * c2);
            if (round_ <= 3.6 + 0.8 * petal) {
                out = PETAL[kind] * (d.y > 1.0 ? 0.78 : 1.0) * (petal < -0.35 ? 0.74 : 1.0) * lit;
                return true;
            }
            float u = s / tall;
            if (s >= 0.0 && s < tall && p.x == foot.x + round(wind * u * u)) {
                out = float3(0.16, 0.36, 0.08) * lit;
                return true;
            }
        }
    return false;
}

/* Dug earth in the hand of the game's own pictures: clods with a lit and a dark side, strokes of the shovel, some
 * crumbs and chips. p in half pixels. */
static float3 dug(float3 c, float2 p, float4 n)
{
    float rough = smoothstep(0.48, 0.66, n.b + 0.7 * (n.g - 0.5));
    c *= 0.90 + 0.05 * floor(5.0 * saturate(n.g + 0.6 * (n.r - 0.5)));
    float2 size = float2(14.0, 9.0), at = (p + float2(3.0 * (n.r - 0.5) * 4.0, 0.0)) / size, id = floor(at);
    float near = 9.0;
    float2 off = 0.0, clod = 0.0;
    for (int k = 0; k < 9; k++) {
        float2 cell = id + float2(k % 3 - 1, k / 3 - 1), d = at - cell - 0.5 - 0.38 * (hash3(cell + 13.5).xy - 0.5) * 2.0;
        float far = length(d);
        if (far < near)
            near = far, off = d, clod = cell;
    }
    float3 dice = hash3(clod + 71.5);
    float big = 0.16 + 0.42 * dice.y * dice.y;
    if (dice.x < 0.07 + 0.48 * rough && near < big + 0.12) {
        float side = dot(off, float2(0.55, 0.84)) / big;
        c *= near > big ? (off.y > 0.0 ? 0.66 : 1.0) : side < -0.35 ? 1.20 : side < 0.30 ? 1.03 + 0.08 * (dice.z - 0.5) : 0.80;
    }
    /* strokes along the two ways a house stands */
    float2 q = p + float2(0.0, 57.0);
    float lean = hash(floor(q / float2(64.0, 40.0)) + 3.5) < 0.5 ? 0.5 : -0.5;
    float2 s = float2(q.x, q.y + floor(q.x * lean)), line = floor(s / float2(26.0, 5.0));
    float3 luck = hash3(line + 47.5);
    float along = s.x - line.x * 26.0 - 14.0 * luck.y, row = s.y - line.y * 5.0;
    if (luck.x < 0.20 && along >= 0.0 && along < 6.0 + 8.0 * luck.z)
        c *= row == 2.0 ? 0.74 : row == 3.0 ? 1.12 : 1.0;
    /* a crumb, a chip of wood */
    float2 bit = floor(p / float2(9.0, 7.0)), in = p - bit * float2(9.0, 7.0);
    float3 fall = hash3(bit + 5.5);
    float2 spot = floor(fall.yz * float2(5.0, 5.0));
    if (fall.x < 0.10 && in.y == spot.y && in.x >= spot.x && in.x < spot.x + 2.0)
        c *= 0.62;
    else if (fall.x > 0.975 && in.x >= spot.x && in.x < spot.x + 4.0 && in.y == spot.y + floor((in.x - spot.x) * 0.5))
        c = mix(c, float3(0.86, 0.66, 0.34) * lum(c) * 1.9, 0.8);
    return c;
}

/* A way: trodden earth, darker at its rim, with flat stones where the game has its rocky one. The game
 * lays a picture into each cell, which shows as a patch; this one follows the way's shape. */
static float3 footway(Ground g, float2 a, float2 uv, float way, float stony, float4 n)
{
    /* the slopes' light, from the ground around */
    float low = 0.0;
    for (int k = 0; k < 4; k++)
        low += lum(g.scene.sample(soft, uv + float2(k & 1 ? 26.0 : -26.0, k & 2 ? 18.0 : -18.0) * g.zoom / g.size).rgb) * 0.25;
    float3 c = float3(0.63, 0.47, 0.27) * (0.80 + 0.40 * n.b) * (0.88 + 0.24 * n.r) * mix(1.0, clamp(low / 0.40, 0.6, 1.3), 0.4);
    c = dug(c, a * 2.0, n);
    c *= mix(0.72, 1.0, smoothstep(0.42, 0.80, way));
    float share = 0.05 + 0.80 * smoothstep(0.25, 0.85, stony + (n.b - 0.5) * 0.5) * smoothstep(0.45, 0.70, way);
    float2 size = float2(12.0, 7.5), at = a / size, id = floor(at), off = 0.0, stone = 0.0;
    float near = 9.0, next = 9.0;
    for (int k = 0; k < 9; k++) {
        float2 cell = id + float2(k % 3 - 1, k / 3 - 1), d = at - cell - 0.5 - 0.34 * (hash3(cell + 91.5).xy - 0.5) * 2.0;
        float far = length(d);
        if (far < near)
            next = near, near = far, off = d, stone = cell;
        else
            next = min(next, far);
    }
    float3 dice = hash3(stone + 33.5);
    if (dice.x < share) {
        float inside = min(0.40 + 0.22 * dice.y - near, (next - near) * 0.6 - 0.06);
        if (inside > 0.0) {
            c = mix(float3(0.60, 0.56, 0.50), float3(0.70, 0.60, 0.45), dice.z) * (0.82 + 0.30 * n.r);
            c *= 1.0 - 0.55 * dot(off, float2(0.5, 0.8)) - 0.20 * step(inside, 0.07);
        } else if (inside > -0.13)
            c *= off.y > 0.0 ? 0.62 : 0.80;
    }
    return c;
}

/* round a player's start the meadow takes the colours of the people; world_places.h reckons the same border (home_far) */
static float3 homeland(float3 c, float2 a, float2 p, float grass, float bright, constant World &w, texture2d<float> noise, float4 n)
{
    const float3 tone[5] = {float3(1.20, 1.04, 0.70), float3(0.62, 0.84, 0.82), float3(0.72, 1.18, 0.56), float3(0.56, 0.54, 0.64), float3(1.34, 1.20, 1.00)};
    const float3 bloom[5] = {float3(0.80, 0.16, 0.08), float3(0.60, 0.30, 0.56), float3(0.90, 0.36, 0.66), float3(0.0), float3(0.92, 0.82, 0.50)};
    float most = 0.0;
    int people = 0;
    for (int i = 0; i < int(w.dawn.z); i++) {
        float2 d = (a - w.homes[i].xy) / 24.0;
        float turn = w.homes[i].w, far = length(d * float2(1.0, 1.27)) + 3.5 * sin(d.x * 0.21 + turn) + 3.0 * sin(d.y * 0.27 + d.x * 0.10 + turn * 1.3);
        float k = smoothstep(52.0, 20.0, far + 9.0 * (n.g - 0.5) + 5.0 * (n.r - 0.5));
        if (k > most)
            most = k, people = int(w.homes[i].z);
    }
    float k = most * grass;
    if (k <= 0.004)
        return c;
    float l = lum(c);
    float4 wide = cloudy(noise, a * 0.55 + 210.0);
    float patches = smoothstep(0.48, 0.64, wide.g);
    float3 to = c * tone[people];
    if (people == 1)                            /* damp moss */
        to = mix(to, l * float3(0.72, 1.06, 0.50), 0.5 * patches);
    else if (people == 3) {                     /* ash, and cracks that glow */
        to = mix(to, (l * 0.62 + 0.03 * bright) * float3(1.02, 0.94, 1.08), 0.75);
        float crack = smoothstep(0.016, 0.004, abs(cloudy(noise, a * 0.8 + 90.0).b - 0.5)) * smoothstep(0.50, 0.62, wide.r);
        to = mix(to, bright * float3(0.78, 0.25, 0.06) * (0.85 + 0.15 * sin(w.view.x * 1.3 + a.x * 0.05)), 0.75 * crack);
    } else if (people == 4)                     /* dry, sand shows through */
        to = mix(to, l * float3(1.42, 1.20, 0.80), 0.55 * patches);
    /* small flowers in drifts, two dots wide */
    float2 cell = floor(p / 5.0);
    float pick = fract(sin(dot(cell, float2(12.9898, 78.233))) * 43758.5453);
    float2 at = floor(float2(fract(pick * 91.7), fract(pick * 47.3)) * 3.0), in = p - cell * 5.0 - at;
    if (people != 3 && pick > 0.93 && all(in >= 0.0) && all(in < 2.0) && wide.b > 0.53 && w.season.y < 0.6)
        to = mix(to, bloom[people] * bright * (in.y < 1.0 ? 1.0 : 0.72), 0.8 * smoothstep(0.53, 0.58, wide.b));
    return mix(c, to, k);
}

fragment Out world_ground(In in [[stage_in]], constant World &w [[buffer(0)]],
                          texture2d<float> scene [[texture(0)]], sampler sa [[sampler(0)]],
                          texture2d<float> mask [[texture(1)]], sampler sb [[sampler(1)]],
                          texture2d<float> more [[texture(2)]], sampler sc [[sampler(2)]],
                          texture2d<float> noise [[texture(3)]], sampler sd_ [[sampler(3)]],
                          texture2d<float> rocks [[texture(4)]], sampler se [[sampler(4)]])
{
    Ground g = {scene, mask, more, noise, w.view.x, w.view.y, w.place.xy, w.place.zw, 0.0};
    float2 frag = in.uv * g.size, p = floor((frag - g.origin) / g.zoom * 2.0), a = p * 0.5, uv = g.uv(p);
    g.grain = grain_of(frag, p, g.origin, g.zoom);
    float3 raw = scene.read(uint2(frag)).rgb, c = raw;
    float4 m = mask.sample(soft, uv), e = more.sample(soft, uv);
    float bright = m.b, sd = (m.r - 0.502) * 510.0, winter = w.season.z, spring = w.season.x, autumn = w.season.y;
    /* the game's fog jumps every three seconds: its ground follows ours, which glides */
    float fade = pow(clamp(bright / max(e.b, 0.015), 0.0, 2.5), 1.6);
    /* fine yellow specks in the meadow: half of it from a softer look */
    c = mix(c, 0.5 * (scene.sample(soft, in.uv + float2(0.9, 0.5) * g.zoom / g.size).rgb + scene.sample(soft, in.uv - float2(0.9, 0.5) * g.zoom / g.size).rgb), 0.55 * m.g);
    c *= fade;
    if (bright < 0.015)
        return {float4(saturate(c), 1.0)};
    /* explored but out of sight: the game dims its ground more than in proportion */
    bright = pow(bright, 1.6);
    float l = lum(c);
    float4 n = cloudy(noise, a);
    float grass = m.g;
    /* the seasons' colours */
    c = mix(c, l * float3(1.20, 1.02, 0.62), 0.50 * autumn * grass);
    /* the game's meadow glares in the sun: its brightest yellow comes down, the shade stays */
    c = mix(c, mix(float3(lum(c)), c, 0.80) * (1.0 - 0.24 * smoothstep(0.26, 0.60, l)), grass * (1.0 - winter));
    c *= 1.0 + grass * (1.0 - winter) * (1.0 - 0.7 * autumn) * float3(-0.10, 0.03, 0.06);
    c *= 1.0 + spring * grass * float3(-0.04, 0.08, 0.02);
    if (w.dawn.z > 0.5 && grass > 0.02)
        c = homeland(c, a, p, grass * (1.0 - winter), bright, w, noise, n);
    /* high summer: the meadow turns to straw in wide patches, greener in between and at the water */
    float straw = w.season.w * grass * smoothstep(0.30, 0.62, 0.65 * cloudy(noise, a * 0.30 + 70.0).r + 0.35 * n.g) * (1.0 - 0.7 * smoothstep(-90.0, -20.0, sd) * w.on.y);
    c = mix(c, lum(c) * float3(1.44, 1.18, 0.60), (0.22 * w.season.w * grass + 0.45 * straw));
    if (w.on.y > 0.5 && sd > -180.0 && grass < 0.95 && winter < 1.0) {
        /* sand glows orange: a paler beach at the sea, damp earth with a green bloom around a lake */
        float4 k = rocks.sample(soft, uv);
        float sand = smoothstep(0.02, 0.10, c.r - c.g) * smoothstep(0.20, 0.35, (c.r - c.b) / max(c.r, 0.02)) * (1.0 - grass) * (1.0 - max(k.r, k.g)) * smoothstep(-180.0, -140.0, sd);
        c = mix(c, lum(c) * mix(float3(1.18, 1.02, 0.70), float3(0.94, 0.86, 0.60), k.a), mix(0.55, 0.75, k.a) * sand * (1.0 - winter));
    }
    if (w.on.y > 0.5 && sd > -125.0 && sd < -4.0 && winter < 1.0 && grass > 0.0) {
        /* the wind carries the beach into the meadow here and there: tongues of sand with ripples */
        float4 k = rocks.sample(soft, uv);
        float reach = 20.0 + 50.0 * smoothstep(0.40, 0.66, cloudy(noise, a * 0.45 + 150.0).b) + 14.0 * (n.g - 0.5) + 5.0 * (n.r - 0.5);
        float dune = steps(smoothstep(12.0, -14.0, -sd - reach + 34.0 * (n.r - 0.5) + 20.0 * (n.g - 0.5)), 8.0, g.grain) * (1.0 - k.a) * (1.0 - smoothstep(0.02, 0.3, e.a)) * (1.0 - max(k.r, k.g)) * grass * (1.0 - winter);
        float ripple = sin((a.y * 1.9 + a.x * 0.5 + 7.0 * n.b) * 1.15);
        float3 sand = float3(0.74, 0.59, 0.30) * (0.90 + 0.30 * (n.r - 0.5) + 0.03 * ripple) * (0.76 + 0.40 * smoothstep(0.08, 0.40, l)) * mix(0.62, 1.0, smoothstep(0.25, 0.8, bright));
        c = mix(c, sand * bright, 0.92 * dune);
        grass *= 1.0 - dune;
        l = lum(c);
    }
    /* trodden paths, and the darker ground where was a fight */
    if (w.on.z > 0.5) {
        float2 kind = rocks.sample(soft, uv).gb;
        kind.y = min(kind.x, kind.y);           /* without a way it is snow */
        /* a place for a house has a rim. Where feet wore the grass off, or the game trod a few cells of a way, it thins
         * out softly: else each soldier stands on an island */
        float wide = 0.0;
        if (kind.x > 0.01)
            for (int k = 0; k < 8; k++) {
                float turn = float(k) * 0.785;
                wide += rocks.sample(soft, uv + float2(cos(turn) * 40.0, sin(turn) * 24.0) * g.zoom / g.size).g * 0.125;
            }
        wide = smoothstep(0.28, 0.45, wide);
        float bare = steps(smoothstep(0.25, 1.0, max(m.a, kind.x * (1.0 - wide)) + (n.g - 0.5) * 0.40 + (n.r - 0.5) * 0.25), 8.0, g.grain) * 0.66;
        if (bare > 0.0 && sd < -3.0)
            c = mix(c, footway(g, a, uv, 0.8, kind.y, n) * bright, bare);
        float way = kind.x * wide + (n.g - 0.5) * 0.55 + (n.r - 0.5) * 0.12;
        float q = steps(smoothstep(0.34, 0.50, way), 4.0, g.grain);
        if (q > 0.0 && sd < -3.0) {
            float3 meadow = c;
            c = mix(c, footway(g, a, uv, way, kind.y, n) * bright, q);
            if (way < 0.80 && winter < 0.5) {
                /* blades of the meadow below stand up over the rim, and the one above throws a little shade */
                float2 col = float2(floor(p.x / 2.0), 7.5);
                float tall = 3.0 + 9.0 * hash(col) * hash(col + 31.0), rim = 0.0;
                float2 root = g.uv(p + float2(round((hash(col + 3.0) - 0.5) * 3.0), tall));
                float4 k = cloudy(noise, a + float2(0.0, tall * 0.5));
                rim = rocks.sample(soft, root).g + (k.g - 0.5) * 0.55 + (k.r - 0.5) * 0.12;
                float2 over = g.uv(p - float2(0.0, 4.0));
                float4 o = cloudy(noise, a - float2(0.0, 2.0));
                float brim = rocks.sample(soft, over).g + (o.g - 0.5) * 0.55 + (o.r - 0.5) * 0.12;
                if (rim < 0.40 && mask.sample(soft, root).g > 0.5)
                    c = mix(scene.sample(soft, root).rgb * fade, meadow, 0.3) * (hash(col + 11.0) < 0.5 ? 0.78 : 1.10) * float3(0.92, 1.04, 0.85);
                else if (brim < 0.42)
                    c *= 0.74;
            }
        }
        l = lum(c);
        q = steps(smoothstep(0.15, 0.6, e.g + (n.r - 0.5) * 0.45 * step(0.01, e.g)), 5.0, g.grain) * 0.93;
        if (q > 0.0 && sd < -3.0) {
            c = mix(c, c * float3(0.66, 0.60, 0.54), q);
        }
    }
    float top = summit(g, rocks, c, a, uv, fade, bright, n);
    l = lum(c);
    if (winter > 0.0 && e.r > 0.0) {
        float low = 0.0;
        for (int k = 0; k < 4; k++)
            low += lum(scene.sample(soft, uv + float2(k < 2 ? 9.0 : 0.0, k < 2 ? 0.0 : 9.0) * (k & 1 ? 1.0 : -1.0) * g.zoom / g.size).rgb) * 0.25 * fade;
        /* Small firm covers that grow together, no single flakes between them. Each has a clear edge, a lip
         * and a little shade below it: snow that fades out softly looks like smoke. */
        float from = 0.90 - pow(winter, 0.8);
        float2 blade = float2(floor(p.x / 2.0), 3.5);
        float tall = 7.0 * hash(blade) * hash(blade + 31.0) * grass;
        float deep = min(snow_field(noise, a), snow_field(noise, a + float2(0.0, tall))) + 0.030 * (n.r - 0.5) - from, below = snow_field(noise, a + float2(0.6, 1.6)) - from, above = snow_field(noise, a - float2(0.6, 1.6)) - from;
        float lip = deep > 0.0 && below <= 0.0 ? 1.0 : 0.0;
        float cover = deep > 0.0 ? saturate(e.r * 1.6) : 0.0;
        if (deep <= 0.0 && above > 0.0)
            c *= 1.0 - 0.30 * saturate(e.r * 1.6);
        /* on the mountains it lies in patches only, and the bare rock is dark: they are easy to find.
         * The foot of a mountain has a corner in every cell: a wide and a narrow bend hide them. */
        float2 bend = 90.0 * (drift(noise, a * 0.9 + 33.0).bg - 0.5) + 34.0 * (drift(noise, a + 71.0).gr - 0.5);
        float rock = steps(smoothstep(0.30, 0.62, rocks.sample(soft, g.uv(p + bend)).r + 0.30 * (n.r - 0.5)), 4.0, g.grain);
        if (rock > 0.0) {
            c = mix(c, l * mix(float3(0.80, 0.72, 0.66), float3(0.72, 0.76, 0.84), cloudy(noise, a * 0.5 + 200.0).r) * (0.78 + 0.5 * saturate(l - low + 0.5)), 0.85 * rock * winter);
            /* more of it below the summit, less towards the foot */
            float high = 0.0;
            for (int k = 0; k < 8; k++) {
                float2 d = float2(cos(float(k) * 0.785), sin(float(k) * 0.785)) * (k & 1 ? 110.0 : 55.0) * g.zoom / g.size;
                float4 there = rocks.sample(soft, uv + d);
                high += 0.125 * (saturate(there.b - there.g) + 0.5 * there.r);
            }
            float patch_ = cloudy(noise, a * float2(2.6, 4.2) + 31.0).a + 0.10 * (n.g - 0.5) + 0.35 * (l - low) + 0.30 * (high - 0.52);
            cover *= mix(1.0, steps(smoothstep(0.52, 0.62, patch_), 4.0, g.grain), rock);
        }
        /* trodden snow */
        cover *= 1.0 - 0.65 * smoothstep(0.35, 0.8, m.a + (n.g - 0.5) * 0.5) * w.on.z;
        /* its rim is thin and wet: the ground shows through in a narrow seam that is never as wide twice */
        float seam = winter < 0.98 ? smoothstep(0.034 * (0.35 + 1.3 * n.b), 0.0, deep) * step(0.0, deep) : 0.0;
        float3 white = snowed(l, low, cloudy(noise, a + float2(120, 40)).b) * bright * (1.0 - lip * float3(0.20, 0.13, 0.05));
        /* thawing ground is soaked and has no summer green */
        c = mix(c, mix(lum(c) * float3(1.05, 0.98, 0.78), c, 0.55) * 0.86, grass * smoothstep(0.0, 0.3, winter) * saturate(e.r * 1.6));
        c = mix(c, mix(white, mix(c, white, 0.45) * float3(0.92, 0.96, 1.0), seam), cover);
    }
    if (top > 0.0) {
        float4 at = rocks.sample(soft, uv);
        c = mix(c, summit_snow(g, saturate(at.b - at.g), a, uv, fade, bright, n, saturate(winter * 4.0)), top);
    }
    if (w.on.y > 0.5 && sd > -26.0) {
        /* at a mouth the river runs out into the sea */
        float river = smoothstep(0.08, 0.92, e.a + 0.35 * (n.g - 0.5) * step(0.01, e.a) * step(e.a, 0.99));
        float3 land = c;
        if (river < 1.0) {
            float2 side = 0.0;
            float d = round_shore(g, p, sd, side), lake = rocks.sample(soft, uv).a;
            if (d < 0.0) {
                /* the game's own water where the round coast leaves it: beach from further inland */
                /* blue, or the cyan of its shallows; in a notch no side is further inland, but the snow lies there too */
                float wet = max(smoothstep(0.0, 0.25, (raw.b - raw.g) / max(l, 0.02)), smoothstep(0.15, 0.50, (raw.b - raw.r) / max(l, 0.02))) * max(step(0.01, dot(side, side)), smoothstep(0.0, 0.6, winter));
                float3 beach = scene.sample(soft, g.uv(p - normalize(side + 1e-5) * (2.0 * max(sd, 0.0) + 16.0))).rgb * fade;
                beach = mix(beach, float3(0.80, 0.86, 0.94) * bright, smoothstep(0.0, 0.6, winter));
                c = mix(c, beach, wet);
            }
            if (d > -14.0)
            {
                c = sea(g, c, p, d, bright, winter, lake);
                /* tiny life lights up where the water is stirred: foam and crests, not the still sea */
                if (w.dawn.y > 0.0 && lake < 0.5 && d > -8.0 && c.b > c.r) {
                    float stirred = smoothstep(0.52, 0.80, lum(c) / max(bright, 0.1)) * smoothstep(95.0, 20.0, d) * (0.12 + 0.62 * smoothstep(0.36, 0.66, drift(noise, a * 0.6 - float2(g.time * 3.0, 0.0)).g));
                    float spark = step(0.986, hash(floor(p * 0.5) + floor(g.time * 3.0))) * smoothstep(60.0, 4.0, d);
                    float veil = 0.14 * smoothstep(30.0, 0.0, d);
                    c = mix(c, float3(0.08, 1.0, 0.86), w.dawn.y * saturate(max(0.82 * stirred, spark) + veil));
                }
            }
        }
        if (river > 0.0 && sd > -14.0)
            c = mix(c, stream(g, land, p, sd, bright, winter), steps(river, 8.0, g.grain));
    }
    if (w.on.x > 0.5 && w.on.w > 0.0 && g.zoom > 0.7 && max(m.g, mask.sample(soft, g.uv(p + float2(0, 14))).g) > 0.1) {
        float3 b;
        /* pale in the fog: as bright as they are they would shine there */
        if (flowers(g, w, p, b))
            c = mix(c, b, mix(0.28, 1.0, smoothstep(0.75, 0.97, m.b)));
    }
    return {float4(saturate(c), 1.0)};
}

/* ---- light and weather ---- */

/* What stands behind water shows in it upside down: up the picture to the first thing or to the bank, and
 * as far again. Gives how strongly, and what glows there. p in half pixels, reach in steps of eight. */
static float4 mirrored(texture2d<float> frame, texture2d<float> glow, texture2d<float> mask, texture2d<float> noise,
                       constant World &w, float2 p, int reach, bool water, thread float3 &shine)
{
    float zoom = w.view.y, q = floor(w.view.x * 10.0) / 10.0, up = 0.0, low = 0.0;
    float2 size = w.place.zw;
    shine = 0.0;
#define ON(at) ((((at) + 0.5) * 0.5 * zoom + w.place.xy) / size)
#define STANDS(at) (glow.sample(soft, ON(at)).a > 0.5 || (water && mask.sample(soft, ON(at)).r < 0.5))
    for (int k = 1; k <= reach && up == 0.0; k++) {
        float2 at = p - float2(0.0, 8.0 * float(k));
        if (STANDS(at))
            up = 8.0 * float(k);
        else
            low = 8.0 * float(k);
    }
    if (up == 0.0)
        return 0.0;
    for (int k = 0; k < 3; k++) {
        float half_way = floor((up + low) * 0.5);
        if (STANDS(p - float2(0.0, half_way)))
            up = half_way;
        else
            low = half_way;
    }
#undef STANDS
    /* the swell shifts whole rows, more the farther away the thing is */
    float shift = cloudy(noise, float2(p.x * 0.10 + q * 7.0, p.y * 1.5 - q * 9.0)).b - 0.5;
    float2 at = p - float2(round(shift * (water ? 5.0 + 0.30 * up : 3.0)), 2.0 * up);
    float2 uv = ON(at);
#undef ON
    if (any(uv < 0.0) || any(uv > 1.0))
        return 0.0;
    float4 g = glow.read(uint2(uv * size));
    shine = g.rgb;
    float broken = smoothstep(0.36, 0.52, cloudy(noise, float2(p.x * 0.35 - q * 5.0, p.y * 1.7)).g);
    return float4(frame.read(uint2(uv * size)).rgb, (g.a > 0.5 ? 1.0 : 0.08) * (0.55 + 0.45 * broken) * saturate(1.25 - up / (8.0 * float(reach))));
}

/* a puddle in some cells of the ground: above 0 inside it, 1 in the middle */
static float puddle_at(float2 a, float wet)
{
    float2 cell = float2(78, 54), id = floor(a / cell);
    float3 dice = hash3(id + 61.5);
    /* they gather in hollows: many in one place, none in the next */
    if (dice.x > 0.85 * smoothstep(0.45, 0.72, vnoise(id / 3.5 + 17.0)))
        return -1.0;
    float big = 0.55 + 0.9 * hash(id + 8.5);
    float2 r = float2(17.0, 7.5) * big * (0.35 + 0.65 * wet), d = (a - (id + 0.34 + 0.32 * dice.yz) * cell) / r;
    return smoothstep(0.0, 0.2, wet) * 1.0 - length(d) - 1.25 * (vnoise(a / float2(13.0, 7.0) + id * 3.0) - 0.5) - 0.50 * (vnoise(a / float2(4.5, 2.6) + id * 7.0) - 0.5);
}

/* rings where drops land: cells of 22 x 16 pixels, one drop at a time in each */
static float ring(float2 a, float t, float seed, float wide)
{
    float2 cell = float2(22, 16), id = floor(a / cell) + seed;
    float ph = t / 0.62 + hash(id + 41.0), age = fract(ph);
    float2 centre = (id - seed + 0.25 + 0.5 * float2(hash(id + floor(ph)), hash(id - floor(ph)))) * cell;
    float r = length((a - centre) * float2(1, 2)), s = 1.0 + floor(age * wide);
    return abs(r - s) < 0.6 ? 1.0 - age : 0.0;
}

fragment Out world_light(In in [[stage_in]], constant World &w [[buffer(0)]],
                         texture2d<float> frame [[texture(0)]], sampler sa [[sampler(0)]],
                         texture2d<float> glow [[texture(1)]], sampler sb [[sampler(1)]],
                         texture2d<float> lights [[texture(2)]], sampler sc [[sampler(2)]],
                         texture2d<float> mask [[texture(3)]], sampler sd_ [[sampler(3)]],
                         texture2d<float> noise [[texture(4)]], sampler se [[sampler(4)]])
{
    float t = w.view.x, zoom = w.view.y, night = w.view.z, dusk = w.view.w;
    float2 size = w.place.zw, frag = in.uv * size, p = half_pixel(frag, w), a = p * 0.5, grain = grain_of(frag, p, w.place.xy, zoom);
    float2 mid = ((p + 0.5) * 0.5 * zoom + w.place.xy) / size;
    float3 c = frame.read(uint2(frag)).rgb;
    float4 g = glow.read(uint2(frag)), m = mask.sample(soft, mid);
    float seen = smoothstep(0.12, 0.6, m.b), figure = g.a, winter = w.season.z;
    /* the turquoise that world_ground gave the stirred water shines by itself */
    float alive = w.dawn.y > 0.0 && m.r > 0.47 ? smoothstep(0.38, 0.85, c.g - c.r) * (1.0 - figure) * w.dawn.y * seen : 0.0;
    if (w.ambient.w > 0.0) {
        /* shade at the foot of things, stronger colours */
        float shade = 0.0;
        const float2 near[5] = {float2(-4, -3), float2(-7, -3), float2(-2, -5), float2(-6, -6), float2(-3, 0)};
        for (int i = 0; i < 5; i++)
            shade += glow.sample(soft, in.uv + near[i] * zoom / size).a * 0.2;
        c *= 1.0 - 0.34 * shade * (1.0 - figure) * w.ambient.w;
        float l = lum(c);
        float3 r = saturate(l + (c - l) * mix(0.98, 1.02, figure));
        r = r * 0.90 + 0.10 * r * r * (3.0 - 2.0 * r);
        c = mix(c, saturate(r * 1.03), w.ambient.w);
    }
    float day = 1.0 - night;
    float rain = w.weather.x, sd = (m.r - 0.502) * 510.0;
    float3 shine = 0.0;
    if (w.more.y > 0.0 && figure < 0.5 && sd > 1.0 && seen > 0.0 && (sd < 110.0 || w.more.z > 0.5)) {
        float4 x = mirrored(frame, glow, mask, noise, w, p, zoom < 0.9 ? 6 : 12, true, shine);
        /* foam stays white, ice shows nothing */
        float k = x.a * 0.52 * w.more.y * smoothstep(0.80, 0.50, lum(c)) * (1.0 - 0.9 * winter) * smoothstep(4.0, 14.0, sd);
        c = mix(c, x.rgb * float3(0.72, 0.84, 0.92), steps(k, 12.0, grain));
        shine *= 0.55 * x.a * w.more.y * (1.0 - 0.8 * winter);
    }
    if (w.weather.w > 0.0) {
        /* soft at the edge and bluish, or it looks like a stain on snow */
        float4 n = drift(noise, (a - float2(t * 26.0, t * 9.0)) * 0.45);
        float cloud = smoothstep(0.42, 0.72, n.a + 0.10 * (n.b - 0.5));
        c *= 1.0 - w.weather.w * day * seen * steps(cloud, 24.0, grain) * mix(float3(1.0), float3(1.0, 0.86, 0.62), 0.4 + 0.6 * winter);
    }
    /* less colour in rain and at night */
    c = mix(c, float3(lum(c)), 0.42 * rain * day + 0.35 * night);
    float puddle = 0.0;
    if (w.wind.w > 0.0 && figure < 0.5 && m.r < 0.47) {
        /* they fill from the middle and dry up the same way; none on bare rock. Snow soaks most of the rain up:
         * smaller puddles there, in grey slush, and wet patches without an edge. */
        bool holds = max(m.g, m.a) > 0.4;
        float cold = smoothstep(0.0, 0.3, winter), deep = holds ? puddle_at(a, w.wind.w * (1.0 - 0.45 * cold)) : -1.0;
        float white = cold * smoothstep(0.42, 0.66, min(c.r, min(c.g, c.b)));
        /* the shore has a corner in every cell: the slush thins out before it */
        white *= smoothstep(-20.0, -62.0, sd + 46.0 * (drift(noise, a * 0.9 + 15.0).b - 0.5) + 16.0 * (drift(noise, a * 1.7).r - 0.5));
        if (white > 0.0) {
            float4 n = drift(noise, a * 0.8);
            float soaked = 0.62 * smoothstep(0.42, 0.62, n.b + 0.25 * (n.g - 0.5)), slush = smoothstep(-0.50, -0.05, deep + 0.30 * (n.g - 0.5));
            c = mix(c, lum(c) * float3(0.58, 0.60, 0.63), steps(max(soaked, slush) * smoothstep(0.0, 0.35, w.wind.w) * white, 10.0, grain));
        }
        if (deep > -0.22) {
            c *= 1.0 - 0.30 * smoothstep(-0.22, 0.0, deep) * (1.0 - white);
            /* slush at its rim, and under snow clouds it has no blue of its own */
            puddle = steps(smoothstep(0.0, 0.10, deep), 3.0, grain);
            float3 sky = mix(mix(float3(0.42, 0.57, 0.71), float3(0.38, 0.46, 0.53), max(rain, 0.85 * cold)), float3(0.22, 0.24, 0.25), 0.55 * smoothstep(0.35, 0.0, deep)) * (0.72 + 0.40 * smoothstep(0.05, 0.7, deep) + 0.16 * (vnoise(a / float2(7.0, 2.2)) - 0.5)) * m.b;
            c = mix(c, sky, puddle * 0.78);
            if (w.more.y > 0.0 && puddle > 0.0) {
                float4 x = mirrored(frame, glow, mask, noise, w, p, 7, false, shine);
                c = mix(c, x.rgb * 0.85, puddle * x.a * 0.55);
                shine *= 0.5 * puddle * x.a;
            }
        }
    }
    float4 lit_by = lights.sample(soft, mid);
    float3 light = w.ambient.rgb + lit_by.rgb * 2.4;
    c *= 1.0 - w.more.w * steps(lit_by.a, 3.0, grain) * (1.0 - figure) * float3(1.0, 0.94, 0.80);
    /* in few steps by its brightness alone: steps of each colour would leave coloured rings on snow */
    float bri = max(light.r, max(light.g, light.b)), grades = 56.0;
    /* many torches side by side do not burn the picture out */
    float held = bri > 0.9 ? 0.9 + 0.5 * (1.0 - exp((0.9 - bri) / 0.9)) : bri;
    light *= floor(held / 1.4 * grades + bayer(grain)) / grades * 1.4 / max(bri, 1e-3);
    /* snow is so bright that a torch would turn it plain white: there it glows warmer and less strong */
    float amb = max(w.ambient.r, max(w.ambient.g, w.ambient.b)), lamp = winter * smoothstep(0.0, 1.1, (bri - amb) / max(amb, 0.1));
    light *= mix(float3(1.0), float3(0.82, 0.67, 0.48), lamp * smoothstep(0.15, 0.6, lum(c)));
    c *= mix(w.ambient.rgb, light, saturate(night * 1.5 + dusk));
    c = max(c, max(g.rgb, shine));
    c = max(c, alive * float3(0.10, 0.74, 0.70));
    c *= 1.0 + (0.8 - 0.5 * winter) * w.wind.z;     /* snow is bright enough already */
    /* from far out the clouds themselves, each up and left of its shadow; thin enough to play below */
    float high = smoothstep(0.82, 0.62, zoom) * step(0.001, w.weather.w);
    if (high > 0.0) {
        float2 q = (a + float2(60.0, 95.0) - float2(t * 26.0, t * 9.0)) * 0.45;
        float4 n = drift(noise, q), lit = drift(noise, q - float2(11.0, 15.0));
        float thick = n.a + 0.30 * (n.b - 0.5) + 0.10 * (n.g - 0.5), side = lit.a + 0.30 * (lit.b - 0.5) + 0.10 * (lit.g - 0.5);
        /* over land out of sight they thin out and darken: cut off at the black they would be a gray slab */
        float open = smoothstep(0.30, 1.0, m.b);
        float3 white = mix(float3(0.80, 0.85, 0.92), float3(1.0), saturate(0.80 + 4.0 * (thick - side))) * (0.35 + 0.65 * open);
        c = mix(c, white * w.ambient.rgb * (1.0 - 0.25 * rain), 0.38 * high * smoothstep(0.53, 0.67, thick - 0.12 * (1.0 - open)) * smoothstep(0.0, 0.35, open));
    }
    /* mist lies low and drifts */
    if (w.weather.z > 0.0) {
        float n = 0.6 * cloudy(noise, (a - float2(t * 14.0, t * 3.0)) * 0.8).a + 0.4 * cloudy(noise, a + float2(t * 9.0, -t * 2.0)).b;
        float d = (0.22 + 1.0 * smoothstep(0.38, 0.66, n)) * w.weather.z * (1.0 - 0.35 * figure);
        d = floor(saturate(d) * 9.0 + bayer(grain) * 0.95) / 9.0;
        float3 fog = float3(0.88, 0.88, 0.88) * (0.35 + 0.65 * day) + float3(0.08, 0.03, -0.02) * dusk;
        c = mix(c, fog, saturate(d) * 0.86 * seen);
    }
    /* banks of it stand on rivers and shores in the morning and draw out over the meadows */
    if (w.dawn.x > 0.0 && sd > -150.0) {
        float n = 0.55 * cloudy(noise, float2(a.x * 0.55 - t * 7.0, a.y * 1.1 - t * 1.2)).a + 0.30 * cloudy(noise, a + float2(t * 5.0, t)).b + 0.15 * cloudy(noise, a * 1.7 - float2(t * 9.0, 0.0)).g;
        float d = smoothstep(-150.0, -10.0, sd) * (1.0 - 0.6 * smoothstep(60.0, 200.0, sd)) * (0.30 + 0.70 * smoothstep(0.34, 0.56, n)) * w.dawn.x * (1.0 - 0.45 * figure);
        d = floor(saturate(d) * 10.0 + bayer(grain) * 0.95) / 10.0;
        float3 fog = mix(float3(0.86, 0.90, 0.94), float3(1.0, 0.88, 0.76), 0.6 * dusk) * (0.35 + 0.65 * day);
        c = mix(c, fog, saturate(d) * 0.80 * seen);
    }
    if (rain > 0.0) {
        float drops = 0.0;
        for (int k = 0; k < 3; k++) {
            float speed = 640.0 + 130.0 * float(k), tall = 190.0;
            float2 q = float2(a.x + a.y * 0.2, a.y - t * speed) + float(k) * float2(37, 71);
            float2 id = floor(q / float2(11, tall));
            float h = hash(id + float(k) * 19.0);
            float2 in_cell = q - id * float2(11, tall);
            float len = 9.0 + 8.0 * hash(id + 5.0), y0 = h * (tall - 20.0);
            if (floor(in_cell.x) == floor(hash(id + 3.0) * 11.0) && in_cell.y > y0 && in_cell.y < y0 + len)
                drops = max(drops, 0.25 + 0.35 * hash(id + 9.0));
        }
        c += drops * rain * float3(0.75, 0.88, 1.0) * 0.62 * (0.4 + 0.6 * day) * seen;
        if (figure < 0.5) {
            /* small splashes on the ground, wide rings on water */
            float flat_ = sd > 0.0 ? 1.0 - winter : puddle, k = ring(a, t, 0.0, 3.0 + 4.0 * step(0.3, flat_)) * (0.20 + 0.34 * flat_);
            if (flat_ > 0.3)
                k = max(k, 0.45 * flat_ * ring(a + float2(9, 7), t + 0.3, 7.0, 7.0));
            c += k * rain * seen * m.b * (1.0 - 0.7 * night);
        }
    }
    if (w.more.x > 0.0 && zoom < 1.25) {
        /* a rainbow after the rain, only from far out: close by a piece of it looks like a fault */
        float2 q = (frag - float2(0.60 * size.x, 1.08 * size.y)) / size.y;
        float band = (length(q) - 0.84) / 0.085;
        if (band > 0.0 && band < 1.0) {
            float3 hue = 0.25 + 0.75 * saturate(1.5 - abs(4.0 * band - float3(3.2, 2.1, 0.8)));
            float k = 0.30 * w.more.x * smoothstep(1.25, 0.85, zoom) * smoothstep(0.0, 0.18, band) * smoothstep(1.0, 0.82, band) * smoothstep(0.0, 0.45, -q.y);
            c = 1.0 - (1.0 - c) * (1.0 - hue * steps(k, 40.0, grain) * seen);
        }
    }
    if (w.weather.y > 0.0) {
        float flake = 0.0;
        for (int k = 0; k < 4; k++) {
            float s = 1.0 + float(k / 2), v = 18.0 + 13.0 * float(k), cell = 34.0 + 9.0 * float(k);
            float2 q = p + float2(t * 16.0 * s, -t * v * 2.0) + float(k) * float2(131, 57);
            q.x += 9.0 * sin(t * 1.1 + floor(q.y / cell) * 1.7);
            float2 id = floor(q / cell), at = floor(float2(hash(id + 13.0), hash(id + 23.0)) * (cell - 4.0));
            float2 d = q - id * cell - at;
            if (d.x >= 0.0 && d.y >= 0.0 && d.x < s && d.y < s && hash(id + 33.0) < w.weather.y)
                flake = max(flake, 0.62 + 0.12 * float(k));
        }
        c = mix(c, float3(0.35 + 0.65 * day), flake * seen);
    }
    return {float4(saturate(c), 1.0)};
}
