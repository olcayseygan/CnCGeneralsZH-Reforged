// From Generals Modernized, Copyright 2026 Richard Louie Orilla
// (github.com/Shin-Aska/Command-and-Conquer-Generals-Modernized), GPL-3.0-or-later; see LICENSE.md.
#pragma once

// Shared by the tree batch and individual W3D trees. The two spatial waves
// are fixed to the resting mesh so neighbouring vertices move in clusters.
// xyz is a small displacement in world units, w is a time-independent tint.
static constexpr char LeafVertexShader[] = R"(
float4 leaf_cluster(float3 p, float seconds, float distanceToEye, float flex, float gust)
{
    float phase = dot(p.xy, float2(.036,.013)) + 2.6*sin(dot(p,float3(.17,-.095,.21)));
    float ripple = sin(seconds*8.7-phase);
    float twist = sin(seconds*13.6+phase*1.7);
    float3 movement = float3(.19*ripple+.045*twist,.068*ripple-.074*twist,.13*twist+.045*ripple);
    float detail = 1.0-smoothstep(145.0,500.0,distanceToEye);
    float tone = .65*sin(dot(p,float3(.161,-.23,.075))) + .35*sin(dot(p,float3(-.21,.08,.305)));
    return float4(movement*(detail*flex*gust),tone);
}
)";
