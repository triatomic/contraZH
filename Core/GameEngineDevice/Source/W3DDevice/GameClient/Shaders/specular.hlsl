// Per-pixel specular highlight and bump shading, added over a mesh that has already drawn.
//
// The mesh keeps its fixed-function lighting and this pass adds a Blinn-Phong highlight
// on top. Fixed-function vertex processing hands the shader the camera-space normal and
// position through generated texcoords, so no vertex shader is needed. The mesh's own
// texture scales the highlight by its brightness, so bright metal shines and dark paint
// barely does.
//
// The pass blends one plus destination times source alpha. Alpha darkens what the mesh
// drew where a bump turns away from the sun, and colour adds the highlight and the light
// a bump turns towards it.
//
// SHADOWED picks whether the sun is taken out where its shadow falls, and PACKED the
// shadow map's depth format. Stages 0 to 3 hold the texture, normal, position and shadow
// map, contiguous because texcoord sets are handed out in stage order.
//
// BUMP picks the surface detail. 0 is none, 1 treats the texture's brightness as height,
// through the slope map W3DSlopeMap builds from it, and 2 reads a tangent-space normal map.
// Either map sits on stage 4 and is read with the mesh's own UVs. Both bumped
// variants build their frame from screen-space derivatives, because meshes carry no
// tangents, so they need ps_2_a.
//
// Every variant adds the texture's _emi glow mask from stage 5, unaffected by shadow and
// bumps. Meshes without one get zero intensity, so the empty stage adds nothing.
//
// LIGHTS adds the dynamic point lights, in camera space, in place of the fixed-function
// ones the mesh was drawn without. They need ps_2_a for their length.
//
// CLUSTERED takes every light from the frame's light grid in world space instead, for meshes
// instancemain3.vso draws with their world position. It needs ps_3_0 for the loop.
//
// RECEIVE also does the shadow receiver pass's work, so the mesh draws once less. The soft
// shadow and the cloud map scale alpha, which carries them exactly only while the map's
// shadow colour is grey, so W3DShaderManager uses it only then. It needs ps_2_a for the taps.

sampler2D MeshTexture : register(s0);

#if SHADOWED && !(LIGHTS && LIGHTS_ONLY)
sampler2D ShadowMap : register(s3);
#if !RECEIVE
// The pass only needs to know it is in shadow, and a soft edge would not fit ps_2_0.
#define SHADOW_SINGLE_TAP 1
#endif
#include "shadowreceive.hlsli"
#endif

#if RECEIVE
sampler2D CloudTexture : register(s6);
float4 CloudU : register(c26);   // camera space position onto the cloud map's u
float4 CloudV : register(c27);   // and onto its v
#endif

#if BUMP == 1
sampler2D SlopeMap : register(s4);
#elif BUMP == 2
sampler2D NormalMap : register(s4);
#endif

sampler2D EmissiveMap : register(s5);

#if LIGHTS && LIGHTS_ONLY
// The extra light passes use none of the sun's constants, so twelve lights fill c0 to c26 and the bumps move to c27.
// W3DShaderManager's SPECULAR_EXTRA_LIGHTS and SPECULAR_EXTRA_BUMP_REGISTER must match.
float4 ExtraBump : register(c27);   // x = height of full brightness, y = normal map strength, zw = the slope map's stored texel to height per uv
#define BUMP_HEIGHT ExtraBump.x
#define BUMP_NORMAL_STRENGTH ExtraBump.y
#define SLOPE_SCALE ExtraBump.zw
#define POINT_LIGHT_REGISTER c0
#define POINT_LIGHT_COUNT 12
#define POINT_LIGHT_NO_LITERALS 1
#include "pointlights.hlsli"
#else
float4 SunDirection : register(c1);   // camera space, towards the sun
float4 SunColor     : register(c2);   // sun colour times specular intensity
float4 Gloss        : register(c3);   // x = specular power, y = 1 for the debug view
float4 Bump         : register(c6);   // x = height of full brightness, y = normal map strength, z = ambient brightness
float4 SunDiffuse   : register(c5);   // sun colour the mesh was lit with
float4 TextureInfo  : register(c7);   // x = glow mask intensity, 0 without a mask; yz = the slope map's stored texel to height per uv; w = 1 where the cloud map shades
#define BUMP_HEIGHT Bump.x
#define BUMP_NORMAL_STRENGTH Bump.y
#define SLOPE_SCALE TextureInfo.yz

#if LIGHTS && CLUSTERED
// W3DShaderManager's SPECULAR_GPU_LIGHT_STAGE and SPECULAR_GPU_LIGHT_REGISTER must match.
#define GPU_LIGHTS_LIGHT_SAMPLER s8
#define GPU_LIGHTS_CELL_SAMPLER s9
#define GPU_LIGHTS_INDEX_SAMPLER s10
#define GPU_LIGHTS_REGISTER c28
#include "gpulights.hlsli"
float4 ViewToWorld[3] : register(c32);   // camera space directions to world space, one row each
#elif LIGHTS
// Eight fill c8 to c25, and fxc needs the rest for literals, so W3DShaderManager::MAX_UNIT_PIXEL_LIGHTS must match.
#define POINT_LIGHT_REGISTER c8
#define POINT_LIGHT_COUNT 8
#define POINT_LIGHT_NO_LITERALS 1
#include "pointlights.hlsli"
#endif
#endif

// The shader editor shows each constant below as a slider under its group's heading, with the comment as its help.

// Highlight
static const float HighlightFacingSharpness = 4.0f;  // How quickly the highlight comes in as a face turns towards the sun. Higher gives it a harder edge

struct PsIn
{
    float2 TexCoord  : TEXCOORD0;
    float3 Normal    : TEXCOORD1;
    float3 Position  : TEXCOORD2;
#if SHADOWED
    float4 ShadowPos : TEXCOORD3;
#endif
#if CLUSTERED
    float3 World     : TEXCOORD4;
#endif
};

#if LIGHTS && !LIGHTS_ONLY
float3 Lighting(PsIn input, float3 surface)
{
#if CLUSTERED
    return GpuLighting(input.World, float3(dot(surface, ViewToWorld[0].xyz), dot(surface, ViewToWorld[1].xyz), dot(surface, ViewToWorld[2].xyz)));
#else
    return PointLighting(input.Position, surface);
#endif
}
#endif

float Brightness(float3 color)
{
    return dot(color, float3(0.3f, 0.59f, 0.11f));
}

// Edge-on pixels can leave no bump direction, and those keep the smooth normal.
float3 NormalizeOr(float3 v, float3 fallback)
{
    return (dot(v, v) > 1e-20f) ? normalize(v) : fallback;
}

#if BUMP == 1

// Mikkelsen's surface gradient, with the height change per pixel from the slope map's change per uv.
float3 BumpNormal(float3 normal, float3 position, float2 uv)
{
    float3 dpdx = ddx(position);
    float3 dpdy = ddy(position);

    // The face's plane carries the gradient, since a vertex normal tilted past it would flip the bump along a line.
    float3 face = normalize(cross(dpdx, dpdy));
    float3 r1 = cross(dpdy, face);
    float3 r2 = cross(face, dpdx);
    float det = dot(dpdx, r1);

    float2 slope = (tex2D(SlopeMap, uv).rg - 128.0f / 255.0f) * SLOPE_SCALE;
    float dhdx = dot(slope, ddx(uv));
    float dhdy = dot(slope, ddy(uv));

    float3 gradient = (dhdx * r1 + dhdy * r2) * BUMP_HEIGHT;
    return NormalizeOr(det * normal - gradient, normal);
}

#elif BUMP == 2

// Schuler's cotangent frame. The face's own normal keeps the frame the right way round
// whatever the handedness of camera space, the UV layout and the vertex normals.
float3 BumpNormal(float3 normal, float3 position, float2 uv)
{
    float3 dpdx = ddx(position);
    float3 dpdy = ddy(position);
    float2 duvdx = ddx(uv);
    float2 duvdy = ddy(uv);

    float3 face = normalize(cross(dpdx, dpdy));
    float3 dpdyPerp = cross(dpdy, face);
    float3 dpdxPerp = cross(face, dpdx);
    float3 tangent = dpdyPerp * duvdx.x + dpdxPerp * duvdy.x;
    float3 bitangent = dpdyPerp * duvdx.y + dpdxPerp * duvdy.y;

    // Laid flat against the vertex normal, the frame tilts both ways alike on smoothed faces.
    tangent -= normal * dot(normal, tangent);
    bitangent -= normal * dot(normal, bitangent);
    float scale = rsqrt(max(max(dot(tangent, tangent), dot(bitangent, bitangent)), 1e-30f));

    float3 texel = tex2D(NormalMap, uv).xyz * 2.0f - 1.0f;
    texel.xy *= BUMP_NORMAL_STRENGTH;
    return NormalizeOr((tangent * texel.x + bitangent * texel.y) * scale + normal * texel.z, normal);
}

#endif

float4 main(PsIn input) : COLOR
{
    // A mesh without normals hands over zero, which must not light or bump anything.
    float normalLength = dot(input.Normal, input.Normal);
    float3 normal = input.Normal * rsqrt(max(normalLength, 1e-8f));

#if LIGHTS && LIGHTS_ONLY
#if BUMP
    float3 surface = (normalLength > 1e-6f) ? BumpNormal(normal, input.Position, input.TexCoord) : normal;
#else
    float3 surface = normal;
#endif
#if LIGHTS_DEBUG
    return float4(PointLighting(input.Position, surface), 1.0f);
#else
    return float4(tex2D(MeshTexture, input.TexCoord).rgb * PointLighting(input.Position, surface), 1.0f);
#endif
#else
    float3 toSun = SunDirection.xyz;
    float3 toEye = normalize(-input.Position);
    float3 halfway = normalize(toSun + toEye);

#if BUMP
    float3 surface = (normalLength > 1e-6f) ? BumpNormal(normal, input.Position, input.TexCoord) : normal;
#else
    float3 surface = normal;
#endif

    // Only faces turned towards the sun catch a highlight.
    float facing = saturate(dot(normal, toSun) * HighlightFacingSharpness);
    float highlight = pow(saturate(dot(surface, halfway)), Gloss.x) * facing;
    highlight *= (normalLength > 1e-6f) ? 1.0f : 0.0f;

    float3 texel = tex2D(MeshTexture, input.TexCoord).rgb;
    float brightness = Brightness(texel);
    highlight *= brightness * brightness;

#if SHADOWED
    float lit = ShadowLit(input.ShadowPos);
#else
    float lit = 1.0f;
#endif

#if RECEIVE
    float4 position = float4(input.Position, 1.0f);
    float clouds = lerp(1.0f, Brightness(tex2D(CloudTexture, float2(dot(position, CloudU), dot(position, CloudV))).rgb), TextureInfo.w);

    // A cloud that blocks the sun takes its highlight too.
    highlight *= lit * lerp(1.0f, clouds, ShadowParams.z);
#else
    highlight *= lit;
#endif

    float3 color = SunColor.rgb * highlight;
    float darken = 1.0f;

#if BUMP
    // The mesh was lit by its smooth normal. The bump's change to the sun's share
    // darkens by the ratio of the two where it turns away, and adds where it turns towards.
    float geometric = saturate(dot(normal, toSun));
    float change = (saturate(dot(surface, toSun)) - geometric) * lit;
    float sun = Brightness(SunDiffuse.rgb);
    float before = Bump.z + sun * geometric * lit;
    darken = saturate(1.0f + sun * min(change, 0.0f) / max(before, 0.05f));
    color += texel * SunDiffuse.rgb * max(change, 0.0f);
#endif

#if LIGHTS && LIGHTS_DEBUG
    // Zero alpha clears what the mesh drew, since the pass blends one plus destination times source alpha.
    return float4(Lighting(input, surface), 0.0f);
#elif LIGHTS
    color += texel * Lighting(input, surface);
#endif

    color += tex2D(EmissiveMap, input.TexCoord).rgb * TextureInfo.x;

#if RECEIVE
    darken *= Brightness(CloudShadowFactor(lit, clouds.xxx));
#endif

    // The debug view tints everything the pass covers faintly and shows the highlight 8x.
    float3 debugColor = float3(1.0f, 0.0f, 1.0f) * (0.15f + highlight * 8.0f);
    return float4(lerp(color, debugColor, Gloss.y), darken);
#endif
}
