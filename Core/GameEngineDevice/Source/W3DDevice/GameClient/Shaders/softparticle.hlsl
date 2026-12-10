// Draws a particle sprite fading out where it nears the surface behind it, so smoke and fire
// meet the ground and buildings without a hard line.
//
// The sprite keeps its fixed-function colour, texture times vertex colour. Its vertices are
// already in camera space, and stage 1 hands that position over as TEXCOORD1.
//
// SOFT turns the fade on. DEPTH picks the surface. 1 reads the scene's INTZ depth from stage 1,
// which covers everything drawn so far. 0 reads the terrain's height texture from stage 1, which
// covers only the ground.
//
// FLAME shades a sprite, beam or mesh as fire. A noise field on stage 2, fixed in the world and rising with
// time, warps the texture lookup, breaks up dim edges and makes the brightness flicker. Bright
// texels run to white at their own brightness and dim ones deepen toward their hue, so blue and
// green flames keep their colour.
//
// ELECTRIC shades a sprite or beam as electricity, after RA3's tesla shader. A noise field in the view
// plane jumps to a new place many times a second. It jitters the texture lookup, draws thin arcs
// along its middle contour and strobes the brightness. Arcs take the sprite's hue halfway to white.
//
// LASER shades a beam or streak as a laser. Stage 2 hands over the beam coordinates as TEXCOORD2,
// x from 0 to 1 across the beam and y along it in world units. A thin core in the beam's own hue,
// taken most of the way to white, runs along the axis and wavers in width. Noise slid along the
// beam sends pulses of brightness towards its far end, and the edges melt into glow.
//
// CRYO shades a beam, streak or sprite as ice, its colour pulled toward an ice tint at its own
// brightness. With BEAM it reads the beam coordinates as LASER does. A blue-white core runs along the
// axis, frost bands drift towards the far end and ice teeth cut into both edges. Without BEAM a field
// fixed in the world cracks the sprite's faint fringe into shards and twinkles glints across it.

#ifndef SOFT
#define SOFT 1
#endif
#ifndef FLAME
#define FLAME 0
#endif
#ifndef ELECTRIC
#define ELECTRIC 0
#endif
#ifndef LASER
#define LASER 0
#endif
#ifndef CRYO
#define CRYO 0
#endif
#ifndef BEAM
#define BEAM 0
#endif
#ifndef FLUID
#define FLUID 0
#endif
#ifndef TERRAIN
#define TERRAIN 0
#endif

sampler2D ParticleTexture : register(s0);
sampler2D SurfaceTexture  : register(s1);
sampler2D NoiseTexture    : register(s2);

#if SOFT && DEPTH
float4 ClipX       : register(c0);   // camera space to clip x, y and w, one row each
float4 ClipY       : register(c1);
float4 ClipW       : register(c2);
float4 ScreenMap   : register(c3);   // xy scale and zw offset from clip space to depth texture
float4 Linearize   : register(c4);   // projection terms that turn stored depth back into camera z
#elif SOFT
float4 WorldX      : register(c0);   // camera space to world x, y and z, one row each
float4 WorldY      : register(c1);
float4 WorldZ      : register(c2);
float4 HeightMap   : register(c3);   // xy scale and zw offset from world xy to height texture
float4 HeightDecode : register(c4);  // weights of the high and low height bytes
#endif
float4 Params      : register(c5);   // x = 1 / fade distance, y = 1 to fade colour too, z = 1 to fade towards white, w = sign of depth along the view
#if FLUID
float4 Fluid       : register(c6);   // x = flow travel, y = uv warp, z = world to noise scale, w = body contrast
float4 FluidWorldX : register(c7);
float4 FluidWorldY : register(c8);
float4 FluidWorldZ : register(c9);
float4 FluidShape  : register(c10);  // x = bubble brightness, y = world to bubble scale, z = edge breakup, w = glow
float4 FluidTime   : register(c11);  // x = bubble cycles elapsed
#elif FLAME
float4 Flame       : register(c6);   // x = noise rise so far, y = texture warp, z = world to noise scale, w = heat gain
float4 FlameWorldX : register(c7);   // camera space to world x, y and z, one row each
float4 FlameWorldY : register(c8);
float4 FlameWorldZ : register(c9);
float4 FlameShape  : register(c10);  // x = flicker swing, y = fringe breakup, z = the default camera's distance to the ground it looks at
float4 FlameClamp  : register(c11);  // xy = lowest and zw = highest warped uv, open where the texture tiles
#elif ELECTRIC
float4 Electric       : register(c6);   // xy = this jump's noise offset, z = camera space to noise scale, w = texture jitter
float4 ElectricShape  : register(c7);   // x = strobe swing, y = arc sharpness, z = half the arc brightness, w = depth where arcs start to widen
float4 ElectricClamp  : register(c8);   // xy = lowest and zw = highest jittered uv, open where the texture tiles
float4 ElectricStrobe : register(c9);   // x = 1 - half the strobe swing
#elif LASER
float4 Laser      : register(c6);   // x = pulse travel so far, y = world to noise scale, z = -3 / core width squared, w = core brightness
float4 LaserShape : register(c7);   // x = core waver, y = pulse swing
#elif CRYO && BEAM
float4 Cryo      : register(c6);   // x = frost travel so far, y = world to frost noise scale, z = -3 / core width squared, w = core brightness
float4 CryoShape : register(c7);   // x = frost whitening, y = twice the tooth depth, z = world to tooth scale, w = world to tooth spacing noise scale
float4 CryoTint  : register(c8);   // rgb = ice colour with its brightest channel at 1, a = how far the colour moves to it
#elif CRYO
float4 Cryo      : register(c6);   // xy = camera space to world-fixed view plane offset, zw = world to the two shard noise scales
float4 CryoShape : register(c7);   // xy = world to the glint and twinkle noise scales, zw = twinkle travel so far
float4 CryoTint  : register(c8);   // rgb = ice colour with its brightest channel at 1, a = how far the colour moves to it
float4 CryoGlint : register(c9);   // rgb = glint colour times brightness, a = shard depth
#endif

// The shader editor shows each constant below as a slider under its group's heading, with the comment as its help.

// Fluid flow
static const float FluidSideDrift = 0.3f;  // Sideways drift of the main flow layer as a share of its forward travel [percent]
static const float FluidFineScale = 1.7f;  // Repeats of the finer flow layer per repeat of the main one. Higher makes finer detail
static const float FluidSwirl = 0.4f;  // How far the main layer pushes the finer one about
static const float FluidFineDriftX = 0.7f;  // Speed of the finer layer against the main flow, as a share of the flow's travel
static const float FluidFineDriftY = 1.3f;  // Sideways speed of the finer layer, as a share of the flow's travel

// Fluid body
static const float FluidVeinSharpness = 12.0f;  // Higher makes the bright veins thinner
static const float FluidVeinBrightness = 0.6f;  // Brightness of the veins
static const float FluidBodyDark = 0.35f;  // Brightness of the liquid's darkest parts at full body contrast [percent]
static const float FluidBodySwing = 0.9f;  // How much brighter than that its brightest parts are
static const float FluidGlowFloor = 0.5f;  // Share of the glow that holds steady across the liquid [percent]
static const float FluidGlowVeins = 0.5f;  // Extra glow along the veins
static const float HotColorShare = 0.35f;  // Share of its own colour a hot spot of the liquid or a laser keeps. White takes the rest [rest HotWhiteShare]
static const float HotWhiteShare = 0.65f;  // The rest of 1 after HotColorShare

// Fluid bubbles
static const float BubbleRarity = 0.45f;  // Share of the cells that never hold a bubble [percent]
static const float BubbleStartSize = 0.06f;  // Radius of a bubble as it appears, as a share of its cell [percent]
static const float BubbleGrowth = 0.26f;  // How much that radius grows over the bubble's life
static const float BubbleRimSharpness = 35.0f;  // Higher makes a thinner bubble rim
static const float BubbleFillSharpness = 25.0f;  // Higher makes a harder edge on the dark inside of a bubble
static const float BubbleShade = 0.45f;  // How much a bubble darkens the liquid inside it [percent]

// Flame
static const float FlameFineScale = 1.7f;  // Repeats of the second flicker layer per repeat of the first. Higher makes finer flicker
static const float FlameFineRise = 1.3f;  // How much faster the second layer rises than the first
static const float FlameSolidity = 4.0f;  // Higher lets only a fainter fringe of the flame break up
static const float FlameWhiteStart = 0.5f;  // Brightness above which a flame starts turning white [percent]

// Electricity
static const float ArcFineScale = 2.0f;  // Repeats of the second arc layer per repeat of the first. Higher makes finer arcs

// Laser
static const float LaserEdgeSharpness = 4.0f;  // Higher narrows the soft fade at the beam's edges

// Ice beam
static const float IceToothSharpness = 12.0f;  // Higher makes the edges of the ice teeth harder
static const float FrostBandSharpness = 3.0f;  // Higher gives the frost bands harder edges and widens them
static const float FrostBandCut = 2.5f;  // Higher leaves fewer and narrower frost bands

// Ice sprite
static const float IceCrackSharpness = 6.0f;  // Higher makes thinner cracks
static const float IceShardSharpness = 16.0f;  // Higher makes harder edges on the shards
static const float IceGlintSharpness = 8.0f;  // Higher makes harder glints and more of them
static const float IceGlintCut = 5.6f;  // Higher leaves fewer and smaller glints
static const float IceTwinkleSharpness = 4.0f;  // Higher makes the glints snap on and off, and keeps them lit longer
static const float IceTwinkleCut = 2.0f;  // Higher keeps the glints dark for more of the time

struct PsIn
{
    float4 Diffuse   : COLOR0;
    float2 TexCoord  : TEXCOORD0;
    float3 Position  : TEXCOORD1;
#if LASER || (CRYO && BEAM)
    float2 Beam      : TEXCOORD2;
#endif
};

float4 main(PsIn input) : COLOR
{
    float4 position = float4(input.Position, 1.0f);

#if TERRAIN
    // Terrain triangles are culled against the unwarped footprint.
    clip(min(input.TexCoord, 1.0f - input.TexCoord));
#endif

#if FLUID
    float2 world = float2(dot(position, FluidWorldX), dot(position, FluidWorldY));
    float2 field = world * Fluid.z;
    float4 noiseA = tex2D(NoiseTexture, field - float2(Fluid.x, Fluid.x * FluidSideDrift));
    float4 noiseB = tex2D(NoiseTexture, field * FluidFineScale + (noiseA.rg - 0.5f) * FluidSwirl + float2(Fluid.x * FluidFineDriftX, -Fluid.x * FluidFineDriftY));
    float4 mask = tex2D(ParticleTexture, input.TexCoord);
    float2 uv = saturate(input.TexCoord + (noiseA.rg + noiseB.gr - 1.0f) * Fluid.y);
    float4 texel = tex2D(ParticleTexture, uv);
    float4 color = texel * input.Diffuse;

    // The unwarped mask keeps the liquid inside its particle footprint.
    float coverage = lerp(mask.a, 1.0f, Params.y);
    float footprint = max(mask.r, max(mask.g, mask.b)) * coverage;
    float keep = saturate(1.0f + (footprint - noiseB.b) * FluidShape.z * 4.0f);
    float vein = saturate(1.0f - abs(noiseA.b - noiseB.g) * FluidVeinSharpness);
    float body = lerp(1.0f, FluidBodyDark + noiseB.r * FluidBodySwing, Fluid.w);

    // Each world-fixed cell grows and fades one bubble at a different phase.
    float2 cells = world * FluidShape.y;
    float4 seed = tex2D(NoiseTexture, (floor(cells) * float2(17.0f, 29.0f) + 0.5f) / 64.0f);
    float phase = frac(FluidTime.x + seed.b);
    float2 local = frac(cells) - (0.35f + seed.rg * 0.3f);
    float radius = BubbleStartSize + phase * BubbleGrowth;
    float distance = length(local);
    float ring = saturate(1.0f - abs(distance - radius) * BubbleRimSharpness);
    float inside = saturate((radius - distance) * BubbleFillSharpness);
    float life = phase * (1.0f - phase) * 4.0f;
    float bubble = ring * life * step(BubbleRarity, seed.g) * FluidShape.x;

    float peak = max(color.r, max(color.g, color.b));
    float3 highlight = color.rgb * HotColorShare + peak * HotWhiteShare;
    color.rgb = color.rgb * body * (1.0f - inside * life * saturate(FluidShape.x) * BubbleShade);
    color.rgb += highlight * (vein * vein * FluidVeinBrightness + bubble);
    color.rgb += texel.rgb * input.Diffuse.rgb * FluidShape.w * (FluidGlowFloor + noiseA.g + vein * FluidGlowVeins);
    color.rgb *= footprint * lerp(1.0f, keep, Params.y);
    color.a = mask.a * input.Diffuse.a * keep;
#elif FLAME
    float3 flameWorld = float3(dot(position, FlameWorldX), dot(position, FlameWorldY), dot(position, FlameWorldZ));

    // Two upright slices through the field, so the pattern changes whichever way the camera faces.
    float4 noiseA = tex2D(NoiseTexture, float2(flameWorld.x, flameWorld.z) * Flame.z - float2(0.0f, Flame.x));
    float4 noiseB = tex2D(NoiseTexture, float2(flameWorld.y, flameWorld.z) * (Flame.z * FlameFineScale) - float2(0.0f, Flame.x * FlameFineRise));

    float2 uv = clamp(input.TexCoord + (noiseA.rg + noiseB.gr - 1.0f) * Flame.y, FlameClamp.xy, FlameClamp.zw);
    float4 texel = tex2D(ParticleTexture, uv);
    float4 color = texel * input.Diffuse;

    // Beyond the default camera's distance a flame is small on screen, so the breakup and deepening that
    // shape it up close ease off with depth, and it keeps the body and brightness that make it readable.
    float nearness = min(1.0f, FlameShape.z / max(input.Position.z * Params.w, 1.0f));

    // Adding ignores alpha, and additive systems often leave it at zero.
    float coverage = lerp(texel.a, 1.0f, Params.y);

    // Only the texture's faintest fringe breaks up, so particles dimming with age keep their size.
    float shape = max(texel.r, max(texel.g, texel.b)) * coverage;
    float keep = saturate(1.0f + (shape * FlameSolidity - noiseA.b - noiseB.b) * FlameShape.y * nearness);

    float peak = max(color.r, max(color.g, color.b));
    float heat = saturate((peak * lerp(input.Diffuse.a, 1.0f, Params.y) * coverage - FlameWhiteStart) * Flame.w);

    // Halfway to the squared colour, so dim parts redden without losing much light.
    float3 deep = lerp(color.rgb, color.rgb * (color.rgb + peak) / max(2.0f * peak, 0.001f), nearness);
    // Alpha blending breaks up through alpha alone, so its fringe does not darken twice.
    color.rgb = lerp(deep, peak.xxx, heat * heat) * (lerp(1.0f, keep, Params.y) * (1.0f + FlameShape.x * (noiseB.b - 0.5f)));
    color.a *= keep;
#elif ELECTRIC
    // The field lies in the view plane, so arcs keep their shape on ground-aligned sprites the pitched camera sees at a slant.
    float2 field = input.Position.xy * Electric.z + Electric.xy;
    float4 noiseA = tex2D(NoiseTexture, field);
    float4 noiseB = tex2D(NoiseTexture, field * ArcFineScale + Electric.yx);

    float2 uv = clamp(input.TexCoord + (noiseA.rg - 0.5f) * Electric.w, ElectricClamp.xy, ElectricClamp.zw);
    float4 texel = tex2D(ParticleTexture, uv);
    float4 color = texel * input.Diffuse;

    // Adding ignores alpha, and additive systems often leave it at zero.
    float coverage = lerp(texel.a, 1.0f, Params.y);

    // Beyond the default camera's distance arcs widen with depth, so they stay visible at the top of the screen and zoomed out.
    float depth = max(input.Position.z * Params.w, 1.0f);
    float sharpness = ElectricShape.y * min(1.0f, ElectricShape.w / depth);
    float2 arcs = saturate(1.0f - abs(float2(noiseA.b, noiseB.g) - 0.5f) * sharpness);
    arcs *= arcs;
    float arc = max(arcs.x, arcs.y);

    // The square root carries arcs out into the faint fringe, and they still fade with the particle.
    float peak = max(color.r, max(color.g, color.b));
    float3 hue = color.rgb / (peak + 0.001f);
    float reach = sqrt(peak * coverage);
    float strobe = ElectricShape.x * noiseB.b + ElectricStrobe.x;
    color.rgb = color.rgb * strobe + (hue + 1.0f) * (arc * reach * ElectricShape.z);
#elif LASER
    float side = input.Beam.x * 2.0f - 1.0f;
    float along = input.Beam.y * Laser.y;
    float4 noiseA = tex2D(NoiseTexture, float2(along - Laser.x, 0.25f));
    float4 noiseB = tex2D(NoiseTexture, float2(along * 2.3f - Laser.x * 1.5f, 0.75f));

    float4 texel = tex2D(ParticleTexture, input.TexCoord);
    float4 color = texel * input.Diffuse;

    // Adding ignores alpha, and additive systems often leave it at zero.
    float coverage = lerp(texel.a, 1.0f, Params.y);

    // Two fields at different speeds, so pulses swell and fade as they travel.
    float pulse = 1.0f + LaserShape.y * (noiseA.r + noiseB.g - 1.0f);
    float core = exp2(side * side * Laser.z * (1.0f + LaserShape.x * (noiseB.b - 0.5f)));

    // Most of the way to white at the beam's own brightness, so the core fades out with the beam.
    float peak = max(color.r, max(color.g, color.b));
    float3 hot = color.rgb * HotColorShare + peak * HotWhiteShare;
    float edge = saturate(LaserEdgeSharpness - LaserEdgeSharpness * abs(side));
    color.rgb = (color.rgb * edge + hot * (core * coverage * Laser.w)) * pulse;
    color.a *= edge;
#elif CRYO && BEAM
    float side = input.Beam.x * 2.0f - 1.0f;
    float along = input.Beam.y;
    float4 frost = tex2D(NoiseTexture, float2(along * Cryo.y - Cryo.x, 0.25f));
    float4 shard = tex2D(NoiseTexture, float2(along * CryoShape.w, 0.6f));

    float4 texel = tex2D(ParticleTexture, input.TexCoord);
    float4 color = texel * input.Diffuse;

    // Adding ignores alpha, and additive systems often leave it at zero.
    float coverage = lerp(texel.a, 1.0f, Params.y);

    // The tint keeps the beam's brightness and changes only its hue.
    float peak = max(color.r, max(color.g, color.b));
    float3 ice = lerp(color.rgb, CryoTint.rgb * peak, CryoTint.a);
    float3 hot = (ice + peak) * 0.5f;

    // Teeth of uneven pitch and depth, half a tooth apart on the two sides.
    float tooth = abs(frac(along * CryoShape.z + shard.r + step(0.0f, side) * 0.5f) * 2.0f - 1.0f);
    float edge = saturate((1.0f - CryoShape.y * tooth * shard.g - abs(side)) * IceToothSharpness);

    float band = saturate((frost.r + frost.g) * FrostBandSharpness - FrostBandCut);
    float core = exp2(side * side * Cryo.z);
    color.rgb = (lerp(ice, hot, band * CryoShape.x) + hot * (core * coverage * Cryo.w)) * edge;
    color.a *= edge;
#elif CRYO
    // Fixed in the world across the view plane, so the pattern holds still while the camera pans.
    float2 field = input.Position.xy + Cryo.xy;
    float4 shardA = tex2D(NoiseTexture, field * Cryo.z);
    float4 shardB = tex2D(NoiseTexture, field * Cryo.w);
    float4 glintA = tex2D(NoiseTexture, field * CryoShape.x);
    float4 glintB = tex2D(NoiseTexture, field * CryoShape.y + CryoShape.zw);

    float4 texel = tex2D(ParticleTexture, input.TexCoord);
    float4 color = texel * input.Diffuse;

    // Adding ignores alpha, and additive systems often leave it at zero.
    float coverage = lerp(texel.a, 1.0f, Params.y);

    // The tint keeps the sprite's brightness and changes only its hue.
    float peak = max(color.r, max(color.g, color.b));
    float3 ice = lerp(color.rgb, CryoTint.rgb * peak, CryoTint.a);

    // Cracks run where two fields cross and split the faint fringe into shards.
    float crack = saturate(1.0f - abs(shardA.b - shardB.r) * IceCrackSharpness);
    float shape = max(texel.r, max(texel.g, texel.b)) * coverage;
    float keep = saturate((shape - CryoGlint.a * crack) * IceShardSharpness + 1.0f);

    // Glints sit at the field's peaks and twinkle as a second field slides over them.
    float sites = saturate(glintA.g * IceGlintSharpness - IceGlintCut);
    float glint = sites * sites * saturate(glintB.b * IceTwinkleSharpness - IceTwinkleCut);
    float reach = sqrt(peak * coverage) * keep;

    // Alpha blending breaks up through alpha alone, so its fringe does not darken twice.
    color.rgb = ice * lerp(1.0f, keep, Params.y) + CryoGlint.rgb * (glint * reach);
    color.a *= keep;
#else
    float4 color = tex2D(ParticleTexture, input.TexCoord) * input.Diffuse;
#endif

#if SOFT
#if DEPTH
    float w = dot(position, ClipW);
    float2 ndc = float2(dot(position, ClipX), dot(position, ClipY)) / w;
    float stored = tex2D(SurfaceTexture, ndc * ScreenMap.xy + ScreenMap.zw).r;

    // Depth along the view for both, with the sign that makes further away larger.
    float sceneZ = (Linearize.x - stored * Linearize.y) / (stored * Linearize.z - Linearize.w);
    float gap = (sceneZ - input.Position.z) * Params.w;
#else
    float3 world = float3(dot(position, WorldX), dot(position, WorldY), dot(position, WorldZ));
    float2 heightBytes = tex2D(SurfaceTexture, world.xy * HeightMap.xy + HeightMap.zw).rg;
    float gap = world.z - dot(heightBytes, HeightDecode.xy);
#endif

    float fade = saturate(gap * Params.x);
    color.a *= fade;
    color.rgb *= lerp(1.0f, fade, Params.y);
    color.rgb = lerp(color.rgb, lerp(float3(1.0f, 1.0f, 1.0f), color.rgb, fade), Params.z);
#endif
    return color;
}
