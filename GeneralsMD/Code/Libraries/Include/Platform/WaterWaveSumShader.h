/* The grid fill's wave sum, written once for the CPU and the water vertex shader. */
#pragma once
#include <cmath>
#include "Platform/WaterSurfaceModel.h"

// GPU sin and cos lose precision outside a turn; 6.28125 times a turn count below 65536 is exact in a float.
#define WATER_SUM_PHASE_CODE \
float waterPhase(float p) { \
    float turns=floor(p*0.15915494f+0.5f); \
    return (p-turns*6.28125f)-turns*0.0019353072f; \
}

#define WATER_SUM_RIVER_MODE(kx,ky,amplitude,omega,phase) { \
    float p=waterPhase(x*(kx)+y*(ky)-seconds*omega+phase); \
    float s=sin(p),c=cos(p); \
    value.x+=amplitude*(s+WATER_RIVER_CREST*s*c); \
    float derivative=amplitude*(c+WATER_RIVER_SLOPE*(c*c-s*s)); \
    value.y+=derivative*(kx); value.z+=derivative*(ky); }

#define WATER_SUM_OCEAN_MODE(kx,ky,amplitude,omega,phase) { \
    float p=waterPhase(px*(kx)+py*(ky)-seconds*omega+phase); \
    float s=sin(p),c=cos(p); \
    value.x+=amplitude*(s+WATER_OCEAN_CREST*s*c); \
    float derivative=amplitude*(c+WATER_OCEAN_CREST*(c*c-s*s)); \
    value.y+=derivative*((kx)*xx+(ky)*yx); value.z+=derivative*((kx)*xy+(ky)*yy); }

#define WATER_SUM_RIVER_CODE \
float3 waterSumRiver(float x,float y,float seconds) { \
    float3 value=float3(0.0f,0.0f,0.0f); \
    WATER_SURFACE_MODES(WATER_SUM_RIVER_MODE) \
    return value; \
}

#define WATER_SUM_OCEAN_CODE \
float3 waterSumOcean(float x,float y,float seconds) { \
    float q0=waterPhase(x*WATER_WARP0_KX+y*WATER_WARP0_KY-seconds*WATER_WARP0_OMEGA+WATER_WARP0_PHASE); \
    float q1=waterPhase(x*WATER_WARP1_KX+y*WATER_WARP1_KY-seconds*WATER_WARP1_OMEGA+WATER_WARP1_PHASE); \
    float s0=sin(q0),c0=cos(q0),s1=sin(q1),c1=cos(q1); \
    float px=x+WATER_WARP_X*s0,py=y+WATER_WARP_Y*s1; \
    float xx=1.0f+WATER_WARP_X*c0*WATER_WARP0_KX,xy=WATER_WARP_X*c0*WATER_WARP0_KY; \
    float yx=WATER_WARP_Y*c1*WATER_WARP1_KX,yy=1.0f+WATER_WARP_Y*c1*WATER_WARP1_KY; \
    float3 value=float3(0.0f,0.0f,0.0f); \
    WATER_OCEAN_MODES(WATER_SUM_OCEAN_MODE) \
    float envelope=WATER_ENVELOPE_BASE+WATER_ENVELOPE_DEPTH*s0*s1; \
    float ex=WATER_ENVELOPE_DEPTH*(c0*WATER_WARP0_KX*s1+s0*c1*WATER_WARP1_KX); \
    float ey=WATER_ENVELOPE_DEPTH*(c0*WATER_WARP0_KY*s1+s0*c1*WATER_WARP1_KY); \
    return float3(value.x*envelope,value.y*envelope+value.x*ex,value.z*envelope+value.x*ey); \
}

// offshore is {height,dx,dy}; the result is {height,dx,dy}.
#define WATER_SUM_GRID_CODE \
float3 waterGridWave(float x,float y,float seconds,float3 offshore,float windGain) { \
    float3 value; \
    if(offshore.x<=0.0f && offshore.y==0.0f && offshore.z==0.0f) value=waterSumRiver(x,y,seconds); \
    else if(offshore.x>=1.0f && offshore.y==0.0f && offshore.z==0.0f) value=waterSumOcean(x,y,seconds); \
    else { \
        float3 river=waterSumRiver(x,y,seconds),ocean=waterSumOcean(x,y,seconds); \
        float blend=offshore.x<0.0f?0.0f:(offshore.x>1.0f?1.0f:offshore.x); \
        float delta=ocean.x-river.x; \
        value=float3(river.x+delta*blend, \
            river.y+(ocean.y-river.y)*blend+delta*offshore.y, \
            river.z+(ocean.z-river.z)*blend+delta*offshore.z); \
    } \
    return float3(value.x*windGain,value.y*windGain,value.z*windGain); \
}

#define WATER_SUM_TEXT(...) #__VA_ARGS__
#define WATER_SUM_STRING(...) WATER_SUM_TEXT(__VA_ARGS__)

namespace WaterWaveSum {
using std::sin;
using std::cos;
using std::floor;
struct float3 {
    float x,y,z;
    float3() {}
    float3(float a,float b,float c) : x(a),y(b),z(c) {}
};
struct Kernel {
    WATER_SUM_PHASE_CODE
    WATER_SUM_RIVER_CODE
    WATER_SUM_OCEAN_CODE
    WATER_SUM_GRID_CODE
};
inline WaterSurfaceModel::Sample Evaluate(float x,float y,float seconds,
    const WaterSurfaceModel::Sample &offshore,float windGain) {
    const float3 value=Kernel().waterGridWave(x,y,seconds,float3(offshore.height,offshore.dx,offshore.dy),windGain);
    return {value.x,value.y,value.z};
}
// Separate literals keep each one under MSVC's length limit.
inline const char *ShaderSource() {
    return WATER_SUM_STRING(WATER_SUM_PHASE_CODE) "\n"
        WATER_SUM_STRING(WATER_SUM_RIVER_CODE) "\n"
        WATER_SUM_STRING(WATER_SUM_OCEAN_CODE) "\n"
        WATER_SUM_STRING(WATER_SUM_GRID_CODE) "\n";
}
}
