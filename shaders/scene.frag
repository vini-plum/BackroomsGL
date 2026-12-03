#version 330 core
// All surface detail (wallpaper, carpet, ceiling tiles, stains, boxes, signs) is
// synthesised here from noise / periodic functions - no image files are involved.

const int MAX_LIGHTS = 12;

in vec3 vPos;
in vec3 vNormal;
in vec2 vUV;
flat in float vMat;
flat in vec3 vEmit;
in vec3 vTint;

uniform vec3  uViewPos;
uniform vec3  uFogColor;
uniform float uFogDensity;
uniform float uTime;
uniform float uAmbient;
uniform float uAlpha;
uniform int   uLightCount;
uniform vec3  uLightPos[MAX_LIGHTS];
uniform vec3  uLightColor[MAX_LIGHTS];
uniform float uLightInt[MAX_LIGHTS];

out vec4 FragColor;

float hash21(vec2 p)
{
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float vnoise(vec2 p)
{
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash21(i);
    float b = hash21(i + vec2(1.0, 0.0));
    float c = hash21(i + vec2(0.0, 1.0));
    float d = hash21(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float fbm(vec2 p)
{
    float v = 0.0, a = 0.5;
    for (int i = 0; i < 4; ++i) { v += a * vnoise(p); p *= 2.03; a *= 0.5; }
    return v;
}

// ---------------------------------------------------------------- wallpaper
vec3 wallAlbedo(vec2 uv)
{
    float h = uv.y;                       // metres * 0.416 (1 unit = 2.4 m)

    // vertical paper bands, slightly wavy so they read as printed paper
    float band = 0.5 + 0.5 * sin((uv.x + 0.12 * sin(uv.y * 0.7)) * 12.566);
    band = smoothstep(0.15, 0.85, band);
    vec3 base  = vec3(0.500, 0.452, 0.262);
    vec3 gold  = vec3(0.412, 0.362, 0.196);
    vec3 c = mix(base, gold, band * 0.55);

    // damask-like dots between the bands
    vec2 cell = vec2(uv.x * 4.0, uv.y * 3.0);
    float dots = vnoise(cell * 3.4);
    c *= 0.94 + 0.10 * dots;

    // fine paper grain
    c *= 0.90 + 0.20 * fbm(uv * 26.0);

    // damp vertical streaks coming down from the ceiling
    float streak = fbm(vec2(uv.x * 5.0, uv.y * 0.55 + 3.0));
    streak = smoothstep(0.58, 0.95, streak);
    c = mix(c, vec3(0.330, 0.290, 0.180), streak * 0.55 * smoothstep(0.0, 1.2, h));

    // water ring stains
    float stain = fbm(uv * 1.7 + 11.0);
    stain = smoothstep(0.62, 0.92, stain);
    c = mix(c, vec3(0.360, 0.315, 0.195), stain * 0.45);

    // mould creeping up from the carpet line
    float lowPart = smoothstep(0.30, 0.0, h);
    float mould = fbm(vec2(uv.x * 9.0, uv.y * 4.0 + 7.0));
    c = mix(c, vec3(0.215, 0.225, 0.145), lowPart * smoothstep(0.45, 0.85, mould) * 0.85);

    // darkening right at the floor for contact shading
    c *= 0.72 + 0.28 * smoothstep(0.0, 0.55, h);
    return c;
}

// ---------------------------------------------------------------- carpet
vec3 carpetAlbedo(vec2 uv)
{
    vec3 base = vec3(0.205, 0.180, 0.148);
    float fibre = fbm(uv * 22.0);
    float patch = fbm(uv * 2.3 + 5.0);
    vec3 c = base * (0.85 + 0.30 * fibre);

    // damp patches / spilled water, darker and slightly cooler
    float wet = smoothstep(0.55, 0.85, patch);
    c = mix(c, vec3(0.080, 0.080, 0.078), wet * 0.8);

    // dry dust drifts, lighter
    float dust = smoothstep(0.62, 0.90, fbm(uv * 1.4 + 21.0));
    c = mix(c, vec3(0.300, 0.275, 0.230), dust * 0.5);

    // faint trampled track running through the middle of a corridor
    return c;
}

// ---------------------------------------------------------------- ceiling
vec3 ceilingAlbedo(vec2 uv)
{
    vec2 tileUV = uv;                       // 1 unit == one 1.2 m tile
    vec2 cellIdx = floor(tileUV);
    float tileVar = hash21(cellIdx * 1.7);
    vec3 base = vec3(0.470, 0.455, 0.400) * (0.90 + 0.16 * tileVar);

    // grout lines between tiles
    vec2 g = abs(fract(tileUV) - 0.5);
    float line = smoothstep(0.455, 0.492, max(g.x, g.y));
    base = mix(base, vec3(0.240, 0.235, 0.205), line * 0.85);

    // water stained tiles: brown blobs, some very dark
    float stain = fbm(uv * 2.2 + 9.0);
    float hot = hash21(cellIdx * 3.3);
    if (hot > 0.62)
        base = mix(base, vec3(0.330, 0.270, 0.170), smoothstep(0.45, 0.85, stain) * 0.7);

    // grime around the edges and speckles
    base *= 0.86 + 0.26 * fbm(uv * 12.0);
    return base;
}

vec3 cardboard(vec2 uv)
{
    vec3 c = vec3(0.400, 0.300, 0.195) * (0.88 + 0.24 * fbm(uv * 9.0));
    // seams
    vec2 s = abs(fract(uv * 2.0) - 0.5);
    float seam = smoothstep(0.46, 0.49, max(s.x, s.y));
    c = mix(c, c * 0.55, seam);
    // packing tape
    float tape = smoothstep(0.06, 0.0, abs(uv.x - 0.5)) * step(0.55, uv.y);
    c = mix(c, vec3(0.62, 0.62, 0.58) * 0.9, tape * 0.6);
    return c;
}

vec3 metal(vec2 uv)
{
    vec3 c = vec3(0.185, 0.185, 0.175);
    c *= 0.85 + 0.25 * fbm(uv * 14.0);
    return c;
}

vec3 exitPlate(vec2 uv)
{
    // green illuminated plate with a darker frame
    vec2 d = abs(uv - 0.5);
    float frame = smoothstep(0.34, 0.40, max(d.x, d.y));
    float glyph = smoothstep(0.02, 0.06, 1.0 - abs(length((uv - 0.5) * vec2(2.2, 3.4)) - 0.35));
    vec3 green = vec3(0.08, 0.62, 0.28);
    vec3 body = green * (0.85 + 0.15 * sin(uv.y * 30.0));
    body = mix(body, vec3(0.90, 0.98, 0.90), 0.25 * glyph);
    return mix(body, vec3(0.02, 0.10, 0.05), frame);
}

void main()
{
    vec3 N = normalize(vNormal);
    vec2 uv = vUV;
    vec3 albedo = vec3(0.5);
    vec3 emissive = vEmit;
    float isEmissive = 0.0;

    int mat = int(vMat + 0.5);
    if (mat == 0)      albedo = wallAlbedo(uv);
    else if (mat == 1) albedo = carpetAlbedo(uv);
    else if (mat == 2) albedo = ceilingAlbedo(uv);
    else if (mat == 3) { isEmissive = 1.0; albedo = vec3(1.0); }
    else if (mat == 4) albedo = cardboard(uv);
    else if (mat == 5) albedo = metal(uv);
    else if (mat == 6) { isEmissive = 1.0; albedo = exitPlate(uv); }
    else if (mat == 7) albedo = vec3(0.020, 0.021, 0.024);
    albedo *= vTint;

    // ------------------------------------------------ point lights (fluorescent tubes)
    vec3 lit = albedo * uAmbient;
    for (int i = 0; i < MAX_LIGHTS; ++i)
    {
        if (i >= uLightCount) break;
        vec3 L = uLightPos[i] - vPos;
        float dist = length(L);
        vec3 Ld = L / max(dist, 0.001);
        float att = 1.0 / (1.0 + 0.085 * dist + 0.032 * dist * dist);
        // slight wrap term: cheap stand-in for bounce light off the carpet
        float nl = clamp((dot(N, Ld) + 0.30) / 1.30, 0.0, 1.0);
        lit += albedo * uLightColor[i] * uLightInt[i] * nl * att;
    }

    // silhouette gets a faint rim so it reads as a figure, not a black hole
    if (mat == 7)
    {
        vec3 V = normalize(uViewPos - vPos);
        float rim = pow(1.0 - clamp(dot(N, V), 0.0, 1.0), 3.0);
        lit += vec3(0.09, 0.085, 0.065) * rim;
    }

    vec3 color = lit;
    if (isEmissive > 0.5)
    {
        // emissive panels: unlit, with a soft vignette so the tube does not look like a flat sticker
        vec2 d = abs(uv - 0.5);
        float edge = smoothstep(0.50, 0.34, max(d.x, d.y));
        color = emissive * albedo * (0.80 + 0.35 * edge);
    }

    // ------------------------------------------------ exponential-squared fog
    float dist = length(vPos - uViewPos);
    float fogAmt = 1.0 - exp(-pow(uFogDensity * dist, 2.0));
    color = mix(color, uFogColor, clamp(fogAmt, 0.0, 1.0));

    // tiny bit of dithering to break up banding in the dark gradients
    float dither = (hash21(gl_FragCoord.xy + uTime) - 0.5) * 0.006;
    color += dither;

    FragColor = vec4(color, uAlpha);
}
