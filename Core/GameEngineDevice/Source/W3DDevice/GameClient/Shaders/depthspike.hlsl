// Depth spike for GPU lighting, drawn in place of an instanced mesh's later passes under CONTRA_DEPTHSPIKE.
// Every pixel that passes the depth EQUAL test turns green, so a pixel left in its own colour shows the
// pass reaching another depth than the base pass did.

float4 main() : COLOR
{
    // The passes blend one plus destination times source alpha, so zero alpha replaces what the mesh drew.
    return float4(0.0f, 1.0f, 0.0f, 0.0f);
}
