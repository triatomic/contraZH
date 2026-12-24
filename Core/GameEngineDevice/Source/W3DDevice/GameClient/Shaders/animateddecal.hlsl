// Draws a radius decal that moves. The part outside a still centre turns, and a sweep circles the decal,
// brightens the texture's lines as it passes and sends ripples out from the middle.
//
// TEXCOORD0 spans the decal from 0 to 1. COLOR0 carries the tint and opacity.

sampler2D Decal : register(s0);

float4 Turn   : register(c0);   // xy = cosine and sine of the turn, z = radius of the still centre, w = 1 for an additive decal
float4 Sweep  : register(c1);   // xy = direction of the sweep's leading edge, z = 1 when there is a sweep, w = its radius
float4 Motion : register(c2);   // xy = how far out the two ripples are from 0 to 1, z = -1 when the sweep runs backwards

// The shader editor shows each constant below as a slider under its group's heading, with the comment as its help.

// Sweep
static const float SweepStrength = 0.42f;  // Opacity of the sweep at its leading edge
static const float SweepLength = 0.28f;  // How much of a turn the sweep's fading trail covers, half a turn at most
static const float LineRestBrightness = 0.72f;  // Opacity of the texture's lines away from the sweep
static const float LineWhiten = 0.75f;  // How far the sweep turns the lines towards white as it passes [percent]

// Ripples
static const float RippleStrength = 0.55f;  // Opacity of a ripple as it leaves the middle
static const float RippleHalfWidth = 0.012f;  // Half the width of a ripple, as a share of the decal's radius

struct PsIn
{
    float4 Tint : COLOR0;
    float2 UV   : TEXCOORD0;
};

float ripple(float radius, float phase, float pixel)
{
    float halfWidth = max(RippleHalfWidth, pixel * 0.5f);
    float ring = saturate((halfWidth - abs(radius - phase * Sweep.w)) / pixel + 0.5f);
    return ring * RippleStrength * (1.0f - phase);
}

float4 main(PsIn input) : COLOR
{
    float2 position = input.UV * 2.0f - 1.0f;
    float radius = length(position);
    float pixel = max(fwidth(radius), 0.0001f);

    float2 turned = float2(dot(position, Turn.xy), dot(position, float2(-Turn.y, Turn.x)));
    float outside = saturate((radius - Turn.z) / pixel + 0.5f);

    // Past its edge the texture repeats its last texels, which would sweep around as lines where they are not clear.
    float inPicture = step(max(abs(turned.x), abs(turned.y)), 1.0f);
    float4 decal = lerp(tex2D(Decal, input.UV), tex2D(Decal, turned * 0.5f + 0.5f) * inPicture, outside);

    // How much of a turn this pixel lies behind the leading edge, negative ahead of it.
    float along = dot(position, Sweep.xy);
    float across = Sweep.x * position.y - Sweep.y * position.x;
    float behind = -Motion.z * atan2(across, along + 0.00001f) / 6.2831853f;
    float trail = saturate(behind * 6.2831853f * radius / pixel + 0.5f) * saturate(1.0f - max(behind, 0.0f) / SweepLength) * Sweep.z;

    float inside = saturate((Sweep.w - radius) / pixel + 0.5f);
    float ripples = max(ripple(radius, Motion.x, pixel), ripple(radius, Motion.y, pixel));
    float fill = 1.0f - (1.0f - trail * SweepStrength) * (1.0f - ripples * Sweep.z);
    fill *= inside;

    // An additive decal's tint is already dimmed by its opacity, so its brightest channel stands for white.
    float white = lerp(1.0f, max(input.Tint.r, max(input.Tint.g, input.Tint.b)), Turn.w);
    float3 lineColor = decal.rgb * lerp(input.Tint.rgb, white, trail * LineWhiten);
    float lineStrength = lerp(1.0f, lerp(LineRestBrightness, 1.0f, trail), Sweep.z);

    float lineAlpha = decal.a * lineStrength;
    float under = fill * (1.0f - lineAlpha);
    float alpha = lineAlpha + under;
    float3 blended = (lineColor * lineAlpha + input.Tint.rgb * under) / max(alpha, 0.0001f);
    float3 added = lineColor * lineStrength + input.Tint.rgb * fill;

    return float4(lerp(blended, added, Turn.w), alpha * input.Tint.a);
}
