// Draws a ground marker that was painted to multiply the ground, colours on white, so that it keeps its own
// colours over water. White becomes clear, and the rest is as bright as the scene under it, as a multiply would be.
//
// TEXCOORD0 spans the decal and TEXCOORD1 is the clip position. COLOR0 carries the tint.

sampler2D Marker : register(s0);
sampler2D Scene  : register(s1);   // the scene under the marker

float4 ScreenMap : register(c0);   // xy scale and zw offset from clip space to scene uv

struct PsIn
{
    float4 Tint : COLOR0;
    float2 UV   : TEXCOORD0;
    float4 Clip : TEXCOORD1;
};

float4 main(PsIn input) : COLOR
{
    float3 marker = tex2D(Marker, input.UV).rgb * input.Tint.rgb;
    float3 scene = tex2D(Scene, input.Clip.xy / input.Clip.w * ScreenMap.xy + ScreenMap.zw).rgb;
    float brightness = dot(scene, float3(0.299f, 0.587f, 0.114f));

    // The white in the colour is the share of the scene that shows through.
    float white = min(marker.r, min(marker.g, marker.b));
    float alpha = 1.0f - white;
    return float4((marker - white) / max(alpha, 0.001f) * brightness, alpha);
}
