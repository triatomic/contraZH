// The wind in a tree's leaves. Every pass that draws a tree moves its vertices through this one function,
// since a pass tests depth EQUAL against the base pass and the shadow map has to match both.
//
// flex = the mesh's x and y out from the trunk, as long as the travel per radian of bend, then flutter reach and phase lag
// wind = bend toward the world's x and y in radians, flutter strength, phase
// world0 and world1 = the first two rows of the tree's world matrix

// Close to the sine of each phase. The sine instruction rounds differently between shader models, which would part the depths.
float4 Wave(float4 phase)
{
    float4 turn = frac(phase * 0.1591549f + 0.5f) * 2.0f - 1.0f;
    return 4.0f * turn * (1.0f - abs(turn));
}

float3 BlowLeaves(float3 world, float4 world0, float4 world1, float4 flex, float4 wind)
{
    float phase = wind.w + flex.w;
    float4 waves = Wave(float4(phase, phase + 1.5707963f, phase * 2.0f + 1.3f, phase * 2.0f + 2.8707963f));

    float3 moved = world;
    float2 reach = float2(dot(world0.xy, flex.xy), dot(world1.xy, flex.xy));
    moved.xy += wind.xy * sqrt(dot(reach, reach));
    moved.z -= dot(wind.xy, reach);
    moved += float3(waves.x * 0.6f, waves.z * 0.6f, waves.y * 0.7f + waves.w * 0.3f) * (wind.z * flex.z);
    return moved;
}
