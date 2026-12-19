// From Generals Modernized, Copyright 2026 Richard Louie Orilla
// (github.com/Shin-Aska/Command-and-Conquer-Generals-Modernized), GPL-3.0-or-later; see LICENSE.md.
#pragma once

// One plant generator for the terrain renderer and the standalone preview.
// Mesh sinks own the vertex format. The body and the outer leaves can use
// separate textures, buffers and draw budgets without changing the shoots.
#include "FoliagePlacement.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace FoliagePlacement {
namespace ShrubArt {
constexpr float Tau=6.2831853f;
constexpr int leafTile=25;
constexpr int maxShoots=9, bodyVertices=15, bodyIndices=36;
constexpr int leafVertices=6, leafIndices=12;
using Leaves::smooth;
inline float randomAt(int x,int y,int key) { return unit(hash(x,y,key)); }
inline float unitClamp(float x) { return (std::min)((std::max)(x,0.f),1.f); }

// A cutout for each folded leaf. Keep colour outside the outline so the
// generated mip levels have a clean edge when a leaf is only a few pixels.
inline void bakeLeaf(unsigned *pixels,int stride) {
    for (int y=0;y<256;++y) for (int x=0;x<256;++x) {
        const float t=unitClamp((y-7.f)/241.f);
        const float u=(x-127.5f)/127.5f;
        const float side=fabsf(u);
        const float vein=9*t-2.35f*side-.18f*sinf(12*t)+(u>0 ? .4f : 0.f);
        const float margin=.9f*powf((std::max)(0.f,sinf(.5f*Tau*t)),.73f)*(1.17f-.34f*t)
                           +.026f*sinf(Tau*vein*2);
        const float rib=1-smooth(side/(.06f-.04f*t));
        const float veins=1-smooth(fabsf(vein-roundf(vein))/.14f);
        const float grain=.12f*shrubNoise(x*.065f,y*.06f,313)+.08f*randomAt(x,y,483);
        const float c=unitClamp(.74f+grain+.08f*t+.12f*rib+.065f*veins-.06f*side);
        const unsigned a=(y>7 && y<248 && side<margin) ? 255 : 0;
        pixels[y*stride+x]=(a<<24)|(unsigned(255*c)<<16)|(unsigned(246*c)<<8)|unsigned(225*c);
    }
}

// The shaded inner leaves give the plant body even at tactical zoom. Give the
// exposed shoots their own stems and folded leaves, visible from any azimuth.
template<class Mesh, class Vec>
void spray(Mesh& mesh,Mesh& leaves,std::vector<unsigned>& leafStarts,Vec root,Vec out,float length,float height,float halfWidth,
           float twist,int tile,Vec tint,float phase,unsigned seed) {
    const Vec across{-out.y,out.x,0};
    const Vec normal=normalized(out+Vec{0,0,.78f});
    const float sun=unitClamp(.78f*normal.z-.55f*normal.x-.31f*normal.y);
    const auto shape=[&](float t) {
        return root+out*(length*t*(.52f+.48f*t))+Vec{0,0,height*t*(1.42f-.42f*t)};
    };
    const float bend=.31f*height+.13f*length;
    for (int row=0;row<3;++row) {
        const float t=row*.5f;
        const float v=row==0 ? .97f : row==1 ? .60f : .18f;
        const Vec mid=shape(t*.94f);
        for (int col=-1;col<=1;++col) {
            const float side=halfWidth*col;
            const Vec pos=mid+across*side+out*(side*twist*t)
                +Vec{0,0,t*(side*twist-.30f*fabsf(side))};
            const float light=(.63f+.40f*t+.10f*sun)*(1.f-.095f*abs(col)+.09f*col*twist);
            const unsigned n=unsigned(mesh.vertices.size());
            mesh.point(pos,tile,.5f+col*((seed&1) ? -.46f : .46f),v,tint*light,bend*t*t,phase);
            if (row && col>-1) mesh.quad(n-4,n-3,n,n-1);
        }
    }

    const bool dry=tile==ATLAS_SHRUB_SCRUB;
    const Vec bark{.26f,.19f,.095f};
    for (int segment=0;segment<3;++segment) {
        const float t=.38f+.31f*segment;
        const Vec side=across*(.026f*halfWidth*(1.45f-t));
        const unsigned n=unsigned(mesh.vertices.size());
        mesh.point(shape(t)-side,leafTile,.5f,.5f,bark,bend*t*t,phase);
        mesh.point(shape(t)+side,leafTile,.5f,.5f,bark,bend*t*t,phase);
        if (segment) mesh.quad(n-2,n-1,n+1,n);
    }
    const Vec leaf=dry ? Vec{.58f,.445f,.20f} : tile==ATLAS_SHRUB_BLOOM ? Vec{.66f,.55f,.80f} : Vec{.33f,.468f,.156f};
    for (int k=0;k<8;++k) {
        const auto roll=[&](int salt){return randomAt(int(seed&65535),k,salt);};
        const float t=.44f+.079f*k;
        const float angle=2.40f*k+6.28f*twist+.5f*roll(448);
        const float size=halfWidth*(.31f+.27f*roll(449))*(dry ? .71f : 1.f);
        const Vec dir=normalized(out*(.39f+cosf(angle))+across*sinf(angle)+Vec{0,0,roll(450)-.16f});
        const Vec side=normalized(Vec{-dir.y,dir.x,roll(451)-.5f})*(size*(.23f+.14f*roll(452)));
        const Vec light=leaf*((.75f+.44f*roll(453)+.16f*sun)*(.55f+.64f*t));
        leafStarts.push_back(unsigned(leaves.vertices.size()));
        std::swap(leafStarts.back(),leafStarts[hash(seed&65535,k,454)%leafStarts.size()]);
        for (int end=0;end<=1;++end) for (int edge=-1;edge<=1;++edge) {
            const Vec p=shape(t)+dir*(size*end)+side*float(edge)-Vec{0,0,.095f*size*abs(edge)};
            const float h=t+end*.045f;
            const float shade=(.71f+.55f*end)*(1.1f-.20f*abs(edge)+.09f*edge);
            leaves.point(p,leafTile,.5f+.5f*edge,float(end),light*shade,bend*h*h,phase);
        }
    }
}

// Reforged: lush (Foliage Quality's Ultra) turns about half the green bushes of a flowering patch,
// under a tenth of the ground in drifts some hundred units across, into lavender-like ones: at four
// in five of a fifth of the ground they read from the game's camera as purple specks everywhere.
// Its bushes also grow half again as large, so they read as thickets from the game's own camera height.
constexpr float bloomPatch=.72f, bloomShare=.5f, lushSize=1.5f;

template<class Mesh, class Vec, class Height>
void grow(Mesh& mesh,Mesh& leaves,std::vector<unsigned>& leafStarts,const ShrubSite& site,
          Vec origin,bool arid,Height ground,bool lush=false,bool barren=false) {
    const int tx=site.x,ty=site.y;
    const float wx=site.wx,wy=site.wy,tree=site.tree;
    const auto pick=[&](int key){ return site.pick(key); };
    // Ultra's scrub on sand and snow, with no grass under it: a green bush there read as misplaced
    const bool dry=barren || site.dry(arid);
    const bool bloom=lush && !dry && !arid && shrubNoise(wx/110,wy/110,627)>bloomPatch && pick(8)<bloomShare;
    const bool berries=!dry && !arid && !bloom && pick(2)<.11f;
    const float radius=site.radius()*(lush ? lushSize : 1.f);
    const float height=radius*(1.05f+.60f*pick(4))*(dry ? .88f : 1.f);
    const float phase=Tau*(wx*.94f+wy*.342f)/220;
    const float yaw=site.tuft.yaw*4;
    const float warmth=.55f*pick(5)+.45f*shrubNoise(wx/35,wy/35,625);
    const Vec tint=Vec{.86f+.24f*warmth,1.f+.09f*warmth,1.23f-.20f*warmth}
        *((.91f+.18f*pick(6))*(1-.10f*tree));
    const int shoots=dry ? 5 : 7+int(pick(7)*3);
    for (int k=0;k<shoots;++k) {
        const int seed=16+8*k;
        const float angle=yaw+2.399963f*k+.44f*pick(seed);
        const Vec dir{cosf(angle),sinf(angle),0};
        const float reach=(k<3 ? .14f : .52f)+.39f*pick(seed+1);
        const float h=height*(1.1f-.43f*reach)*(.81f+.33f*pick(seed+2));
        const float width=radius*(.45f+.26f*pick(seed+3));
        Vec p=origin+dir*(radius*.19f*reach);
        p.z=ground(p.x,p.y)-.22f;
        const int tile=dry ? ATLAS_SHRUB_SCRUB : bloom ? ATLAS_SHRUB_BLOOM :
            berries && k<2 ? ATLAS_SHRUB_BERRY : ATLAS_SHRUB_LEAFY;
        spray(mesh,leaves,leafStarts,p,dir,radius*reach,h,width,pick(seed+4)-.5f,tile,
              tint*(.91f+.19f*pick(seed+5)),phase+.28f*pick(seed+6),hash(tx,ty,seed+7));
    }
}

} // namespace ShrubArt
} // namespace FoliagePlacement
