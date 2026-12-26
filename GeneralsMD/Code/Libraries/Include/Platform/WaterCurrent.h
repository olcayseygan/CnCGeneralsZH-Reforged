/* Copyright 2026. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

/** The current of a map's flat water, worked out from its wet bed alone. Most of the retail maps' big rivers are
	plain water areas that no author marked as a river, so nothing says which way they run. This takes each body of
	water that leaves the map through a river's mouth, lets water in at its upper end and out at the others, and
	solves the steady flow no bank lets through (Laplace's equation for the potential). The current then speeds up
	in narrows, parts round islands and dies in side ponds by itself. Seas, bays and closed lakes stay still.
	Drawing only: nothing here reaches the simulation. */
namespace WaterCurrent {
constexpr int SeaOpening=60;			// cells of the map's rim from which on an opening is a sea, which rivers run into
constexpr int LeastOpening=3;			// cells
constexpr size_t LeastBody=100;			// cells; a puddle has no current worth solving
constexpr float LeastSlimness=4.0f;		// length against mean width that makes a one-mouthed body a river, not a bay
constexpr float Spring=0.95f;			// of the way to a one-mouthed river's far end, where its water comes up
constexpr float TypicalSpeed=25.0f;		// world units a second where most of a river's water moves
constexpr float FastestRatio=2.0f;		// a narrow runs at most this much faster
constexpr float SlowestRatio=0.04f;		// a side arm slower than this stands still
constexpr int MostSteps=4000;			// of the conjugate gradient; a river 500 cells long takes about a thousand
constexpr double Tolerance=1e-10;		// of the squared residual against the first one

struct Vector { float x,y; };
struct Field {
	int width=0,height=0;				// the playable cells
	std::vector<Vector> velocity;		// world units a second, zero where the water stands
};

namespace Detail {
using Cells=std::vector<int>;

/** Visits the cells of a body in steps from start; steps holds -1 for a cell not reached. Returns them in order. */
inline Cells Walk(const std::vector<uint8_t> &wet,int width,int height,const Cells &start,std::vector<int> &steps) {
	Cells queue=start;
	for (int cell:start) steps[size_t(cell)]=0;
	for (size_t i=0;i<queue.size();++i) {
		const int cell=queue[i],x=cell%width,y=cell/width;
		auto visit=[&](int next) {
			if (wet[size_t(next)] && steps[size_t(next)]<0) { steps[size_t(next)]=steps[size_t(cell)]+1;queue.push_back(next); }
		};
		if (x>0) visit(cell-1);
		if (x+1<width) visit(cell+1);
		if (y>0) visit(cell-width);
		if (y+1<height) visit(cell+width);
	}
	return queue;
}

/** The runs of a body's cells along the map's rim. body marks its cells with its number. */
inline std::vector<Cells> Openings(const std::vector<int> &body,int number,int width,int height) {
	Cells rim;
	for (int x=0;x<width;++x) rim.push_back(x);
	for (int y=1;y<height;++y) rim.push_back(y*width+width-1);
	for (int x=width-2;x>=0;--x) rim.push_back((height-1)*width+x);
	for (int y=height-2;y>0;--y) rim.push_back(y*width);
	size_t dry=0;
	while (dry<rim.size() && body[size_t(rim[dry])]==number) ++dry;
	std::vector<Cells> openings;
	if (dry==rim.size()) return openings;
	Cells run;
	// From a dry cell once round and back to it, so no run is cut in two where the list begins.
	for (size_t i=0;i<=rim.size();++i) {
		const int cell=rim[(dry+i)%rim.size()];
		if (body[size_t(cell)]==number) run.push_back(cell);
		else {
			if (run.size()>=size_t(LeastOpening)) openings.push_back(run);
			run.clear();
		}
	}
	return openings;
}

/** Fills the velocity of one body, whose cells are given, between an inlet and its outlets. */
inline void Solve(const Cells &cells,const std::vector<int> &body,int number,int width,int height,
	const Cells &inlet,const std::vector<Cells> &openings,Field &field) {
	enum Kind : uint8_t { Free, Fixed };
	const size_t count=cells.size();
	std::vector<int> index(size_t(width)*height,-1);
	for (size_t i=0;i<count;++i) index[size_t(cells[i])]=int(i);
	std::vector<double> potential(count,0.0);
	std::vector<uint8_t> kind(count,Free);
	for (const Cells &opening:openings) for (int cell:opening) kind[size_t(index[size_t(cell)])]=Fixed;
	for (int cell:inlet) { kind[size_t(index[size_t(cell)])]=Fixed;potential[size_t(index[size_t(cell)])]=1.0; }

	struct Links { int at[4]; };			// left, right, below, above; -1 is a bank
	std::vector<Links> links(count);
	for (size_t i=0;i<count;++i) {
		const int cell=cells[i],x=cell%width,y=cell/width;
		auto wetAt=[&](bool inside,int next) { return inside && body[size_t(next)]==number ? index[size_t(next)] : -1; };
		links[i]={{wetAt(x>0,cell-1),wetAt(x+1<width,cell+1),wetAt(y>0,cell-width),wetAt(y+1<height,cell+width)}};
	}
	// A bank gives no term at all, which is what lets no water through it.
	auto apply=[&](const std::vector<double> &from,std::vector<double> &to) {
		for (size_t i=0;i<count;++i) {
			double sum=0.0;
			if (kind[i]==Free) for (int next:links[i].at) if (next>=0) sum+=from[i]-from[size_t(next)];
			to[i]=sum;
		}
	};
	std::vector<double> residual(count),direction,product(count);
	apply(potential,residual);
	double size=0.0;
	for (double &value:residual) { value=-value;size+=value*value; }
	direction=residual;
	const double enough=size*Tolerance;
	for (int step=0;step<MostSteps && size>enough;++step) {
		apply(direction,product);
		double along=0.0;
		for (size_t i=0;i<count;++i) along+=direction[i]*product[i];
		if (along<=0.0) break;
		const double reach=size/along;
		double next=0.0;
		for (size_t i=0;i<count;++i) {
			potential[i]+=reach*direction[i];
			residual[i]-=reach*product[i];
			next+=residual[i]*residual[i];
		}
		for (size_t i=0;i<count;++i) direction[i]=residual[i]+next/size*direction[i];
		size=next;
	}

	std::vector<Vector> flow(count);
	double sum=0.0,squares=0.0;
	for (size_t i=0;i<count;++i) {
		auto drop=[&](int from,int to) {
			return ((from>=0 ? potential[size_t(from)]-potential[i] : 0.0)+(to>=0 ? potential[i]-potential[size_t(to)] : 0.0))*0.5;
		};
		const double x=drop(links[i].at[0],links[i].at[1]),y=drop(links[i].at[2],links[i].at[3]);
		flow[i]={float(x),float(y)};
		sum+=std::hypot(x,y);
		squares+=x*x+y*y;
	}
	if (sum<=0.0) return;
	// Weighted by the speed itself, so a still pond at the river's side does not pass for its pace.
	const float typical=float(squares/sum);
	for (size_t i=0;i<count;++i) {
		const float ratio=std::hypot(flow[i].x,flow[i].y)/typical;
		if (ratio<SlowestRatio) continue;
		const float scale=TypicalSpeed/typical*(ratio>FastestRatio ? FastestRatio/ratio : 1.0f);
		field.velocity[size_t(cells[i])]={flow[i].x*scale,flow[i].y*scale};
	}
}
}

/** Gives the dry cells along the banks the current beside them. A read between a wet and a dry cell would
	otherwise fall from full speed to nothing within one cell and fold the waves up against the bank. */
inline void Spread_Onto_Banks(const std::vector<uint8_t> &wet,Field &field) {
	const std::vector<Vector> water=field.velocity;
	for (int y=0;y<field.height;++y) for (int x=0;x<field.width;++x) {
		const size_t cell=size_t(y)*field.width+x;
		if (wet[cell]) continue;
		Vector sum={0,0};
		int found=0;
		for (int ny=(std::max)(0,y-1);ny<=(std::min)(field.height-1,y+1);++ny)
			for (int nx=(std::max)(0,x-1);nx<=(std::min)(field.width-1,x+1);++nx) {
				const size_t beside=size_t(ny)*field.width+nx;
				if (!wet[beside]) continue;
				sum.x+=water[beside].x;sum.y+=water[beside].y;++found;
			}
		if (found) field.velocity[cell]={sum.x/found,sum.y/found};
	}
}

/** heights and wet cover the whole height map with its border, the field only the playable cells. False when no
	water of the map runs. */
inline bool Build(const uint8_t *heights,const uint8_t *wet,int width,int height,int border,Field &out) {
	const int columns=width-2*border,rows=height-2*border;
	if (!heights || !wet || border<0 || columns<2 || rows<2) return false;
	const size_t count=size_t(columns)*rows;
	std::vector<uint8_t> mask(count);
	auto bed=[&](int cell) { return int(heights[size_t(cell/columns+border)*width+cell%columns+border]); };
	for (int y=0;y<rows;++y) for (int x=0;x<columns;++x)
		mask[size_t(y)*columns+x]=wet[size_t(y+border)*width+x+border];

	Field field;
	field.width=columns;field.height=rows;field.velocity.assign(count,Vector{0,0});
	std::vector<int> body(count,0),steps(count,-1);
	int number=0;
	bool runs=false;
	for (size_t start=0;start<count;++start) {
		if (!mask[start] || body[start]) continue;
		const Detail::Cells cells=Detail::Walk(mask,columns,rows,{int(start)},steps);
		++number;
		for (int cell:cells) body[size_t(cell)]=number;
		if (cells.size()<LeastBody) continue;
		const std::vector<Detail::Cells> openings=Detail::Openings(body,number,columns,rows);
		Detail::Cells inlet;
		if (openings.size()==1) {
			for (int cell:cells) steps[size_t(cell)]=-1;
			const Detail::Cells order=Detail::Walk(mask,columns,rows,openings[0],steps);
			const int length=steps[size_t(order.back())];
			if (float(length)*length>=LeastSlimness*cells.size())
				for (int cell:order) if (steps[size_t(cell)]>=Spring*length) inlet.push_back(cell);
		} else {
			double highest=-1.0;
			for (const Detail::Cells &opening:openings) {
				if (opening.size()>=size_t(SeaOpening)) continue;
				double mean=0.0;
				for (int cell:opening) mean+=bed(cell);
				mean/=opening.size();
				if (mean>highest) { highest=mean;inlet=opening; }
			}
		}
		if (inlet.empty()) continue;
		Detail::Solve(cells,body,number,columns,rows,inlet,openings,field);
		runs=true;
	}
	if (!runs) return false;
	Spread_Onto_Banks(mask,field);
	out=std::move(field);
	return true;
}
}
