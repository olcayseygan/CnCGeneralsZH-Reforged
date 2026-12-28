/* The Modern water grid's vertex when the vertex shader sums its waves (Vulkan only). */
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include "Platform/WaterWaveSumShader.h"

#define WATER_GRID_SURFACE_CODE \
struct WaterGridSurface { float3 position; float3 normal; float damping; float rest; }; \
WaterGridSurface waterGridPoint(float3 position,float damping,float offshore,float4 wave) { \
    float3 sum=float3(0.0f,0.0f,0.0f); \
    if(damping>0.0f) sum=waterGridWave(position.x,position.y,wave.x,float3(offshore,0.0f,0.0f),wave.y); \
    WaterGridSurface result; \
    result.position=float3(position.x,position.y,position.z+damping*sum.x); \
    result.normal=float3(0.0f,0.0f,1.0f); \
    if(wave.w>0.5f) { \
        float nx=-sum.y*damping,ny=-sum.z*damping; \
        float inverse=1.0f/sqrt(1.0f+nx*nx+ny*ny); \
        result.normal=float3(nx*inverse,ny*inverse,inverse); \
    } \
    result.damping=damping; \
    result.rest=position.z; \
    return result; \
}

#define WATER_GRID_MORPH_CODE \
float waterGridMix(float fine,float a,float b,float morph) { return fine+((a+b)*0.5f-fine)*morph; } \
float3 waterGridMix3(float3 fine,float3 a,float3 b,float morph) { \
    return float3(waterGridMix(fine.x,a.x,b.x,morph),waterGridMix(fine.y,a.y,b.y,morph),waterGridMix(fine.z,a.z,b.z,morph)); \
} \
WaterGridSurface waterGridVertex(float3 position,float3 offshore,float2 damping,float4 first,float4 second,float4 wave) { \
    WaterGridSurface result=waterGridPoint(position,damping.x,offshore.x,wave); \
    if(damping.y>0.5f && wave.z>0.0f) { \
        WaterGridSurface a=waterGridPoint(float3(first.x,first.y,first.z),first.w,offshore.y,wave); \
        WaterGridSurface b=waterGridPoint(float3(second.x,second.y,second.z),second.w,offshore.z,wave); \
        result.position=waterGridMix3(result.position,a.position,b.position,wave.z); \
        result.normal=waterGridMix3(result.normal,a.normal,b.normal,wave.z); \
        result.damping=waterGridMix(result.damping,a.damping,b.damping,wave.z); \
        result.rest=waterGridMix(result.rest,a.rest,b.rest,wave.z); \
    } \
    return result; \
}

namespace WaterGridWave {
struct Vertex {
    float x,y,z; // at rest
    float offshore,firstOffshore,secondOffshore;
    std::uint32_t diffuse;
    float u,v;
    float damping,coarse; // coarse is 1 on a vertex that morphs toward first and second
    float first[4],second[4]; // x, y, rest z, damping
};
static_assert(sizeof(Vertex)==76 && offsetof(Vertex,offshore)==12 && offsetof(Vertex,diffuse)==24
    && offsetof(Vertex,u)==28 && offsetof(Vertex,damping)==36 && offsetof(Vertex,first)==44
    && offsetof(Vertex,second)==60,"grid wave vertex packing");
// D3DFVF_XYZ|NORMAL|DIFFUSE|TEX4|TEXCOORDSIZE4(2)|TEXCOORDSIZE4(3)
constexpr unsigned Format=0x00A00452;
// The generated program is the CPU fill's own; WrapVertex adds the two wide sets.
constexpr unsigned FixedFormat=0x252;

struct Parameters { float seconds,windGain,morph,river; };

// The projected ocean keeps the CPU waves, and so does the clean field, whose edges are matched to them.
inline bool UsesVertexWaves(bool projected,bool river,bool cleanField,bool deviceAvailable) {
    return !projected && (river || !cleanField) && deviceAvailable;
}

struct DrawStats {
    unsigned waved=0,other=0,cpu=0;
    bool latched=false;
    std::string refusal;
    void Count(bool used) { ++(used?waved:other); }
    void CountCpu() { ++cpu; }
    void Refused(const std::string &why) { if(!latched) refusal=why; latched=true; }
    bool Latched() const { return latched; }
    std::string Report() const {
        std::string text="PosixDevice9:   drawn with the grid wave vertex program: "+std::to_string(waved)
            +"\nPosixDevice9:   Modern water grid draws with another vertex program: "+std::to_string(other)
            +"\nPosixDevice9:   Modern water patch draws with CPU-filled vertices (grid, river or projected): "
            +std::to_string(cpu)+"\n";
        if(latched) text+="PosixDevice9:   grid wave vertex program refused: "+refusal+"\n";
        return text;
    }
};

namespace Detail {
using std::sqrt;
using WaterWaveSum::float3;
struct float2 { float x,y; };
struct float4 { float x,y,z,w; };
struct Kernel : WaterWaveSum::Kernel {
    WATER_GRID_SURFACE_CODE
    WATER_GRID_MORPH_CODE
};
}
typedef Detail::Kernel::WaterGridSurface Surface;
inline Surface Shade(const Vertex &v,const Parameters &p) {
    return Detail::Kernel().waterGridVertex(Detail::float3(v.x,v.y,v.z),
        Detail::float3(v.offshore,v.firstOffshore,v.secondOffshore),{v.damping,v.coarse},
        {v.first[0],v.first[1],v.first[2],v.first[3]},{v.second[0],v.second[1],v.second[2],v.second[3]},
        {p.seconds,p.windGain,p.morph,p.river});
}

// Takes the Direct3D 11 text of a FixedFormat program; the caller retargets it.
inline bool WrapVertex(std::string &hlsl) {
    const std::string entry="Output main(Input input)",last="    float2 TexCoord1 : TEXCOORD1;\n";
    const size_t structure=hlsl.find("struct Input\n");
    if(structure==std::string::npos) return false;
    const size_t end=hlsl.find("};",structure),set=hlsl.find(last,structure),normal=hlsl.find("float3 Normal",structure);
    if(set==std::string::npos || set>end || normal==std::string::npos || normal>end
        || hlsl.find(entry)==std::string::npos) return false;
    hlsl.insert(set+last.size(),"    float4 TexCoord2 : TEXCOORD2;\n    float4 TexCoord3 : TEXCOORD3;\n");
    hlsl.replace(hlsl.find(entry),entry.size(),"Output waterFixedVertex(Input input)");
    hlsl+="cbuffer WaterGridWaveParameters : register(b1)\n{\n    float4 WaterGridWave;\n};\n";
    hlsl+=WaterWaveSum::ShaderSource();
    hlsl+=WATER_SUM_STRING(WATER_GRID_SURFACE_CODE) "\n" WATER_SUM_STRING(WATER_GRID_MORPH_CODE);
    hlsl+=R"HLSL(
Output main(Input input)
{
    WaterGridSurface surface=waterGridVertex(input.Position,input.Normal,input.TexCoord1,input.TexCoord2,input.TexCoord3,WaterGridWave);
    input.Position=surface.position;
    input.Normal=surface.normal;
    input.TexCoord1=float2(surface.damping,surface.rest);
    Output output=waterFixedVertex(input);
    // The ocean pixel program reads these as WaterFftSampling's wrapper writes them at zero FFT weight.
    if(WaterGridWave.w<0.5) {
        output.TexCoord2=surface.position.xy;
        output.Specular=float4(0,0,surface.position.z-surface.rest,1);
    }
    return output;
}
)HLSL";
    return true;
}
}

struct IDirect3DDevice9;
#ifndef _WIN32
bool PosixWaterGridWavesAvailable(IDirect3DDevice9 *);
// The draws in WaterGridWave::Format that follow use these; null ends them.
void PosixWaterGridWave(IDirect3DDevice9 *,const WaterGridWave::Parameters *);
// Makes the program and pipeline for the device's current state without drawing; false latches.
bool PosixWaterGridWaveReady(IDirect3DDevice9 *);
// The draws that follow are a water patch the CPU filled; they are only counted.
void PosixWaterCpuPatch(IDirect3DDevice9 *,bool);
#else
inline bool PosixWaterGridWavesAvailable(IDirect3DDevice9 *) { return false; }
inline void PosixWaterGridWave(IDirect3DDevice9 *,const WaterGridWave::Parameters *) {}
inline bool PosixWaterGridWaveReady(IDirect3DDevice9 *) { return false; }
inline void PosixWaterCpuPatch(IDirect3DDevice9 *,bool) {}
#endif
