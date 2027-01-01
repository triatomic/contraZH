// Distance fog over the finished scene. It lies thickest on low ground, drifts in banks, brightens toward the sun and dims with the shroud.

sampler2D Scene : register(s0);
sampler2D SceneDepth : register(s1);
sampler2D Banks : register(s2);          // two unrelated tiling noises in red and green
sampler2D ShroudTexture : register(s3);

float4 ToWorld0 : register(c0);    // texel uv and stored depth to the world around the camera, one row each
float4 ToWorld1 : register(c1);
float4 ToWorld2 : register(c2);
float4 ToWorld3 : register(c3);
float4 Eye : register(c4);         // xyz = the camera, w = the map's usual ground height
float4 Fog : register(c5);         // x = start, y = inverse range, z = strength, w = 1 with a shroud bound
float4 FogColor : register(c6);    // w = how far the skybox walls stand from the camera
float4 SunGlow : register(c7);     // rgb = the sun's colour in the fog, w = the height of the skybox centre
float4 SunSide : register(c8);     // xy = toward the sun over the ground, zw = target size in pixels
float4 ShroudMap : register(c9);   // xy scale and zw offset from world xy to the shroud
float4 Drift : register(c10);      // how far the broad banks (xy) and the wisps (zw) have drifted

// The shader editor shows each constant below as a slider under its group's heading, with the comment as its help.

// Height
static const float HeightFade = 0.018f;   // How quickly fog thins above the map's usual ground height. Higher hugs the ground
static const float HighFog = 0.45f;       // How much of the fog is left on the highest ground and aircraft [percent]

// Banks
static const float BankScale = 0.0007f;   // Size of the drifting banks. Higher makes them smaller
static const float WispScale = 0.0031f;   // Size of the wisps inside the banks. Higher makes them smaller
static const float BankContrast = 0.35f;   // How uneven the banks make the fog. 0 is an even haze
static const float BankHeight = 45.0f;    // Height the banks float at, in world units, so they slide over the ground as the camera moves
static const float WispHeight = 15.0f;    // Height the wisps float at, in world units
static const float BankShading = 0.18f;   // How much brighter the thick banks are than the gaps between them. 0 is one flat colour

// Sun
static const float SunGlowAmount = 0.06f; // How much the fog takes on the sun's colour on the sun's side of the view
static const float ShadeSide = 0.7f;      // How bright the fog is on the side away from the sun [percent]
static const float SunnySide = 0.8f;      // How bright the fog is on the sun's side [percent]

float4 main(float2 uv : TEXCOORD0) : COLOR
{
    float4 scene = tex2D(Scene, uv);
    float stored = tex2D(SceneDepth, uv).r;
    float4 homogeneous = uv.x * ToWorld0 + uv.y * ToWorld1 + stored * ToWorld2 + ToWorld3;
    float3 toPixel = homogeneous.xyz / homogeneous.w;
    float distance = length(toPixel);
    float3 ray = toPixel / distance;
    float3 world = Eye.xyz + toPixel;

    // Each noise is read where the view ray crosses its height above the surface.
    float2 lift = ray.xy / min(ray.z, -0.25f);
    float banks = tex2D(Banks, (world.xy + lift * BankHeight) * BankScale - Drift.xy).r * 0.65f;
    banks += tex2D(Banks, (world.xy + lift * WispHeight) * WispScale - Drift.zw).g * 0.35f;
    // The sky stands past the map. It takes an even haze, and the black shroud out there does not hide it.
    float3 reach = abs(float3(toPixel.xy, world.z - SunGlow.w));
    float onMap = (max(max(reach.x, reach.y), reach.z) < FogColor.w);
    banks = lerp(0.5f, banks, onMap);
    float density = lerp(HighFog, 1.0f, exp2(-max(world.z - Eye.w, 0.0f) * HeightFade));
    density *= 1.0f + (banks - 0.5f) * BankContrast;

    float amount = saturate(max(distance - Fog.x, 0.0f) * Fog.y * density);
    amount = amount * amount * (3.0f - 2.0f * amount) * Fog.z;
    // Cleared depth is empty space, which stays as it is.
    amount *= (stored < 1.0f);

    float sunward = saturate(dot(ray.xy, SunSide.xy) * 0.5f + 0.5f);
    float shade = lerp(ShadeSide, SunnySide, sunward) * (1.0f + (banks - 0.5f) * BankShading);
    float3 color = saturate((FogColor.rgb + SunGlow.rgb * (sunward * sunward * SunGlowAmount)) * shade);
    color *= lerp(1.0f, tex2D(ShroudTexture, world.xy * ShroudMap.xy + ShroudMap.zw).rgb, Fog.w * onMap);

    // Half a step of noise keeps the long gradients from banding.
    float grain = frac(52.9829189f * frac(dot(floor(uv * SunSide.zw), float2(0.06711056f, 0.00583715f)))) - 0.5f;
    return float4(lerp(scene.rgb, color, amount) + grain * amount * (1.0f / 255.0f), scene.a);
}
