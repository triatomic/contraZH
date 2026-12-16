// Draws a ground marker that was painted to multiply the ground, colours on white, so that it keeps its own
// colours over water. White becomes clear and the strongest colours cover the water fully.
//
// TEXCOORD0 spans the decal. COLOR0 carries the tint.

sampler2D Marker : register(s0);

struct PsIn
{
    float4 Tint : COLOR0;
    float2 UV   : TEXCOORD0;
};

float4 main(PsIn input) : COLOR
{
    float3 marker = tex2D(Marker, input.UV).rgb * input.Tint.rgb;

    // The white in the colour is the share of the water that shows through.
    float white = min(marker.r, min(marker.g, marker.b));
    float alpha = 1.0f - white;
    return float4((marker - white) / max(alpha, 0.001f), alpha);
}
