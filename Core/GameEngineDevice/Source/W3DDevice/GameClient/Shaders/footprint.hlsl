// Draws an object's collision footprint on the ground as a glowing hexagon. Two flat sides run along the
// footprint's length and two points close its ends, so a round footprint gives a regular hexagon.
//
// RING draws a circle in the same style instead, for a range, and a second circle of dots for another range.
//
// TEXCOORD0 spans the decal from 0 to 1 along the object's axes. COLOR0 carries the tint and opacity.

float4 Extent : register(c0);   // xy = decal size, z = 1 when the points lie along y, w = half width between the flat sides
float4 Shape  : register(c1);   // xy = outward normal of the slanted sides, z = distance to the points or the ring's radius, w = line half width
float4 Motion : register(c2);   // xy = sweep direction, z = 1 / inner glow reach, w = 1 / outer glow reach
float4 Glow   : register(c3);   // x = glow strength, y = half length of each of the two cuts
#if defined(RING)
float4 Dotted : register(c4);   // rgb = tint of the dotted ring, w = its radius
float4 Dots   : register(c5);   // x = dots per radian, y = distance between dot centres, z = dot radius
#endif

// The shader editor shows each constant below as a slider under its group's heading, with the comment as its help.

// Outline
static const float OutlineMinHalfWidth = 0.75f;  // Half the least width of the line in pixels, which it keeps when the camera pulls back

// Highlights
static const float HighlightSharpness = 12.0f;  // Higher makes the two highlights that travel around the line shorter
static const float HighlightWhiten = 0.6f;  // How far a highlight turns the line towards white [percent]
static const float LineRestBrightness = 0.65f;  // Brightness of the line away from a highlight. A highlight brings it to full [rest HighlightLift]
static const float HighlightLift = 0.35f;  // The rest of 1 after LineRestBrightness

struct PsIn
{
    float4 Tint : COLOR0;
    float2 UV   : TEXCOORD0;
};

float4 main(PsIn input) : COLOR
{
    float2 position = (input.UV - 0.5f) * Extent.xy;

    // The signed distance to the outline, negative inside it, and the distance along it from the nearest cut.
#if defined(RING)
    float edge = length(position) - Shape.z;
    float fromCut = abs(position.x);
#else
    // One quadrant stands for all four. Only the flat sides are cut.
    float2 quadrant = abs(lerp(position.xy, position.yx, Extent.z));
    float flatSide = quadrant.y - Extent.w;
    float slantSide = dot(quadrant - float2(Shape.z, 0.0f), Shape.xy);
    float edge = max(flatSide, slantSide);
    float fromCut = (flatSide > slantSide) ? quadrant.x : Shape.z;
    if (Glow.z == 2.0f)
    {
        float front = dot(float2(position.x - Shape.z, abs(position.y)), Shape.xy);
        float rear = -position.x - Glow.w;
        edge = max(flatSide, max(front, rear));
        fromCut = (flatSide > max(front, rear)) ? abs(position.x) : Shape.z;
    }
#endif

    // The line keeps a pixel and a half of width when the camera pulls back.
    float pixel = max(fwidth(edge), 0.0001f);
    float halfWidth = max(Shape.w, pixel * OutlineMinHalfWidth);
    float outline = saturate((halfWidth - abs(edge)) / pixel + 0.5f);

    // Two cuts open the outline around the middle of its sides, which leaves it as two brackets.
    float linked = saturate((fromCut - Glow.y) / pixel + 0.5f);
    outline *= linked;

    // The glow near the outline opens with it, and deeper inside it stays whole.
    float glow = (edge < 0.0f) ? exp(edge * Motion.z) : exp(-edge * Motion.w);
    glow *= max(linked, saturate(-edge * Motion.z));

    // Two highlights travel around the outline, opposite each other.
    float along = dot(normalize(position + 0.0001f), Motion.xy);
    float hot = pow(abs(along), HighlightSharpness);

    float alpha = saturate(outline * (LineRestBrightness + HighlightLift * hot) + glow * Glow.x * (1.0f + hot));
    float3 color = lerp(input.Tint.rgb, 1.0f, outline * hot * HighlightWhiten);

#if defined(RING)
    // Round dots sit on the second ring and take no glow.
    float dotEdge = length(position) - Dotted.w;
    float dotPixel = max(fwidth(dotEdge), 0.0001f);
    float fromDot = abs(frac(atan2(position.y, position.x + 0.0001f) * Dots.x) - 0.5f) * Dots.y;
    float dots = saturate((max(Dots.z, dotPixel) - length(float2(dotEdge, fromDot))) / dotPixel + 0.5f);
    float dotAlpha = dots * (LineRestBrightness + HighlightLift * hot);
    float3 dotColor = lerp(Dotted.rgb, 1.0f, dots * hot * HighlightWhiten);

    // The dots lie over the first ring.
    float under = alpha * (1.0f - dotAlpha);
    color = (color * under + dotColor * dotAlpha) / max(under + dotAlpha, 0.0001f);
    alpha = under + dotAlpha;
#endif

    return float4(color, alpha * input.Tint.a);
}
