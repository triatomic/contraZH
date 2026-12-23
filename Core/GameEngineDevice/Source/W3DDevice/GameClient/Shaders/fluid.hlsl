// Draws ground particles as pools of thin, see-through liquid, as two passes.
//
// PASS=0 draws each particle into a float target the surface pass reads. Alpha sums how deep the
// particles make the liquid, from the blurred outline of their texture. The colour sums the particles'
// hue, a little of it for depth and the rest for the specks that stand out of the texture, which the
// current carries along. Overlapping particles add up to one pool with one shoreline.
//
// PASS=1 draws the ground under the pools once and shades the liquid on it. The scene behind shows
// through, bent by ripples and coloured by depth, with murk, bubbles, froth, light and sky over it.

#ifndef PASS
#define PASS 0
#endif

// Share of the summed colour that marks depth. The specks take what lies above it.
static const float DepthHue = 0.25f;

sampler2D RippleTexture : register(s1);   // rg = slope, b = height, a = distance to the nearest cell wall

// The slope of the two longest ripples, which bend the specks and shape the surface alike.
float2 LongRipples(float2 world, float travel)
{
    return (tex2D(RippleTexture, world / 90.0f + travel * float2(0.030f, 0.014f)).rg - 0.5f) * 0.50f +
        (tex2D(RippleTexture, world.yx / 55.0f + travel * float2(-0.034f, 0.027f)).gr - 0.5f) * 0.38f;
}

#if PASS == 0

sampler2D ParticleTexture : register(s0);
sampler2D OutlineTexture  : register(s2);   // rgb = the particle texture slightly blurred, a = the pool's shape

float4 WorldX    : register(c0);   // camera space to world x and y, one row each
float4 WorldY    : register(c1);
float4 Field     : register(c2);   // x = speck travel in turns, y = ripple travel, z = ripple strength, w = 1 for radiation
float4 Average   : register(c3);   // rgb = the particle texture's mean colour, w = its brightest channel
float4 AlphaMask : register(c4);   // x = 1 where the particle texture's alpha counts

// The shader editor shows each constant below as a slider under its group's heading, with the comment as its help.

// Specks
static const float SpeckDrift = 0.11f;  // How far the current carries a speck before it starts over, in texture widths
static const float SpeckBend = 0.013f;  // How far a ripple bends the specks, in texture widths

// Matches MAX_SPECK_GAIN in W3DFluidPools.cpp.
#define MaxSpeckGain 1.41f

struct PsIn
{
    float4 Diffuse  : COLOR0;      // rgb = hue, its brightest channel the strength of the specks, a = share of the liquid this particle holds
    float2 TexCoord : TEXCOORD0;
    float3 Position : TEXCOORD1;   // camera space
};

float Peak(float3 color)
{
    return max(color.r, max(color.g, color.b));
}

// A B-spline, since plain filtering shows the outline's own texels along the shore.
float Outline(float2 uv)
{
    float2 at = uv * 64.0f - 0.5f;
    float2 f = frac(at);
    at -= f;
    float2 f2 = f * f;
    float2 f3 = f2 * f;
    float2 w0 = (1.0f - 3.0f * f + 3.0f * f2 - f3) / 6.0f;
    float2 w1 = (4.0f - 6.0f * f2 + 3.0f * f3) / 6.0f;
    float2 w3 = f3 / 6.0f;
    float2 g0 = w0 + w1;
    float2 g1 = 1.0f - g0;
    float2 low = (at - 0.5f + w1 / g0) / 64.0f;
    float2 high = (at + 1.5f + w3 / g1) / 64.0f;
    return g0.y * (g0.x * tex2D(OutlineTexture, low).a + g1.x * tex2D(OutlineTexture, float2(high.x, low.y)).a) +
        g1.y * (g0.x * tex2D(OutlineTexture, float2(low.x, high.y)).a + g1.x * tex2D(OutlineTexture, high).a);
}

float3 Art(float2 uv)
{
    float4 texel = tex2D(ParticleTexture, uv);
    return texel.rgb * lerp(1.0f, texel.a, AlphaMask.x);
}

float4 main(PsIn input) : COLOR
{
    float4 position = float4(input.Position, 1.0f);
    float2 world = float2(dot(position, WorldX), dot(position, WorldY));
    float2 uv = input.TexCoord;

    float2 edge = min(uv, 1.0f - uv);
    float inside = smoothstep(0.0f, 0.09f, min(edge.x, edge.y));

    float brightness = max(Average.w, 0.004f);
    float depth = Outline(uv) * inside * input.Diffuse.a;

    float2 drift = float2(tex2D(RippleTexture, world / 96.0f).b, tex2D(RippleTexture, world / 96.0f + 0.43f).b) - 0.5f;
    float2 at = uv - LongRipples(world, Field.y) * Field.z * SpeckBend;

    // Two copies of the texture take turns, so the drift never smears it.
    float turn = frac(Field.x);
    float otherTurn = frac(Field.x + 0.5f);
    float3 first = Art(at + drift * SpeckDrift * (turn - 0.5f));
    float3 second = Art(at + drift * SpeckDrift * (otherTurn - 0.5f) + float2(0.013f, -0.009f));
    float3 texel = lerp(first, second, abs(turn * 2.0f - 1.0f));
    float3 speck = max(texel - tex2D(OutlineTexture, at).rgb * lerp(0.55f, 0.88f, Field.w), 0.0f) * lerp(1.25f, 2.3f, Field.w);

    // Brings dark and bright pool textures to the same speck strength.
    speck *= clamp(0.13f / brightness, lerp(0.35f, 1.0f, Field.w), 12.0f);

    float3 hue = Average.rgb / brightness * input.Diffuse.rgb;
    hue /= max(Peak(hue), 0.01f);
    return float4(hue * depth * DepthHue + speck * input.Diffuse.rgb * inside * input.Diffuse.a * MaxSpeckGain, depth);
}

#else

float4 ViewProjectionColumns[4] : register(c0);

struct VsOut
{
    float4 Position : POSITION;
    float3 World    : TEXCOORD0;
    float4 Clip     : TEXCOORD1;
};

VsOut mainVS(float3 position : POSITION)
{
    float4 world = float4(position, 1.0f);
    VsOut output;
    output.Position = float4(dot(world, ViewProjectionColumns[0]), dot(world, ViewProjectionColumns[1]),
        dot(world, ViewProjectionColumns[2]), dot(world, ViewProjectionColumns[3]));
    output.World = position;
    output.Clip = output.Position;
    return output;
}

sampler2D FieldTexture  : register(s0);
sampler2D SceneTexture  : register(s2);
sampler2D ShroudTexture : register(s3);

float4 FieldMap   : register(c0);   // xy scale and zw offset from clip space to the field
float4 SceneMap   : register(c1);   // the same to the scene copy
float4 ClipPerX   : register(c2);   // clip space travel per world unit along x
float4 ClipPerY   : register(c3);
float4 Eye        : register(c4);   // w = seconds
float4 Sun        : register(c5);   // xyz = direction to the sun, w = 1 for radiation
float4 Light      : register(c6);   // rgb = the map's light
float4 Body       : register(c7);   // x = level, y = murkiness, z = flow, w = ripples
float4 Surface    : register(c8);   // x = bubbling, y = foam, z = gloss, w = light given off
float4 ShroudMap  : register(c9);   // xy scale and zw offset from world xy to the shroud
float4 Particle   : register(c10);  // x = how much of the particle's own look shows

// The shader editor shows each constant below as a slider under its group's heading, with the comment as its help.

// Shoreline
static const float ShoreWander = 0.95f;  // How far the shoreline strays from the particle's outline with none of its look showing
static const float ShoreWanderKept = 0.72f;  // The same with all of the particle's look showing
static const float ShoreDry = 1.05f;  // Depth the liquid loses at FluidLevel 0. Higher leaves less of the pool
static const float ShoreFull = 0.4f;  // Depth the liquid loses at FluidLevel 1. Lower spreads the pool out
static const float DampReach = 0.24f;  // How far the damp ground reaches past the shoreline
static const float DampDark = 0.46f;  // How much the damp ground darkens

// Liquid
static const float ColourKept = 1.0f;  // Share of the particle's colour toxin keeps. The rest is grey
static const float RadiationColourKept = 0.85f;  // Share of the particle's colour radiation keeps
static const float BodyBright = 0.05f;  // Brightness of toxin where it is deep
static const float RadiationBodyBright = 0.4f;  // Brightness of radiation where it is deep
static const float BedBend = 16.0f;  // How far the ripples bend the ground seen through the liquid
static const float WebBrightness = 0.45f;  // Brightness of the net of light on the ground under the liquid
static const float MurkSwing = 0.75f;  // How thick the liquid gets where the murk gathers
static const float BubbleSize = 7.5f;  // World units between the larger bubbles
static const float SmallBubbleSize = 3.9f;  // World units between the smaller bubbles

// Specks
static const float SpeckLight = 1.55f;  // Brightness of toxin's specks
static const float RadiationSpeckLight = 1.05f;  // Brightness of radiation's specks
static const float SpeckSink = 0.65f;  // Brightness specks keep where the current pulls them under
static const float SpeckHeat = 0.2f;  // How far the brightest specks turn white
static const float LooseSpecks = 1.9f;  // Brightness of the specks scattered on the damp ground around the pool

// Light
static const float SkyStrength = 2.0f;  // Brightness of the sky on the surface
static const float SunGlint = 1.6f;  // Brightness of the sun on the surface
static const float InnerLight = 0.5f;  // Light toxin gives off from inside
static const float RadiationInnerLight = 0.52f;  // Light radiation gives off from inside

float Peak(float3 color)
{
    return max(color.r, max(color.g, color.b));
}

float4 Ripple(float2 uv)
{
    return tex2D(RippleTexture, uv);
}

float3 Hash(float2 p)
{
    float3 q = frac(p.xyx * float3(0.1031f, 0.1030f, 0.0973f));
    q += dot(q, q.yxz + 33.33f);
    return frac((q.xxy + q.yzz) * q.zyx);
}

// Summed depth, with pools that overlap only a little deeper than one.
float Depth(float sum)
{
    return min(sum, 1.0f) + 0.35f * (1.0f - exp(-max(sum - 1.0f, 0.0f)));
}

float FieldDepth(float4 clip)
{
    return Depth(tex2Dlod(FieldTexture, float4(clip.xy / clip.w * FieldMap.xy + FieldMap.zw, 0.0f, 0.0f)).a);
}

// Returns xy = slope, z = dome, w = the ring of a bubble that pops.
float4 Bubbles(float2 world, float cell, float seed, float density, float time)
{
    float2 at = world / cell;
    float2 id = floor(at);
    float2 f = at - id;
    float3 fixedRoll = Hash(id + seed);
    float period = lerp(2.4f, 6.5f, fixedRoll.z);
    float age = time * (0.5f + Body.z) / period + fixedRoll.x * 9.0f;
    float cycle = floor(age);
    float phase = age - cycle;
    float3 roll = Hash(id + seed + fmod(cycle, 512.0f) * 17.3f);
    float2 d = f - (0.34f + 0.32f * roll.xy);
    float radius = lerp(0.10f, 0.27f, roll.x * roll.y + 0.25f * fixedRoll.y);
    float away = length(d);

    float grown = phase / 0.74f;
    float r = radius * sqrt(saturate(grown * 1.3f));
    float dome = smoothstep(r, r * 0.88f, away);
    float4 rising = float4(-d / max(r, 0.001f) * 1.5f * dome, dome, 0.0f);

    float popped = (phase - 0.74f) / 0.26f;
    float ringRadius = radius * (1.0f + 0.8f * popped);
    float2 edge = min(f, 1.0f - f);
    float thin = (away - ringRadius) / (0.035f + 0.04f * max(popped, 0.0f));
    float ring = exp(-thin * thin) * (1.0f - popped) * smoothstep(0.0f, 0.10f, min(edge.x, edge.y));
    float4 popping = float4(-d / max(away, 0.001f) * ring * 0.9f * ((away > ringRadius) ? 1.0f : -1.0f), 0.0f, ring);

    return (roll.z > density) ? 0.0f : ((grown < 1.0f) ? rising : popping);
}

// Rings that spread from popped bubbles, as a slope.
float2 Rings(float2 world, float cell, float seed, float time)
{
    float2 at = world / cell;
    float2 id = floor(at);
    float2 f = at - id;
    float3 fixedRoll = Hash(id + seed);
    float age = time * (0.35f + 0.5f * Body.z) / lerp(1.6f, 3.4f, fixedRoll.z) + fixedRoll.x * 9.0f;
    float cycle = floor(age);
    float phase = age - cycle;
    float3 roll = Hash(id + seed + fmod(cycle, 512.0f) * 17.3f);
    float2 d = f - (0.38f + 0.24f * roll.xy);
    float away = length(d);
    float wave = (away - phase * 0.46f) * lerp(60.0f, 34.0f, phase);
    float2 edge = min(f, 1.0f - f);
    float2 slope = d / max(away, 0.001f) * sin(wave) * exp(-wave * wave * 0.10f) * (1.0f - phase) * (1.0f - phase) *
        smoothstep(0.0f, 0.05f, phase) * smoothstep(0.0f, 0.10f, min(edge.x, edge.y));
    return (roll.z > 0.25f + Surface.x * 0.6f) ? 0.0f : slope;
}

float3 Sky(float3 direction, float time)
{
    float cloud = Ripple(direction.xy / (direction.z + 0.35f) * 0.22f + time * 0.002f).b;
    return lerp(float3(0.82f, 0.80f, 0.75f), float3(0.34f, 0.39f, 0.44f), smoothstep(0.30f, 0.95f, direction.z)) *
        (0.04f + 1.40f * smoothstep(0.46f, 0.66f, cloud));
}

float4 mainPS(float3 worldPosition : TEXCOORD0, float4 clipPosition : TEXCOORD1) : COLOR
{
    float2 world = worldPosition.xy;
    float radiation = Sun.w;
    float time = Eye.w;

    float4 field = tex2D(FieldTexture, clipPosition.xy / clipPosition.w * FieldMap.xy + FieldMap.zw);
    float sum = field.a;
    clip(max(sum, Peak(field.rgb)) - 0.003f);

    float covered = smoothstep(0.0f, 0.15f, sum);
    float wander = lerp(ShoreWander, ShoreWanderKept, Particle.x) * covered;
    float4 coarse = Ripple(world / 120.0f);
    float4 middle = Ripple(world / 52.0f + 0.37f);
    float4 fine = Ripple(world / 17.0f + 0.11f);
    float noise = coarse.b * 0.56f + middle.b * 0.30f + fine.b * 0.14f;
    float here = Depth(sum);
    float depth = here + (noise - 0.5f) * wander - lerp(ShoreDry, ShoreFull, Body.x);

    // A texel of the ripple texture's slope is worth this much height across a whole tile.
    float2 noiseSlope = ((coarse.rg - 0.5f) * (0.56f / 120.0f) + (middle.rg - 0.5f) * (0.30f / 52.0f)) * 14.0f;
    float2 bank = float2(FieldDepth(clipPosition + ClipPerX), FieldDepth(clipPosition + ClipPerY)) - here + noiseSlope * wander;

    float3 hue = max(field.rgb, 0.0f) / max(Peak(field.rgb), 0.0001f);
    float3 dirty = lerp(dot(hue, float3(0.30f, 0.59f, 0.11f)), hue, lerp(ColourKept, RadiationColourKept, radiation));
    float specks = max(Peak(field.rgb) - sum * DepthHue, 0.0f) / sqrt(max(sum, 1.0f));

    float3 shroud = tex2D(ShroudTexture, world * ShroudMap.xy + ShroudMap.zw).rgb;
    float edgeWidth = max(fwidth(depth), 0.002f);
    float shore = smoothstep(-edgeWidth, edgeWidth * 2.0f, depth);

    // The ground soaks the liquid up past the shoreline, darkest at the waterline.
    float damp = smoothstep(-DampReach, 0.0f, depth + (fine.b - 0.5f) * 0.10f) * covered;
    damp *= 0.45f + 0.55f * damp;
    float3 outside = dirty * Light.rgb * damp * lerp(0.020f, 0.055f, radiation) +
        hue * specks * Particle.x * lerp(0.45f, 0.85f, damp) * LooseSpecks;

    float t = time * (0.25f + Body.z);

    // Long slow ripples with a little chop, calm at the waterline.
    float2 slope = LongRipples(world, t) +
        (Ripple(world / 27.0f + t * float2(0.024f, -0.062f)).rg - 0.5f) * 0.16f +
        (Ripple(world.yx / 11.0f - t * float2(0.070f, 0.050f)).gr - 0.5f) * 0.11f;
    slope *= Body.w * 1.25f * smoothstep(0.0f, 0.14f, depth);
    slope += (Rings(world, 46.0f, 5.0f, time) + Rings(world + 19.0f, 29.0f, 61.0f, time) * 0.8f) * 0.22f * Body.w * smoothstep(0.02f, 0.10f, depth);

    // A thin edge of surface tension, far flatter than a droplet's.
    float rim = 1.0f - saturate(depth / 0.045f);
    float2 lip = bank * 9.0f * rim * rim;
    slope += lip / (1.0f + length(lip) * 2.2f);

    // Bubbles rise in patches, as gas does from a few spots in the bed.
    float vent = smoothstep(0.60f, 0.78f, Ripple(world / 66.0f + 0.17f).b) * Surface.x;
    float4 large = Bubbles(world, BubbleSize, 3.0f, vent * 0.7f, time);
    float4 small = Bubbles(world + 2.1f, SmallBubbleSize, 77.0f, vent * 1.1f, time);
    float4 bubble = ((large.z > 0.5f) ? large : small) * smoothstep(0.04f, 0.10f, depth);
    float dome = saturate(bubble.z);
    slope = lerp(slope, slope * 0.2f, dome) - bubble.xy * 0.40f;

    float3 normal = normalize(float3(-slope, 1.0f));
    float3 view = normalize(Eye.xyz - worldPosition);
    float3 halfway = normalize(view + Sun.xyz);

    // Murk drifts through the liquid like dye in water.
    float2 wind = world / 150.0f + t * float2(0.012f, -0.008f);
    float2 push = (float2(Ripple(wind).b, Ripple(wind + 0.43f).b) - 0.5f) * 46.0f;
    float murk = Ripple((world + push) / 84.0f + t * float2(0.010f, -0.016f)).b * 0.65f +
        Ripple((world + push) / 37.0f - t * float2(0.020f, 0.011f)).b * 0.35f;

    float path = max(depth, 0.0f) * (1.0f - dome * 0.35f) * lerp(0.8f, 8.0f, Body.y * Body.y + Body.y * 0.2f) *
        lerp(0.22f, MurkSwing, smoothstep(0.34f, 0.66f, murk));

    // The bed bends with the ripples. Wet ground is dark, and the liquid takes out what is not its colour.
    float2 bend = -slope * min(max(depth, 0.0f) * BedBend, 6.0f);
    float4 bedClip = clipPosition + ClipPerX * bend.x + ClipPerY * bend.y;
    float3 bed = tex2Dlod(SceneTexture, float4(bedClip.xy / bedClip.w * SceneMap.xy + SceneMap.zw, 0.0f, 0.0f)).rgb * (1.0f - DampDark);
    float2 webAt = world + bend + push * 0.18f;
    float web = (1.0f - Ripple(webAt / 105.0f + t * float2(0.020f, 0.011f)).a) * (1.0f - Ripple(webAt / 83.0f - t * float2(0.016f, -0.019f) + 0.4f).a);
    web = web * web * web * smoothstep(0.0f, 0.16f, depth);
    bed *= 1.0f + web * WebBrightness * Light.rgb;
    float3 through = exp(-path * (1.12f - dirty) * 2.1f);

    float lit = max(dot(normal, Sun.xyz), 0.0f);
    float3 sunlight = Light.rgb * (0.40f + 0.75f * lit);
    float full = 1.0f - exp(-path * 0.80f);
    float3 over = dirty * sunlight * full * lerp(BodyBright, RadiationBodyBright, radiation) * (0.80f + 0.40f * murk);

    // Light from inside gathers where the liquid is deep.
    over += hue * Surface.w * full * lerp(InnerLight, RadiationInnerLight, radiation) * (smoothstep(0.30f, 0.85f, murk) * 0.65f + web * lerp(0.3f, 1.3f, radiation));

    // The particle's own specks glow in its colour. The current lifts some to the surface and pulls others under.
    float crest = 0.72f + 0.9f * saturate(0.5f + slope.y * 1.6f + slope.x * 0.8f);
    float shine = specks * lerp(SpeckLight, RadiationSpeckLight, radiation) * crest * lerp(SpeckSink, 1.0f, smoothstep(0.32f, 0.66f, murk));
    over += (hue * shine + shine * shine * SpeckHeat) * Particle.x * smoothstep(0.0f, 0.05f, depth) * (1.0f - dome * 0.6f);

    // A broken line of fine froth where ripples reach the shore.
    float wash = 0.5f + 0.5f * sin(t * 1.3f + Ripple(world / 64.0f).b * 14.0f);
    float froth = smoothstep(0.050f + 0.030f * wash, 0.010f, depth) * smoothstep(0.46f, 0.70f, Ripple(world / 58.0f + 0.2f + t * 0.008f).b) *
        smoothstep(0.34f, 0.05f, Ripple(world / 19.0f).a) * Surface.y;
    froth = saturate(froth) * 0.6f;
    bed *= 1.0f - froth;
    over = lerp(over, lerp(dirty, float3(0.78f, 0.75f, 0.64f), 0.60f) * sunlight * 0.70f, froth);

    float shiny = Surface.z * (1.0f - 0.75f * froth) * (1.0f - 0.6f * dome);
    float fresnel = 0.040f + 0.97f * pow(1.0f - saturate(dot(normal, view)), 5.0f) * 0.65f;
    float3 mirrored = reflect(-view, normal);
    mirrored.z = abs(mirrored.z);
    float facing = max(dot(normal, halfway), 0.0f);
    over += Sky(mirrored, time) * Light.rgb * fresnel * shiny * SkyStrength +
        Light.rgb * (pow(facing, 900.0f) * SunGlint + pow(facing, 160.0f) * 0.05f) * shiny;

    // Radiation alone flashes at single points for a fraction of a second.
    float2 flashAt = world / 5.2f;
    float2 flashId = floor(flashAt);
    float tick = time * 5.0f + Hash(flashId + 9.0f).x * 7.0f;
    float3 flashRoll = Hash(flashId + fmod(floor(tick), 512.0f) * 3.7f);
    float left = 1.0f - frac(tick);
    float2 off = frac(flashAt) - 0.2f - 0.6f * flashRoll.xy;
    float flash = step(0.982f, flashRoll.z) * exp(-dot(off, off) * 190.0f) * left * left * smoothstep(0.03f, 0.12f, depth) * radiation;
    over += (hue + 0.5f) * flash * 0.9f * Surface.w;

    // The last sliver of depth stays clear, so the edge reads as a wet film. The scene copy is already shrouded.
    float4 liquid = float4(bed * through + over * shroud, 1.0f);
    return lerp(float4(outside * shroud, damp * DampDark), liquid, shore * smoothstep(-0.01f, 0.05f, depth));
}

#endif
