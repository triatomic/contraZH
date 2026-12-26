// Standing water and rivers, shaded per pixel over a copy of the scene behind them.
//
// The water draws with blending off and composites itself. It refracts the scene copy
// through the waves, tints it by the water's depth over the terrain, and adds a Fresnel
// reflection, a sun glint and foam. The reflection is the scene mirrored in the water plane
// where W3DWater rendered one, and the map's skybox wherever that mirror is empty or absent.
// The shadow map darkens the glint, the reflection and the water colour where units and
// cliffs shade the water.
//
// Fixed-function vertex processing hands out texcoord sets in stage order, so stages 0 to
// 2 each hold a texture. Stage 2 carries the world position, and every later sampler reads
// coordinates computed from it.
//
// PACKED picks the shadow map's depth format. SWELL picks the ps_3_0 build that follows
// shaderwaterswell.hlsl. It reads the same swell per pixel at fixed world points, to tilt the
// normal and raise foam on the crests without shimmering as a camera-centred grid slides.
// RADIAL adds the water mask for its camera-centred grid, which spans every lake at one level.
// RIVER picks the river build. It fades to the untouched scene by the river texture's
// alpha and its edge texture, and one wave layer follows the flow.
//
// Hex-tile stochastic texturing hides the tiling of the water texture, waves and foam.
//
// DEPTH_TEST keeps refraction from pulling in anything standing above the water, by the scene's
// depth, and the ps_3_0 builds also leave models in the water where they are. The packed ps_2_a
// water build has no constant register left for it, nor do the ps_2_a rivers.
// HEX_TURN also turns each hex cell's pattern by its own angle, in the ps_3_0 lake builds, which
// alone have the temps and slots for it.
//
// RICH marks the ps_3_0 builds. They sum wind waves per pixel, each with its own heading, length
// and speed, so the surface never tiles and changes shape as it travels. The water's colour runs
// from ShaderWaterShallowColor to ShaderWaterDeepColor with depth, ShaderWaterTextureTint shifts it
// to the water texture's hue, and ShaderWaterTexturePattern brings back the texture's pattern.
// Caustics play on the seabed, the crests glow and break
// into whitecaps, foam lines roll in to the shore, and two fine ripple layers give the sun its sparkles.
// The vertex shader's openness calms the waves, swell and sparkles of enclosed water.
// Silt blurs the seabed and covers it in drifting patches, by the length of the view through the water.

#define DEPTH_TEST (RICH || (!RIVER && !PACKED))
#define HEX_TURN (!RIVER && RICH)

sampler2D WaterTexture  : register(s0);
#if RIVER
sampler2D EdgeTexture   : register(s1);
#endif
#if DEPTH_TEST && RIVER
sampler2D SceneDepth    : register(s14);  // the scene's INTZ depth, or white where it is unavailable
#elif DEPTH_TEST
sampler2D SceneDepth    : register(s1);
#endif
sampler2D NormalMap     : register(s2);   // wave slopes in red and green, caustics in blue, swell height in alpha
sampler2D ShroudTexture : register(s3);
sampler2D HeightTexture : register(s4);
sampler2D SceneTexture  : register(s5);
sampler2D ShadowMap     : register(s6);
sampler2D FoamTexture   : register(s7);
sampler2D Reflection    : register(s13);   // mirrored scene at half size, alpha 1 where anything drew
#if RADIAL
sampler2D WaterMask     : register(s14);   // standing water's coverage in alpha, its level at 1/16 unit in red and green times coverage
#endif
#if SWELL
sampler2D SwellMap      : register(s15);   // the vertex shader's swell texture
#endif

// c0 and c4 belong to shadowreceive.hlsli.
float4 ScreenU       : register(c1);   // world to scene-copy texcoords, before the divide by ScreenW
float4 ScreenV       : register(c2);
float4 ScreenW       : register(c3);
float4 Camera        : register(c5);   // world position, w = time
float4 ToSun         : register(c6);   // world space, w = specular power
float4 SunColor      : register(c7);   // sun colour times specular strength, w = how far from land shore foam reaches, in world units
float4 SkyTint       : register(c8);   // the map's light on the skybox, w = reflection strength
float4 HeightMapping : register(c9);   // world xy to height texcoords: xy scale, zw offset
float4 HeightDecode  : register(c10);  // x,y = high and low byte weights, z = wave texcoord scale, w = wave strength
float4 WaterParams   : register(c11);  // x = clarity, y = deep opacity, z = 1 / foam depth, w = refraction strength
float4 Absorption    : register(c12);  // per-channel absorption, red fastest, w = 1 when the shadow map is bound
float4 ShroudMapping : register(c13);  // world xy to shroud texcoords: xy scale, zw offset
float4 ShadowU       : register(c14);  // world to shadow map, one output component each
float4 ShadowV       : register(c15);
float4 ShadowZ       : register(c16);
float4 ShadowW       : register(c17);
float4 Planar        : register(c18);  // x = mirror plane height, far below all water without a mirror, y = 1 / fade distance, z = distortion, w = foam strength
float4 PlanarMap     : register(c19);  // xy = texel centre shift from the scene copy, z = height tolerance, w = added reflection
#if RADIAL
float4 RadialPlane   : register(c20);  // x = water level of this draw
#endif
float4 Surface       : register(c21);  // x = 1 / shore fade depth, y = 1 / hex cell spacing, z = hex weight exponent, w = how far hex cells shift, 0 when off
#if SWELL
float4 SwellShape    : register(c22);  // as the vertex shader's Swell: x = world to texcoord scale, y = height, zw = drift
float4 SwellChannel  : register(c23);  // picks the channel holding height
float4 SwellStep     : register(c24);  // x = world step for the slope
#endif
#if DEPTH_TEST
float4 DepthMapping  : register(c25);  // xy = stored scene depth of a point at clip w, as x + y / w, z = twice the tangent of half the widest hex turn
#endif
#if RICH
float4 DeepColor     : register(c26);  // w = caustic strength
float4 WaveShading   : register(c27);  // x = how much the waves light the water colour, y = crest glow, z = whitecaps, w = texture tint
float4 SparkleColor  : register(c28);  // sun colour times sparkle strength, w = specular power
float4 RichParams    : register(c29);  // x = 1 / world units a pixel at which the fine ripples keep their size, 0 keeps it always, y = how much of the texture's pattern shows,
                                       // z = 1 where shadows leave the reflections alone, w = 1 where shadows soften with depth and sway with the ripples
float4 Enclosed      : register(c30);  // kept in enclosed water: x = wave strength, z = swell, and y = murk, 0 when off
#if !RIVER
float4 ShoreFoam     : register(c32);  // x = strength, 0 when off, y = 1 / depth the foam lines start at, z = cycles a second they roll in
#endif
float4 ShallowColor  : register(c33);  // w = Fresnel exponent
float4 WindShape     : register(c34);  // x = wave height in world units, y = 1 where the texture tint carries the texture's brightness,
                                       // z = 1 where the deep colour sits at the map's deepest water, w = 1 / that depth
#define WAVE_COUNT 12
float4 Waves[2 * WAVE_COUNT + 3] : register(c35);  // per wave: xy = wave vector, z = phase, w = share of the height, then x = fade per world unit a pixel, y = drag, zw = its mix of the slow fields
                                                   // then the slow fields: two rows of two wave vectors each, and a row of their four phases
float4 WaveMean      : register(c62);  // the averages of the wave, water and foam textures, and the sum of the sky faces' averages
float4 WaterMean     : register(c63);
float4 FoamMean      : register(c64);
float4 SkyMean       : register(c65);
#endif

// The shader editor shows each constant below as a slider under its group's heading, with the comment as its help.

// Sun glint
static const float GlintRippleStrengthA = 0.175f;  // Strength of the larger of the two ripple layers that carry the sun glint
static const float GlintRippleSizeA = 2.7f;  // Repeats of the larger layer per tile of the wave texture. Higher makes smaller ripples
static const float2 GlintRippleDriftA = float2(-0.0334f, -0.0280f);  // Where the larger layer travels and how fast, in tiles per second. The default heads 20 degrees off the wind waves [heading]
static const float GlintRippleStrengthB = 0.125f;  // Strength of the smaller ripple layer
static const float GlintRippleSizeB = 6.1f;  // Repeats of the smaller layer per tile of the wave texture
static const float2 GlintRippleDriftB = float2(0.0048f, 0.0550f);  // Where the smaller layer travels and how fast, in tiles per second. Against the larger layer, the glints twinkle in place. Along with it, they slide [heading]
static const float GlintHaloStrength = 0.08f;  // Brightness of the wide soft glow around the sun glint
static const float GlintHaloWidth = 0.06f;  // Sharpness of that glow as a share of the glint's. Lower spreads it wider
static const float SparkleSteepness = 0.185f;  // How steep a ripple must be to sparkle, against the other ripples around it. Higher leaves fewer sparkles

// Waves
static const float ShoreCalm = 0.3f;  // Share of the wave height left at the waterline [percent]
static const float ShoreCalmDepth = 16.0f;  // Depth in world units where the waves reach their full height
static const float WaveSway = 2.3f;  // How far the seabed's image, sparkles, foam and water pattern ride to and fro on the waves. At 0 they only rise and sink
static const float WaveSwayFalloff = 0.5f;  // Share of its sway each wave keeps from the next longer one. Near 100 the short waves fold the seabed's image over itself [percent]
static const float WaveLift = 1.0f;  // How far they rise and sink with the waves
static const float WaveSwayDepth = 5.0f;  // Depth in world units where they ride the waves in full
static const float SwayClearance = 1.5f;  // Height above the seabed in world units from which a model in the water begins to leave its sway. It lies lower in shallow water
static const float WaveBend = 2.8f;  // How strongly the wind waves bend the seabed's image, sway shadows and push foam

// Colour
static const float DeepColorRate = 0.085f;  // Depth by which the water has mostly turned to the deep colour, where the full depth colour is off [distance Deep Color Depth]
static const float LightWaveFalloff = 0.75f;  // Share of its light on the water colour each wave keeps from the next longer one. At 100 the short waves draw a weave of hard lines [percent]
static const float LightWaveGain = 1.3f;  // Strength of that light, which makes up for what the short waves lose
static const float LightHueShift = 0.45f;  // How far the lit side of a wave turns to the shallow colour and its dark side to the deep one [percent]
static const float LightShadeDepth = 0.6f;  // How dark the side of a wave facing away from the sun gets, against how bright the lit side gets [percent]
static const float CrestGlowStart = 0.52f;  // Wave height where the crest glow begins [percent]
static const float CrestGlowFull = 0.80f;  // Wave height where the crest glow is full [percent]
static const float CrestGlowSunward = 3.0f;  // How much more a crest glows where the sun shines through it towards the camera
static const float MapColorStart = 0.22f;  // Saturation of the map's water tint where it begins to replace the hue of the deep and shallow colours [percent]
static const float MapColorFull = 0.38f;  // Saturation of the map's water tint where it replaces that hue in full [percent]
static const float AbsorptionTint = 0.0444f;  // How strongly the water's hue colours the seabed and caustics seen through it. At 0 every water filters them turquoise
static const float3 AbsorptionHue = float3(-1.892f, 0.0f, -0.036f);  // Logarithm of the hue Absorption is set for, which is the unset shallow colour's

// Reflection
static const float SkyBlur = 0.0625f;  // How much of the sky blurs together in the water, as a share of one side of the skybox. Higher is softer [percent]
static const float SkyColorKept = 0.4f;  // How much the colours within the sky differ in the water. At 0 the whole sky reflects in its average hue [percent]
static const float MirrorWobble = 0.38f;  // How much the waves wobble the mirrored reflection
static const float MirrorSway = 1.0f;  // How far the waves carry the mirrored reflection to and fro, as a share of the seabed's sway
static const float MaxReflection = 0.8f;  // The most the surface reflects. The rest always shows the water colour [percent]
static const float ShadowedReflection = 0.6f;  // Brightness of reflections inside a shadow [percent]

// Seabed
static const float RefractionDepthRate = 0.125f;  // Depth where the seabed's image bends in full [distance Refraction Full Depth]
static const float CausticSizeA = 46.0f;  // World units one repeat of the first caustic layer covers
static const float CausticSizeB = 71.0f;  // World units one repeat of the second caustic layer covers
static const float2 CausticDriftA = float2(0.012f, 0.007f);  // Where the first caustic layer travels and how fast, in repeats per second [heading]
static const float2 CausticDriftB = float2(-0.009f, 0.011f);  // Where the second caustic layer travels and how fast, in repeats per second [heading]
static const float CausticSway = 8.0f;  // How far the waves shift the caustics
static const float CausticFadeIn = 0.43f;  // Depth where the caustics reach full strength [distance Caustic Full Depth]
static const float CausticFadeOut = 0.11f;  // Depth over which the caustics fade to about a third [distance Caustic Fade Depth]
static const float ShadowSway = 1.5f;  // How far the waves sway a shadow lying in the water
static const float ShadowBlurRate = 0.25f;  // World units a shadow in the water blurs per unit of depth
static const float ShadowBlurMax = 4.0f;  // The widest that blur gets, in world units

// Murk
static const float MurkBlurRate = 0.3f;  // How fast the silt blurs the seabed as the water deepens
static const float MurkBlurMax = 10.0f;  // The widest that blur gets, in world units
static const float MurkHaze = 0.04f;  // How fast the silt covers the seabed as the water deepens
static const float MurkPatches = 1.5f;  // How much the silt gathers in patches. At 0 it lies evenly
static const float MurkPatchSizeA = 900.0f;  // World units one repeat of the first patch layer covers
static const float MurkPatchSizeB = 520.0f;  // World units one repeat of the second patch layer covers
static const float2 MurkPatchDriftA = float2(0.0021f, 0.0013f);  // Where the first patch layer travels and how fast, in repeats per second [heading]
static const float2 MurkPatchDriftB = float2(-0.0017f, -0.0026f);  // Where the second patch layer travels and how fast, in repeats per second [heading]

// Foam
static const float FoamSway = 0.04f;  // How far the waves push the foam pattern
static const float2 FoamDrift = float2(0.011f, -0.007f);  // Where the foam pattern travels and how fast, in tiles per second [heading]
static const float WhitecapStart = 0.56f;  // Wave height where whitecaps begin [percent]
static const float WhitecapFull = 0.80f;  // Wave height where whitecaps are full [percent]
static const float2 WhitecapHeading = float2(0.5f, 0.866f);  // Where the wind drives the whitecaps. The default is the wind waves' heading [direction]
static const float WhitecapTrail = 0.35f;  // How far the foam trails down the back of a wave it broke on
static const float WhitecapFineSize = 2.7f;  // Repeats of the whitecaps' fine bubbles per tile of the foam texture
static const float WhitecapWear = 0.4f;  // How soon the thin parts of a whitecap wear away to open water
static const float WhitecapHaze = 0.3f;  // How much the air beaten into the water lightens it under and around a whitecap [percent]
static const float WhitecapMinDepth = 6.0f;  // Depth in world units below which no whitecaps form
static const float WhitecapDepthRange = 14.0f;  // Further depth over which whitecaps grow to full strength
static const float ShoreFoamLines = 0.48f;  // Rolling foam lines within the depth the shore foam starts at
static const float ShoreFoamTail = 2.5f;  // Higher gives each rolling foam line a shorter tail
static const float ShoreFoamLineStrength = 1.5f;  // Strength of the rolling foam lines
static const float ShoreContactStrength = 0.9f;  // Strength of the foam held at the waterline
static const float ShoreContactRate = 0.69f;  // About how deep the foam held at the waterline reaches [distance Shore Contact Depth]
static const float ShoreWashSpeed = 0.9f;  // How fast the foam at the waterline washes in and out. At 0.9 each wash takes about 7 seconds
static const float ShoreWashLow = 0.35f;  // Share of its reach the waterline foam keeps when the wash is out [percent]
static const float ShoreLaceSizeA = 3.1f;  // Repeats of the smaller lace pattern per tile of the foam texture
static const float ShoreLaceSizeB = 1.9f;  // Repeats of the larger lace pattern per tile of the foam texture
static const float ShoreLaceDensity = 0.9f;  // How much of the shore foam the lace fills
static const float ShoreLaceFray = 0.3f;  // How far the thin edges of the shore foam break into shreds
static const float ShoreFoamBrightness = 0.85f;  // Brightness of the shore foam where it is thickest [percent]

// The rich builds spread their shadow reads themselves. A packed map has no filtered read to spread.
#if RICH && !PACKED
#define SHADOW_SINGLE_TAP 1
#endif
#include "shadowreceive.hlsli"

struct PsIn
{
    float4 Diffuse  : COLOR0;
    float2 BaseUV   : TEXCOORD0;
    float2 EdgeUV   : TEXCOORD1;
    float3 WorldPos : TEXCOORD2;
#if RICH
    float Openness  : TEXCOORD3;
#endif
};

struct HexCells
{
    float3 weight;
    float norm;       // 1 / length of the weights, which keeps the blend's contrast
    float2 offset0;
    float2 offset1;
    float2 offset2;
    float2 turn0;     // cosine and sine of each cell's turn
    float2 turn1;
    float2 turn2;
};

float3 HexHash(float2 cell)
{
    float3 p = frac(float3(cell, cell.x + cell.y) * 0.1031f);
    p = frac(p + dot(p, p.yzx + 20.0f));
    p = frac(p + dot(p, p.yzx + 20.0f));
    return p;
}

// The half-angle tangent gives an exact cosine and sine without the cost of sincos.
float2 HexTurn(float random)
{
#if HEX_TURN
    float t = (random - 0.5f) * DepthMapping.z;
    return float2(1.0f - t * t, 2.0f * t) / (1.0f + t * t);
#else
    return float2(1.0f, 0.0f);
#endif
}

// The three hex cells around a world point, after Mikkelsen's hex-tiling.
HexCells FindHexCells(float2 world)
{
    // A plain half shear gives near-equilateral cells without a sqrt 3 constant, which ps_2_a has no room for.
    float2 st = world * Surface.y;
    float2 skewed = float2(st.x - 0.5f * st.y, st.y);
    float2 base = floor(skewed);
    float3 corner = float3(frac(skewed), 0.0f);
    corner.z = 1.0f - corner.x - corner.y;
    float s = step(0.0f, -corner.z);
    float s2 = 2.0f * s - 1.0f;

    float3 weight = pow(saturate(float3(-corner.z * s2, s - corner.y * s2, s - corner.x * s2)), Surface.z);
    weight /= dot(weight, 1.0f);

    HexCells cells;
    cells.weight = weight;
    // Shifted samples differ less as the shift shrinks, so the contrast correction shrinks with it.
    cells.norm = lerp(1.0f, rsqrt(dot(weight, weight)), Surface.w);
    float3 random0 = HexHash(base + float2(s, s));
    float3 random1 = HexHash(base + float2(s, 1.0f - s));
    float3 random2 = HexHash(base + float2(1.0f - s, s));
    cells.offset0 = random0.xy * Surface.w;
    cells.offset1 = random1.xy * Surface.w;
    cells.offset2 = random2.xy * Surface.w;
    cells.turn0 = HexTurn(random0.z);
    cells.turn1 = HexTurn(random1.z);
    cells.turn2 = HexTurn(random2.z);
    return cells;
}

// The offset jumps between cells, so the mip comes from the unshifted texcoords' gradients.
float4 HexSample(sampler2D map, HexCells cells, float2 uv, float2 dx, float2 dy, float4 mean)
{
    float4 sum = cells.weight.x * (tex2Dgrad(map, uv + cells.offset0, dx, dy) - mean);
    sum += cells.weight.y * (tex2Dgrad(map, uv + cells.offset1, dx, dy) - mean);
    sum += cells.weight.z * (tex2Dgrad(map, uv + cells.offset2, dx, dy) - mean);
    return mean + sum * cells.norm;
}

float2 Turn(float2 uv, float2 turn)
{
    return float2(dot(uv, float2(turn.x, -turn.y)), dot(uv, turn.yx));
}

// As HexSample, with each cell turning the pattern about its origin before the shared drift, so every cell flows one way.
// Turning keeps the gradients' lengths, which is all the isotropic filter's mip choice reads.
float4 HexSampleTurned(sampler2D map, HexCells cells, float2 uv, float2 drift, float2 dx, float2 dy, float4 mean)
{
    float4 sum = cells.weight.x * (tex2Dgrad(map, Turn(uv, cells.turn0) + cells.offset0 + drift, dx, dy) - mean);
    sum += cells.weight.y * (tex2Dgrad(map, Turn(uv, cells.turn1) + cells.offset1 + drift, dx, dy) - mean);
    sum += cells.weight.z * (tex2Dgrad(map, Turn(uv, cells.turn2) + cells.offset2 + drift, dx, dy) - mean);
    return mean + sum * cells.norm;
}

// A mip bias on a constant texcoord can read the top mip, so explicit gradients pick the last one.
float4 TextureMean(sampler2D map)
{
    return tex2Dgrad(map, float2(0.0f, 0.0f), float2(1.0f, 0.0f), float2(0.0f, 1.0f));
}

// The ps_2_a builds have no registers left for the averages, so they read them.
#if !RICH
#define WaveMean TextureMean(NormalMap)
#define FoamMean TextureMean(FoamTexture)
#endif

float2 WaveSlope(float2 uv)
{
    return tex2D(NormalMap, uv).rg * 2.0f - 1.0f;
}

float2 HexWaveSlope(HexCells cells, float2 uv, float2 dx, float2 dy, float4 mean)
{
    return HexSample(NormalMap, cells, uv, dx, dy, mean).rg * 2.0f - 1.0f;
}

#if RICH
// The wind waves at a world point: the surface's slope in xy and its height in z, 0 to 1.
// Each wave drags the point the next ones read, which sharpens the crests where waves meet.
// A wave shorter than a few pixels fades to its mean height, so nothing shimmers zoomed out.
// Two slow fields, a few of the longest wave's lengths across, shift each wave along its heading by its own mix
// of them, so the crests bend and the waves' crossings never line up in rows.
// The broad slope leans on the long waves, for the light inside the water.
// The sway leads back to the point of the still surface that the long waves have carried here.
float3 WindWaves(float2 at, float pixel, out float2 broad, out float2 sway)
{
    float4 fieldA = Waves[2 * WAVE_COUNT];
    float4 fieldB = Waves[2 * WAVE_COUNT + 1];
    float4 fieldSin;
    float4 fieldCos;
    sincos(float4(dot(at, fieldA.xy), dot(at, fieldA.zw), dot(at, fieldB.xy), dot(at, fieldB.zw)) + Waves[2 * WAVE_COUNT + 2], fieldSin, fieldCos);
    float2 field = fieldSin.xz + fieldSin.yw;
    float2 gradA = fieldCos.x * fieldA.xy + fieldCos.y * fieldA.zw;
    float2 gradB = fieldCos.z * fieldB.xy + fieldCos.w * fieldB.zw;
    float2 slope = 0.0f;
    float height = 0.0f;
    float share = LightWaveGain;
    float swayShare = 1.0f;
    broad = 0.0f;
    sway = 0.0f;
    [unroll] for (int i=0; i<WAVE_COUNT; i++)
    {
        float4 wave = Waves[2 * i];
        float4 rates = Waves[2 * i + 1];
        float s;
        float c;
        sincos(dot(wave.xy, at) + wave.z + dot(rates.zw, field), s, c);
        float crest = exp(s - 1.0f);
        float fade = saturate(1.43f - pixel * rates.x);
        float push = crest * c * fade;
        height += wave.w * lerp(0.466f, crest, fade);
        // The shift turns the crests, and the slope turns with them.
        float2 rise = (wave.xy + rates.z * gradA + rates.w * gradB) * (push * wave.w);
        slope += rise;
        broad += rise * share;
        share *= LightWaveFalloff;
        float2 drag = wave.xy * (push * rates.y);
        at -= drag;
        sway -= drag * swayShare;
        swayShare *= WaveSwayFalloff;
    }
    return float3(slope, height);
}

// The two fine ripple layers about their mean. They repeat too small and move too fast to show a pattern.
float2 FineRipples(float2 uv, float2 dx, float2 dy, float time, float4 mean)
{
    float2 slope = GlintRippleStrengthA * (tex2Dgrad(NormalMap, uv * GlintRippleSizeA + time * GlintRippleDriftA, dx * GlintRippleSizeA, dy * GlintRippleSizeA).rg * 2.0f - 1.0f);
    slope += GlintRippleStrengthB * (tex2Dgrad(NormalMap, uv * GlintRippleSizeB + time * GlintRippleDriftB, dx * GlintRippleSizeB, dy * GlintRippleSizeB).rg * 2.0f - 1.0f);
    return slope - (GlintRippleStrengthA + GlintRippleStrengthB) * (mean.rg * 2.0f - 1.0f);
}

// A highlight that widens and dims as the slope varies more within a pixel, so thin glints fade instead of flickering.
float Highlight(float facing, float power, float variance)
{
    float share = 1.0f / (1.0f + power * variance);
    return share * pow(saturate(facing), power * share);
}
#endif

// A world-space tilt as a screen offset, with the view's right along u and ahead up the screen.
float2 TiltOnScreen(float2 tilt, float2 ahead)
{
    return float2(tilt.x * ahead.y - tilt.y * ahead.x, -dot(tilt, ahead));
}

#if RICH && DEPTH_TEST
// 1 where the scene copy shows a model standing or swimming clear of the seabed, 0 where it shows the seabed or there is no depth.
// The surface point is the one the view passes through, and clip-space w tells how far past it the view ends.
float ClearOfSeabed(float stored, float3 surface, float surfaceInvW, float depth)
{
    float w = DepthMapping.y / (stored - DepthMapping.x);
    float3 seen = lerp(Camera.xyz, surface, w * surfaceInvW);
    float ground = dot(tex2Dlod(HeightTexture, float4(seen.xy * HeightMapping.xy + HeightMapping.zw, 0.0f, 0.0f)).rg, HeightDecode.xy);
    // A model is clear of the sway 2 units further up, or at the surface where the water is shallower than that.
    float shallow = max(saturate(depth / (SwayClearance + 2.0f)), 0.01f);
    return saturate(((seen.z - ground) / shallow - SwayClearance) * 0.5f) * step(0.5f, DepthMapping.x);
}
#endif

#if SWELL
float SwellLayer(float2 uv)
{
    return dot(tex2D(SwellMap, uv), SwellChannel) * 2.0f - 1.0f;
}

// The height the vertex shader lifts the water by at this world point.
float SwellHeight(float2 world)
{
    float2 uv = world * SwellShape.x;
    return (0.65f * SwellLayer(uv + SwellShape.zw) + 0.35f * SwellLayer(uv * 1.7f - SwellShape.wz * 1.3f)) * SwellShape.y;
}
#endif

#if RICH
#define SKY_BLUR SkyBlur
#endif
#include "skybox.hlsli"

float4 main(PsIn input) : COLOR
{
    float3 world = input.WorldPos;
    float4 worldPoint = float4(world, 1.0f);
    float time = Camera.w;
    float2 mapUV = world.xy * HeightMapping.xy + HeightMapping.zw;

#if RADIAL
    // Dividing by coverage undoes the premultiply, so filtering blends only covered levels.
    float4 mask = tex2D(WaterMask, mapUV);
    float maskLevel = dot(mask.rg, float2(255.0f * 256.0f / 16.0f, 255.0f / 16.0f)) / max(mask.a, 0.001f);
    clip(mask.a - 0.5f);
    clip(0.5f - abs(maskLevel - RadialPlane.x));
#endif

    // The height texture holds each terrain height as a high and a low byte.
    float2 heightBytes = tex2D(HeightTexture, mapUV).rg;
    float depth = max(world.z - dot(heightBytes, HeightDecode.xy), 0.0f);

    float3 toEye = normalize(Camera.xyz - world);
    HexCells cells = FindHexCells(world.xy);
    float2 waveUV = world.xy * HeightDecode.z;
    float2 waveDx = ddx(waveUV);
    float2 waveDy = ddy(waveUV);
    float4 waveMean = WaveMean;
#if RIVER
    // River UV gradients jump across uneven triangles, so the flow waves filter in world space.
    float2 riverSlope = tex2Dgrad(NormalMap, input.BaseUV * float2(1.0f, 2.0f), waveDx, waveDy).rg * 2.0f - 1.0f;
#endif
#if RICH
    float open = input.Openness;
    float waveGain = lerp(Enclosed.x, 1.0f, open);
    float2 groundDx = ddx(world.xy);
    float2 groundDy = ddy(world.xy);
    float pixelSquared = max(dot(groundDx, groundDx), dot(groundDy, groundDy));
    float2 broad;
    float2 sway;
    float3 waves = WindWaves(world.xy, sqrt(pixelSquared), broad, sway);
    // Waves calm towards the shore.
    float calm = waveGain * lerp(ShoreCalm, 1.0f, smoothstep(0.5f, ShoreCalmDepth, depth));
    float2 slope = -waves.xy * (WindShape.x * calm);
    // What floats on the water rides the waves, and a raised surface shows up the screen. The root keeps the sway as fast at every ShaderWaterWaveScale as at 450, and the limit keeps small, steep waves from folding the seabed's image over itself.
    float2 carried = (sway * (WaveSway * min(sqrt(450.0f * HeightDecode.z) * HeightDecode.w, 2.8f)) + toEye.xy * ((waves.z - 0.466f) * WindShape.x * WaveLift / max(toEye.z, 0.2f))) * (waveGain * saturate(depth / WaveSwayDepth));
    float2 rest = world.xy + carried;
    waveUV = rest * HeightDecode.z;
    // The flow's waves do not calm towards the shore, so the sparkles leave them out.
    float2 windSlope = slope;
#if RIVER
    slope += 0.4f * HeightDecode.w * waveGain * (riverSlope - (waveMean.rg * 2.0f - 1.0f));
#endif
    // Zoomed out, the fine ripples double in size each time a pixel covers twice the ground, fading between sizes,
    // so their detail never shrinks below a pixel and filters away.
    float waveOctave = max(0.5f * log2(pixelSquared * RichParams.x * RichParams.x), 0.0f);
    float waveZoom = exp2(-floor(waveOctave));
    float waveFade = frac(waveOctave);
    float2 fine = FineRipples(waveUV * waveZoom, waveDx * waveZoom, waveDy * waveZoom, time, waveMean);
    [branch] if (waveFade > 0.0f)
    {
        fine = lerp(fine, FineRipples(waveUV * (0.5f * waveZoom), waveDx * (0.5f * waveZoom), waveDy * (0.5f * waveZoom), time, waveMean), waveFade);
    }
    fine *= HeightDecode.w * calm;
    // Bending and swaying read the slopes at the size the wave texture gave them.
    float2 ripple = slope * WaveBend;
    float2 tilt = slope;
#else
    float2 rest = world.xy;
    float2 slope = HexWaveSlope(cells, waveUV + time * float2(0.031f, 0.017f), waveDx, waveDy, waveMean);
    // The fine, fast layer repeats too small and moves too quickly to show, so it skips the hex cells.
    slope += WaveSlope(waveUV * 2.7f + time * float2(-0.023f, 0.037f));
#if RIVER
    slope += riverSlope;
    slope *= 0.33f;
#else
    slope *= 0.5f;
#endif

    // Distortion follows the ripples about their average, so a lean in the normal map or the swell cannot slide whole images aside.
    float2 ripple = slope - (waveMean.rg * 2.0f - 1.0f);
    float2 tilt = slope * HeightDecode.w;
#endif
#if SWELL
    // Shading and crest foam shoal as the vertex shader does; adding the raw lift to the span undoes the lift already in depth.
    float swellGain = lerp(Enclosed.z, 1.0f, open);
    float swellHere = SwellHeight(world.xy) * swellGain;
    float shoal = saturate(depth / max(2.0f * SwellShape.y + swellHere, 0.001f));
    float2 swellSlope = float2(swellHere - SwellHeight(world.xy + float2(SwellStep.x, 0.0f)) * swellGain,
        swellHere - SwellHeight(world.xy + float2(0.0f, SwellStep.x)) * swellGain) * (shoal / SwellStep.x);
    swellHere *= shoal;
    tilt += swellSlope;
#endif
    float3 normal = normalize(float3(tilt, 1.0f));
#if RICH
    // The fine ripples tilt only the glint and the sparkles, so they never grain the reflections.
    float2 fineTilt = tilt + fine;
    float3 fineNormal = normalize(float3(fineTilt, 1.0f));
    float2 fineDx = ddx(fineTilt);
    float2 fineDy = ddy(fineTilt);
    float fineVariance = 0.125f * (dot(fineDx, fineDx) + dot(fineDy, fineDy));
#else
    float3 fineNormal = normal;
#endif

    float invW = 1.0f / dot(worldPoint, ScreenW);
    float2 screen = float2(dot(worldPoint, ScreenU), dot(worldPoint, ScreenV)) * invW;
    // Clip-space w grows along the view, so its world gradient points the camera ahead however it turns.
    float2 ahead = ScreenW.xy * rsqrt(max(dot(ScreenW.xy, ScreenW.xy), 1.0f / 255.0f));
#if RICH
    // The seabed's image sways with the surface it is seen through.
    float4 swayed = float4(rest, world.z, 1.0f);
    float swayedInvW = 1.0f / dot(swayed, ScreenW);
    float2 swayOnScreen = float2(dot(swayed, ScreenU), dot(swayed, ScreenV)) * swayedInvW - screen;
    // Neither picture reaches past the screen's edge, so the sway eases out over the last tenth of the screen.
    swayOnScreen *= saturate(10.0f * min(screen, 1.0f - screen));
    float2 bend = TiltOnScreen(ripple, ahead) * WaterParams.w * saturate(depth * RefractionDepthRate) + swayOnScreen;
    // The wind waves' slopes already carry the wave strength. The mirrored scene rides the sway in full from a distortion of 0.025 up, since a longer ride pulls it off the hulls.
    float2 mirrorShift = TiltOnScreen(ripple * (MirrorWobble * Planar.z), ahead) + swayOnScreen * (MirrorSway * saturate(40.0f * Planar.z));
    // Settled here because the radial builds have no registers left to carry its parts down to the reflection.
    float2 mirrorUV = screen + PlanarMap.xy + mirrorShift;
#else
    float2 bend = TiltOnScreen(ripple, ahead) * WaterParams.w * saturate(depth * RefractionDepthRate);
    float3 straight = tex2D(SceneTexture, screen).rgb;
    float3 bent = tex2D(SceneTexture, screen + bend).rgb;
#endif
#if RICH && DEPTH_TEST
    // Anything nearer than the swayed surface stands above the water, so the bent sample must not pull it in.
    float bentDepth = tex2Dlod(SceneDepth, float4(screen + bend, 0.0f, 0.0f)).r;
    float bendable = step(DepthMapping.x + DepthMapping.y * swayedInvW, bentDepth);
    // Models in the water keep their place, or a swimmer's body would sway away from the head above it.
    bendable *= 1.0f - ClearOfSeabed(bentDepth, swayed.xyz, swayedInvW, depth);
    bendable *= 1.0f - ClearOfSeabed(tex2Dlod(SceneDepth, float4(screen, 0.0f, 0.0f)).r, world, invW, depth);
    // The scene copy has mip levels for the murk, and these two read the full one.
    float3 straight = tex2Dlod(SceneTexture, float4(screen, 0.0f, 0.0f)).rgb;
    float3 bent = tex2Dlod(SceneTexture, float4(screen + bend, 0.0f, 0.0f)).rgb;
#else
    // A bent sample far from the straight one likely landed on something standing in or
    // over the water, which must not smear into it, so the straight sample is kept there.
    float3 delta = bent - straight;
    float bendable = saturate((0.15f - dot(delta, delta)) * 20.0f);
#if DEPTH_TEST
    // Anything nearer than the water surface stands above it, so the bent sample must not pull it in.
    bendable *= step(DepthMapping.x + DepthMapping.y * invW, tex2D(SceneDepth, screen + bend).r);
#endif
#endif
    float3 scene = lerp(straight, bent, bendable);

#if RICH
    // Sunlight scatters through the water, so a shadow in it blurs with depth and sways with the ripples.
    // The spots around the point average out.
    float2 shadowSway = ripple * (ShadowSway * RichParams.w);
    float shadowSpread = min(depth * ShadowBlurRate, ShadowBlurMax) * RichParams.w;
#if PACKED
#define SHADOW_SPOTS 4
    const float2 shadowTaps[SHADOW_SPOTS] = { float2(-0.7f, -0.7f), float2(0.7f, -0.7f), float2(-0.7f, 0.7f), float2(0.7f, 0.7f) };
#else
    // Each spot is one filtered read, so they always spread at least as wide as the other receivers' 3x3 reads blur.
    // No two share a row or a column, so an edge crosses them in even steps. Four spots leave a weave in the shadows of trees.
#define SHADOW_SPOTS 8
    float texelSpread = 1.17f * ShadowParams.w * ShadowParams.x / max(length(ShadowU.xyz), 0.00001f);
    shadowSpread = sqrt(shadowSpread * shadowSpread + texelSpread * texelSpread);
    const float2 shadowTaps[SHADOW_SPOTS] = { float2(-1.069f, -0.458f), float2(-0.764f, 0.458f), float2(-0.458f, -1.069f), float2(-0.153f, 1.069f),
        float2(0.153f, -0.153f), float2(0.458f, 0.764f), float2(0.764f, -0.764f), float2(1.069f, 0.153f) };
#endif
    float shadowSum = 0.0f;
    [unroll] for (int tap=0; tap<SHADOW_SPOTS; tap++)
    {
        float4 tapPoint = float4(world.xy + shadowTaps[tap] * shadowSpread + shadowSway, world.z, 1.0f);
        shadowSum += ShadowLit(float4(dot(tapPoint, ShadowU), dot(tapPoint, ShadowV), dot(tapPoint, ShadowZ), dot(tapPoint, ShadowW)));
    }
    float lit = lerp(1.0f, shadowSum * (1.0f / SHADOW_SPOTS), Absorption.w);
    // A shadow takes the sun's light away, not the sky's, so the reflections stay as bright as around it.
    float reflectLit = lerp(ShadowedReflection, 1.0f, max(lit, RichParams.z));
#else
    float4 shadowPos = float4(dot(worldPoint, ShadowU), dot(worldPoint, ShadowV), dot(worldPoint, ShadowZ), dot(worldPoint, ShadowW));
    float lit = lerp(1.0f, ShadowLit(shadowPos), Absorption.w);
    float reflectLit = lerp(ShadowedReflection, 1.0f, lit);
#endif
    float3 shade = lerp(ShadowColor.rgb, float3(1.0f, 1.0f, 1.0f), lit);

    float3 halfway = normalize(ToSun.xyz + toEye);
    float highlight = dot(fineNormal, halfway);
#if RICH
    float glint = (Highlight(highlight, ToSun.w, fineVariance) + GlintHaloStrength * Highlight(highlight, ToSun.w * GlintHaloWidth, fineVariance)) * lit;
    // A narrow second highlight sparkles on the ripples that lean away from the camera at one slope, so the specks cover the water in every view.
    // It reads the waves at full strength, so calm and rough water sparkle alike.
    float fullWaves = 1.0f / max(HeightDecode.w * calm, 0.01f);
    float2 across = -toEye.xy / max(length(toEye.xy), 0.0001f);
    float3 sparkleNormal = normalize(float3((windSlope + fine) * fullWaves, 1.0f));
    float3 sparkleFacing = normalize(float3(across * SparkleSteepness, 1.0f));
    float3 sparkle = SparkleColor.rgb * Highlight(dot(sparkleNormal, sparkleFacing), SparkleColor.w, fineVariance * fullWaves * fullWaves) * lit;
#else
    float glint = (pow(saturate(highlight), ToSun.w) + GlintHaloStrength * pow(saturate(highlight), ToSun.w * GlintHaloWidth)) * lit;
#endif

#if RICH
    // The length of the view through the water, longer than its depth at a slant.
    float path = depth / max(toEye.z, 0.2f);
    float murk = path * WaterParams.x * Enclosed.y;
    float murkCover = 1.0f;
    [branch] if (murk > 0.0f)
    {
#if !RIVER
        // Spots on the water around the point average out, bent as far as the seabed was. One where something stands above the water is left out.
        const float2 murkTaps[8] = { float2(0.955f, 0.296f), float2(0.242f, 0.460f), float2(-0.296f, 0.955f), float2(-0.460f, 0.242f),
            float2(-0.955f, -0.296f), float2(-0.242f, -0.460f), float2(0.296f, -0.955f), float2(0.460f, -0.242f) };
        float murkSpread = min(murk * MurkBlurRate, MurkBlurMax);
        // Each reads a mip level half as wide as the blur. Sharper reads would overlap the seabed's detail into a weave.
        float murkMip = max(0.5f * log2(0.25f * murkSpread * murkSpread / pixelSquared), 0.0f);
        float2 murkBend = bend * bendable;
        float4 murkSum = float4(tex2Dlod(SceneTexture, float4(screen + murkBend, 0.0f, murkMip)).rgb, 1.0f);
        [unroll] for (int spot=0; spot<8; spot++)
        {
            float4 spotPoint = float4(world.xy + murkTaps[spot] * murkSpread, world.z, 1.0f);
            float spotInvW = 1.0f / dot(spotPoint, ScreenW);
            float4 spotScreen = float4(float2(dot(spotPoint, ScreenU), dot(spotPoint, ScreenV)) * spotInvW + murkBend, 0.0f, murkMip);
            float below = step(DepthMapping.x + DepthMapping.y * spotInvW, tex2Dlod(SceneDepth, float4(spotScreen.xy, 0.0f, 0.0f)).r);
            murkSum += float4(tex2Dlod(SceneTexture, spotScreen).rgb, 1.0f) * below;
        }
        scene = murkSum.rgb / murkSum.a;
#endif
        // The patches follow the height of the wave texture's smoother waves, stretched wide.
        float silt = tex2Dlod(NormalMap, float4(world.xy * (1.0f / MurkPatchSizeA) + time * MurkPatchDriftA, 0.0f, 0.0f)).a
            + tex2Dlod(NormalMap, float4(float2(0.8f * world.x + 0.6f * world.y, 0.8f * world.y - 0.6f * world.x) * (1.0f / MurkPatchSizeB) + time * MurkPatchDriftB, 0.0f, 0.0f)).a;
        float haze = murk * MurkHaze * clamp(1.0f + (silt - 2.0f * waveMean.a) * MurkPatches, 0.25f, 2.0f);
        murkCover = exp(-haze * sqrt(haze));
    }

    float4 waterMean = WaterMean;
    // Divided by its own brightness the texture's average gives its hue alone; divided by 0.625 a darker texture darkens the water.
    float3 tint = lerp(1.0f, waterMean.rgb / max(lerp(dot(waterMean.rgb, 1.0f / 3.0f), 0.625f, WindShape.y), 0.01f), WaveShading.w);
    float3 mapColor = tint * input.Diffuse.rgb;
    float mapStrongest = max(max(mapColor.r, mapColor.g), max(mapColor.b, 0.001f));
    float mapCast = smoothstep(MapColorStart, MapColorFull, 1.0f - min(mapColor.r, min(mapColor.g, mapColor.b)) / mapStrongest);

    // Caustics lie on the seabed under the point the view enters the water, in two layers drifting apart.
    // Each reads about the map's mean, so they brighten and darken alike and filter away zoomed out.
    // A strongly coloured map tint colours their light too, as the shallows filter it too little.
    float2 bed = world.xy - toEye.xy * path + ripple * CausticSway;
    float caustic = 0.5f * (tex2D(NormalMap, bed * (1.0f / CausticSizeA) + time * CausticDriftA).b
        + tex2D(NormalMap, float2(0.8f * bed.x - 0.6f * bed.y, 0.6f * bed.x + 0.8f * bed.y) * (1.0f / CausticSizeB) + time * CausticDriftB).b);
    scene *= 1.0f + lerp(1.0f, mapColor / mapStrongest, mapCast) * ((caustic - waveMean.b) * DeepColor.w * saturate(depth * CausticFadeIn) * exp(-depth * CausticFadeOut) * lit);
#endif

#if RIVER
    float4 water = tex2D(WaterTexture, input.BaseUV);
#elif !RICH
    float4 water = saturate(HexSampleTurned(WaterTexture, cells, input.BaseUV, 0.0f, ddx(input.BaseUV), ddy(input.BaseUV), TextureMean(WaterTexture)));
#endif
#if RICH
    // The waves light the water as a matte surface would, relative to flat water.
    float3 broadNormal = normalize(float3(tilt + (waves.xy - broad) * (WindShape.x * calm), 1.0f));
    float relief = WaveShading.x * (clamp(dot(broadNormal, ToSun.xyz) / max(ToSun.z, 0.2f), 0.0f, 2.0f) - 1.0f);
    // Strong shading levels off, so no slope turns black.
    relief /= 1.0f + abs(relief);
    float waveLight = 1.0f + relief * ((relief > 0.0f) ? 1.0f : LightShadeDepth);
#if !RIVER
    float2 baseDx = ddx(input.BaseUV);
    float2 baseDy = ddy(input.BaseUV);
    float4 water = waterMean;
    [branch] if (RichParams.y > 0.0f)
    {
        water = saturate(HexSampleTurned(WaterTexture, cells, input.BaseUV + carried * (1.0f / 150.0f), 0.0f, baseDx, baseDy, waterMean));
    }
#endif
    // The pattern rides on the water colour as its ratio to the texture's average, so the average alone gives the plain colour.
    float3 pattern = lerp(1.0f, water.rgb / max(waterMean.rgb, 0.01f), RichParams.y);
    // The full depth rule runs the colours evenly from the waterline down to the map's deepest water.
    float deep = lerp(1.0f - exp(-depth * DeepColorRate), saturate(depth * WindShape.w), WindShape.z);
    // A strongly coloured map tint greys the two water colours, since no tint can turn their blue green or red.
    float3 shallowColor = lerp(ShallowColor.rgb, max(ShallowColor.r, max(ShallowColor.g, ShallowColor.b)), mapCast);
    float3 deepColor = lerp(DeepColor.rgb, max(DeepColor.r, max(DeepColor.g, DeepColor.b)), mapCast);
    float3 waterColor = lerp(shallowColor, deepColor, saturate(deep - relief * LightHueShift * deep)) * pattern;
    // Light passing through the tall crests shows the shallow colour in them.
    float crest = smoothstep(CrestGlowStart, CrestGlowFull, waves.z) * calm * (0.5f + CrestGlowSunward * saturate(-relief));
    float3 body = (waterColor * waveLight + shallowColor * (crest * WaveShading.y)) * mapColor * shade;
#else
    float3 body = water.rgb * input.Diffuse.rgb * shade;
#endif
#if RICH
    // Water lets its own hue through best, so the seabed and its caustics take the map's water colour.
    float3 keyHue = log(max(ShallowColor.rgb / max(max(ShallowColor.r, ShallowColor.g), max(ShallowColor.b, 0.001f)), 0.02f));
    float3 mapHue = log(max(mapColor / mapStrongest, 0.02f));
    // Map tints are paler than the colour keys, so a pale one filters as strongly as the unset turquoise.
    mapHue *= max(AbsorptionHue.r / min(min(mapHue.r, mapHue.g), min(mapHue.b, -0.2f)), 1.0f);
    float3 transmission = exp(-depth * WaterParams.x * (Absorption.rgb + AbsorptionTint * (AbsorptionHue - lerp(keyHue, mapHue, mapCast)))) * murkCover;
#else
    float3 transmission = exp(-depth * WaterParams.x * Absorption.rgb);
#endif
    float3 opacity = WaterParams.y * (1.0f - transmission);
    // The scene copy is already shrouded, so the shroud only darkens the water's own light.
    float3 shroud = tex2D(ShroudTexture, world.xy * ShroudMapping.xy + ShroudMapping.zw).rgb;
    float3 under = scene * (1.0f - opacity) + body * opacity * shroud;

    float facing = saturate(dot(normal, toEye));
#if RICH
    // A low exponent has slopes leaning away from a steep camera pick up more sky, which draws the waves.
    float fresnel = 0.02f + 0.98f * pow(1.0f - facing, ShallowColor.w);
#else
    float fresnel = 0.02f + 0.98f * pow(1.0f - facing, 5.0f);
#endif
    float3 sky = SkyboxColor(reflect(-toEye, normal));
#if RICH
    // Blue gaps between warm clouds would break the water into blotches, so the sky fades towards its average hue.
    const float3 luma = float3(0.299f, 0.587f, 0.114f);
    float3 skyHue = SkyMean.rgb;
    sky = lerp(skyHue * (dot(sky, luma) / max(dot(skyHue, luma), 0.01f)), sky, SkyColorKept);
    // A strong map tint colours the reflected sky too, or a blue sky would cover it. Blue and teal tints leave it alone, or low views would turn into one flat sheet.
    float skyCast = smoothstep(MapColorStart, MapColorFull, max(mapStrongest - mapColor.b, mapColor.r - mapColor.g) / mapStrongest);
    sky *= lerp(1.0f, mapColor / mapStrongest, skyCast);
#endif
    sky *= SkyTint.rgb * reflectLit;

    // Water off the mirror plane, as on other lakes or sloping rivers, keeps the skybox.
#if !RICH
    float2 mirrorUV = screen + PlanarMap.xy + TiltOnScreen(ripple * HeightDecode.w, ahead) * Planar.z;
#endif
    float4 mirror = tex2D(Reflection, mirrorUV);
    float onPlane = saturate(1.0f - max(abs(world.z - Planar.x) - PlanarMap.z, 0.0f) * Planar.y);
    float mirrored = mirror.a * onPlane;
    sky = lerp(sky, mirror.rgb * reflectLit, mirrored);

    // Some water colour always shows through.
    float reflection = min(fresnel * SkyTint.w + mirrored * PlanarMap.w, MaxReflection);

    // Land within reach counts as shallow, so walls and jetties rising out of deep water gather foam too.
    float2 reach = SunColor.w * HeightMapping.xy;
    float4 ground = float4(dot(tex2D(HeightTexture, mapUV + float2(reach.x, 0.0f)).rg, HeightDecode.xy),
        dot(tex2D(HeightTexture, mapUV - float2(reach.x, 0.0f)).rg, HeightDecode.xy),
        dot(tex2D(HeightTexture, mapUV + float2(0.0f, reach.y)).rg, HeightDecode.xy),
        dot(tex2D(HeightTexture, mapUV - float2(0.0f, reach.y)).rg, HeightDecode.xy));
    float shallowest = min(depth, max(world.z - max(max(ground.x, ground.y), max(ground.z, ground.w)), 0.0f));
    float foamMask = saturate(1.0f - shallowest * WaterParams.z);
    foamMask *= foamMask;
#if SWELL
    // A foam depth of 0 reaches the shader as 1 / 10000, and turns crest foam off with the rest.
    foamMask = max(foamMask, saturate((swellHere / max(SwellShape.y, 0.001f) - 0.35f) * 2.5f) * step(WaterParams.z, 1000.0f));
#endif
    // The water never reads the receiver's cloud switch in ShadowParams.z, so W3DWater puts the foam's world to texcoord scale there.
    // Past about two texels a pixel, each doubling of the ground a pixel covers doubles the foam, so its web stays readable from any height.
    float2 worldDx = ddx(world.xy);
    float2 worldDy = ddy(world.xy);
#if SWELL
    // Halving the log of the squared length skips a square root, which the radial build has no slot for.
    float octave = max(0.5f * log2(max(dot(worldDx, worldDx), dot(worldDy, worldDy)) * ShadowParams.z * ShadowParams.z) + 7.0f, 0.0f);
#else
    float octave = max(log2(sqrt(max(dot(worldDx, worldDx), dot(worldDy, worldDy))) * ShadowParams.z) + 7.0f, 0.0f);
#endif
    float fineScale = ShadowParams.z * exp2(-floor(octave));
    float coarseScale = fineScale * 0.5f;

    // Both sizes drift alike, so the coarse one becomes the next fine one without a jump.
#if RICH
    float2 foamShift = ripple * FoamSway + time * FoamDrift;
#else
    float2 foamShift = slope * FoamSway + time * FoamDrift;
#endif
    float4 foamMean = FoamMean;
    float foam = 0.0f;
#if RICH
    // Open water shows no foam between the whitecaps, so nothing is read there.
    // The slope along the wind is positive on the back of a wave, where the foam it shed lies.
    float breaking = smoothstep(WhitecapStart, WhitecapFull, waves.z + WhitecapTrail * WindShape.x * max(dot(waves.xy, WhitecapHeading), 0.0f))
        * saturate((depth - WhitecapMinDepth) / WhitecapDepthRange) * calm;
    float caps = 0.0f;
    bool foamy = foamMask > 0.0f || breaking > 0.0f;
    [branch] if (foamy)
#endif
    {
        foam = saturate(HexSample(FoamTexture, cells, rest * fineScale + foamShift, worldDx * fineScale, worldDy * fineScale, foamMean).r);
        float foamCoarse = saturate(HexSample(FoamTexture, cells, rest * coarseScale + foamShift, worldDx * coarseScale, worldDy * coarseScale, foamMean).r);
        foam = lerp(foam, foamCoarse, frac(octave));
#if RICH
        float bubbles = tex2Dgrad(FoamTexture, rest * (fineScale * WhitecapFineSize) - foamShift, worldDx * (fineScale * WhitecapFineSize), worldDy * (fineScale * WhitecapFineSize)).r;
        // The thin parts of the pattern wear away first, so a whitecap frays into lace instead of ending at an outline.
        caps = saturate(breaking * (0.3f + 1.2f * foam + bubbles) - WhitecapWear * (1.0f - breaking)) * WaveShading.z;
#endif
    }
#if RICH && !RIVER
    // Foam lines roll in to the shore, out of step along it, each with a sharp front and a tail thinning out behind.
    // A thin line of foam holds at the waterline and washes in and out. Two sizes of the foam pattern tear both into lace.
    float shoreFoam = 0.0f;
    [branch] if (ShoreFoam.x > 0.0f)
    {
        // The shift along the shore stays well under a cycle, or the lines would follow it and not the shore.
        float along = 0.15f * (sin(dot(world.xy, float2(0.013f, 0.021f))) + sin(dot(world.xy, float2(-0.009f, 0.017f))));
        float roll = frac(depth * ShoreFoam.y * ShoreFoamLines + time * ShoreFoam.z + along);
        float band = smoothstep(0.0f, 0.1f, roll) * pow(1.0f - roll, ShoreFoamTail) * smoothstep(0.0f, 1.0f, 1.1f - depth * ShoreFoam.y * 0.3f);
        // A flat seabed has no shore to roll in to, so the lines need the bed to rise across the foam's reach.
        float2 rise = float2(ground.x - ground.y, ground.z - ground.w);
        band *= saturate((dot(rise, rise) - 0.8f) * 0.12f);
        float wash = 0.5f + 0.5f * sin(time * ShoreWashSpeed + dot(world.xy, float2(0.045f, 0.031f)) + 2.0f * sin(dot(world.xy, float2(-0.019f, 0.037f))));
        float contact = saturate(1.1f - depth * ShoreContactRate / lerp(ShoreWashLow, 1.0f, wash));
        float amount = saturate(ShoreFoamLineStrength * band + ShoreContactStrength * contact);
        [branch] if (amount > 0.0f)
        {
            float2 laceUV = world.xy * ShadowParams.z;
            float2 laceDx = worldDx * ShadowParams.z;
            float2 laceDy = worldDy * ShadowParams.z;
            float2 laceTurned = float2(0.8f * laceUV.x + 0.6f * laceUV.y, 0.8f * laceUV.y - 0.6f * laceUV.x);
            float lace = tex2Dgrad(FoamTexture, laceUV * ShoreLaceSizeA + foamShift, laceDx * ShoreLaceSizeA, laceDy * ShoreLaceSizeA).r
                + tex2Dgrad(FoamTexture, laceTurned * ShoreLaceSizeB - foamShift, laceDx * ShoreLaceSizeB, laceDy * ShoreLaceSizeB).r;
            shoreFoam = amount * saturate(ShoreLaceDensity * lace - ShoreLaceFray * (1.0f - amount)) * ShoreFoamBrightness * ShoreFoam.x;
        }
    }
#endif
    foam *= foamMask * Planar.w;
#if RICH
    foam = max(foam, caps);
#endif

    // As the legacy soft water edge did, the surface fades out at the waterline instead of ending in a line.
    float edge = saturate(depth * Surface.x);
    reflection *= edge;
    glint *= edge;
#if RICH
    sparkle *= edge;
#endif
    // Foam gathers at the waterline, so it fades in much sooner, as 1 - (1 - edge)^4.
    float dry = 1.0f - edge;
    dry *= dry;
    foam *= 1.0f - dry * dry;
#if RICH && !RIVER
    // The band runs right up to the waterline, fading in over a quarter unit so the contact stays soft.
    foam = max(foam, shoreFoam * saturate(depth * 4.0f));
#endif

    float3 color = lerp(under, sky * shroud, reflection);
#if RICH
    // A strongly coloured water texture, such as lava, colours the foam as the map's tint does.
    float3 foamColor = input.Diffuse.rgb * lerp(1.0f, tint / max(max(tint.r, tint.g), tint.b), mapCast);
    color = lerp(color, shallowColor * mapColor * shade * shroud, breaking * WhitecapHaze * WaveShading.z);
    color += (SunColor.rgb * glint + sparkle + foamColor * shade * foam) * shroud;
#else
    color += (SunColor.rgb * glint + input.Diffuse.rgb * shade * foam) * shroud;
#endif

#if RIVER
    float coverage = water.a * tex2D(EdgeTexture, input.EdgeUV).a;
    color = lerp(straight, color, coverage);
#endif
    return float4(color, 1.0f);
}
