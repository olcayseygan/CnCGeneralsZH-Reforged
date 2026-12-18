// From Generals Modernized, Copyright 2026 Richard Louie Orilla
// (github.com/Shin-Aska/Command-and-Conquer-Generals-Modernized), GPL-3.0-or-later; see LICENSE.md.
#pragma once

// Mesh and impostor generation for 3D Grass. All randomness is local to the
// terrain site. No renderer state or simulation random stream is touched.
#include "FoliagePlacement.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace FoliagePlacement {
namespace GrassArt {
constexpr float Tau=6.2831853f;
using Pixel=unsigned;

struct Vec {
    float x, y, z;
    Vec operator*(float s) const { return {x*s, y*s, z*s}; }
    Vec operator+(Vec b) const { return {x+b.x, y+b.y, z+b.z}; }
    Vec operator-(Vec b) const { return {x-b.x, y-b.y, z-b.z}; }
};
inline Vec normalized(Vec a) {
    return a*(1.f/(std::max)(.00001f,sqrtf(a.x*a.x+a.y*a.y+a.z*a.z)));
}
inline float randomAt(int i,int j,int seed) { return unit(hash(i,j,seed)); }
inline float unitClamp(float x) { return (std::min)((std::max)(x,0.f),1.f); }
inline float smooth(float x) { x=unitClamp(x); return x*x*(3-2*x); }

struct Shape {
    float height,width,lean,density;
    Vec root,tip;
};
constexpr Shape styles[]={
    {}, // NO_BLADES
    {1.38f,1.75f,1.45f,.72f,{.09f,.165f,.055f},{.38f,.63f,.32f}}, // woodland
    {.56f,1.07f,.8f,1.14f,{.185f,.34f,.10f},{.59f,.81f,.36f}}, // turf
    {1.12f,.90f,1.1f,.95f,{.16f,.26f,.055f},{.59f,.71f,.25f}}, // flowers
    {2.04f,.83f,.64f,.92f,{.20f,.24f,.065f},{.78f,.78f,.34f}}, // tall field
    {1.23f,.86f,1.33f,.63f,{.40f,.26f,.09f},{.99f,.83f,.46f}}, // dry grass
};
static_assert(sizeof(styles)/sizeof(Shape)==DRY_GRASS+1);

struct Vertex { Vec p; float u,v; Vec light; };
struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<unsigned> indices;
    void quad(unsigned a,unsigned b,unsigned c,unsigned d) {
        indices.insert(indices.end(),{a,b,c,a,c,d});
    }
};

inline void flowerHead(Mesh& grass,Vec center,float radius,unsigned tint,float angle) {
    constexpr Vec petals[]={{1,.97f,.83f},{1,.73f,.13f},{.77f,.63f,.98f},{1,.96f,.89f}};
    const Vec color=petals[tint%4];
    const Vec u{cosf(angle),sinf(angle),.34f},v{-sinf(angle),cosf(angle),-.25f};
    const unsigned first=unsigned(grass.vertices.size());
    auto add=[&](Vec p,Vec c) { grass.vertices.push_back({p,0,0,c}); };
    add(center+Vec{0,0,radius*.18f},{1,.55f,.04f});
    for (int k=0;k<5;++k) {
        const float a=Tau*k/5;
        const Vec dir=u*cosf(a)+v*sinf(a), side=v*cosf(a)-u*sinf(a);
        const Vec rim=center+dir*(radius*.31f);
        add(rim,{1,.77f,.2f});
        add(center+dir*radius+side*(radius*.34f)+Vec{0,0,radius*.15f},color);
        add(center+dir*radius-side*(radius*.34f)+Vec{0,0,radius*.15f},color*.93f);
        const unsigned p=first+1+3*k,q=first+1+3*((k+1)%5);
        grass.indices.insert(grass.indices.end(),{first,p,q,p,p+1,p+2,p,p+1,q});
    }
}

inline void stalk(Mesh& grass,Vec base,Vec side,Vec head,bool flower,unsigned seed) {
    const Vec stem{.31f,.39f,.095f}, tip{.77f,.71f,.31f};
    unsigned k=unsigned(grass.vertices.size());
    grass.vertices.push_back({base-side,0,0,stem});
    grass.vertices.push_back({base+side,0,0,stem});
    grass.vertices.push_back({head+side*.55f,0,0,tip});
    grass.vertices.push_back({head-side*.55f,0,0,tip});
    grass.quad(k,k+1,k+2,k+3);
    if (flower) {
        flowerHead(grass,head,.32f+.19f*unit(seed),seed>>8,Tau*unit(seed));
    } else {
        const Vec axis=normalized(head-base), across=side*(2.4f+1.65f*unit(seed));
        const Vec middle=head+axis*.39f;
        const Vec straw{.96f,.84f,.51f};
        k+=4;
        grass.vertices.push_back({head,0,0,tip});
        grass.vertices.push_back({middle+across,0,0,straw});
        grass.vertices.push_back({head+axis*(.83f+.49f*unit(seed)),0,0,{1,.93f,.66f}});
        grass.vertices.push_back({middle-across,0,0,straw});
        grass.quad(k,k+1,k+2,k+3);
    }
}

// Reuse the real blade geometry for both the close mesh and the distant tuft textures.
inline void growClump(Mesh& grass,int kind,int i,int j,Vec anchor,float height,
               Vec rootColor,Vec tipColor,bool heads,float flowers,Vec sun={-.55f,-.31f,.78f}) {
    const auto& style=styles[kind];
    const float x=anchor.x, y=anchor.y, rootZ=anchor.z;
    const int count=5+(kind==DRY_GRASS ? 2 : 0);
    for (int k=0;k<count;++k) {
        const float a=Tau*(randomAt(i,j,36)+k*.382f+.10f*randomAt(i,j,41+k));
        const float c=cosf(a),s=sinf(a);
        const float h=height*(.50f+.68f*randomAt(i,j,51+k));
        const float r=.33f*randomAt(i,j,61+k),w=(.10f+.09f*randomAt(i,j,71+k))*style.width;
        const float lean=h*(.14f+.42f*randomAt(i,j,81+k))*style.lean;
        const Vec base{x+r*c,y+r*s,rootZ};
        const Vec side{-s*w,c*w,0};
        const float brightness=.80f+.34f*randomAt(i,j,91+k);
        const Vec root=rootColor*brightness,tip=tipColor*brightness;
        // Blades use no atlas. Their two free texture coordinates carry the
        // tilted blade's sun response and the weight of its tip highlight.
        const Vec normal=normalized({-c*h,-s*h,lean});
        const float facing=sun.x*normal.x+sun.y*normal.y+sun.z*normal.z-.26f;
        unsigned n=unsigned(grass.vertices.size());
        grass.vertices.push_back({base+side,facing,0,root});
        grass.vertices.push_back({base-side,facing,0,root});
        // Two bent blades give the clump its silhouette. Keep the rest
        // single triangles, including in the texture baked for the field.
        if ((kind==WOODLAND && k<2) || (kind==TALL_FIELD && randomAt(i,j,112+k)<.4f)) {
            const Vec mid=base+Vec{lean*c*.23f,lean*s*.23f,h*.66f};
            const Vec color=root*.31f+tip*.69f;
            grass.vertices.push_back({mid+side*.69f,facing,.48f,color});
            grass.vertices.push_back({mid-side*.69f,facing,.48f,color});
            grass.quad(n,n+1,n+3,n+2);
            n+=2;
        }
        grass.vertices.push_back({base+Vec{lean*c,lean*s,h},facing,1,tip});
        grass.indices.insert(grass.indices.end(),{n,n+1,n+2});
    }
    const bool flower=kind==FLOWERS;
    if (!heads || (!flower && kind!=TALL_FIELD && kind!=DRY_GRASS)) return;
    const float chance=flower ? (.035f+.45f*flowers) : (kind==TALL_FIELD ? .48f : .13f);
    if (randomAt(i,j,106)<chance) {
        const float angle=Tau*randomAt(i,j,107),c=cosf(angle),s=sinf(angle);
        const float h=height*(1.13f+.33f*randomAt(i,j,108));
        const Vec base{x,y,rootZ};
        stalk(grass,base,Vec{-s,c,0}*.047f,base+Vec{c*h*.2f,s*h*.2f,h},
              flower,hash(i,j,109));
    }
}

// Bake a few views of each grass type once. The empty pixels stay black,
// so ordinary mip generation averages premultiplied colour and coverage.
namespace Tufts {
constexpr int size=64,variants=8,layers=(DRY_GRASS+1)*variants;
constexpr float width=3.75f;

// One unused float per corner. The integer part holds X in 1/64 units,
// the fraction holds Y in [-4,4). Decoded by the grass vertex shader.
inline float packOffset(float dx,float dy) {
    return floorf(dx*64.f+.5f) + (.5f+dy*.125f);
}

inline float scale(int kind) { return kind==TALL_FIELD ? 1.87f : kind==FLOWERS || kind==DRY_GRASS ? 1.72f : 1.48f; }

inline std::vector<Pixel> bake(int layer) {
    const int kind=layer/variants;
    const auto& style=styles[kind];
    const float h=(kind==TURF ? 2.5f : 2.f)*style.height;
    Mesh mesh;
    for (int n=0;n<8;++n) {
        const int seed=layer*13+n;
        const auto value=[&](int salt){return randomAt(seed,layer,salt);};
        const float x=.36f*(n-3.5f)+.46f*(value(11)-.5f);
        // Stagger the roots and taper the outside stems. Even short turf
        // should form irregular patches rather than lines of equal height.
        const float base=h*(.50f*value(12)-.15f);
        const float stem=h*(.81f+.45f*value(13)-.15f*x*x);
        growClump(mesh,kind,seed,layer,{x,0,base},stem,
                  style.root*.82f+style.tip*.15f,style.tip,true,layer%variants>=variants/2 ? 1.f : 0.f);
    }

    // A small orthographic projection keeps the wind-blown tips and open
    // gaps between stems. It runs once when creating the atlas.
    for (auto& v:mesh.vertices) {
        v.p.x=(.5f+v.p.x/width)*size;
        v.p.y=(v.p.z+.26f*v.p.y)*size/(h*scale(kind));
        v.light=v.light*(1+.39f*v.u+.13f*v.v);
    }
    std::vector<Pixel> pixels(size*size);
    auto edge=[](Vec a,Vec b,float x,float y){return (x-a.x)*(b.y-a.y)-(y-a.y)*(b.x-a.x);};
    for (size_t i=0;i<mesh.indices.size();i+=3) {
        const auto& a=mesh.vertices[mesh.indices[i]];
        const auto& b=mesh.vertices[mesh.indices[i+1]];
        const auto& c=mesh.vertices[mesh.indices[i+2]];
        const float area=edge(a.p,b.p,c.p.x,c.p.y);
        if (fabsf(area)<.001f) continue;
        const int x0=(std::max)(0,int((std::min)({a.p.x,b.p.x,c.p.x})));
        const int x1=(std::min)(size-1,int((std::max)({a.p.x,b.p.x,c.p.x})));
        const int y0=(std::max)(0,int((std::min)({a.p.y,b.p.y,c.p.y})));
        const int y1=(std::min)(size-1,int((std::max)({a.p.y,b.p.y,c.p.y})));
        for (int y=y0;y<=y1;++y) for (int x=x0;x<=x1;++x) {
            const float u=edge(b.p,c.p,x+.5f,y+.5f)/area,v=edge(c.p,a.p,x+.5f,y+.5f)/area;
            if (u<0 || v<0 || u+v>1) continue;
            const Vec color=a.light*u+b.light*v+c.light*(1-u-v);
            const float coverage=smooth((std::min)({x,size-1-x,size-1-y,y})/16.f);
            auto channel=[&](float f){return unsigned(unitClamp(f)*coverage*255+.5f);};
            pixels[y*size+x]=channel(1)<<24|channel(color.x)<<16|channel(color.y)<<8|channel(color.z);
        }
    }
    return pixels;
}
}


} // namespace GrassArt
} // namespace FoliagePlacement
