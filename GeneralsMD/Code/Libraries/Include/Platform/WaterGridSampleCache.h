#pragma once

#include "WaterProjectedMesh.h"
#include "WaterSurfaceModel.h"

namespace WaterGridSampleCache {
struct Entry {
	// callers reject non-finite positions; a quiet NaN matches this key
	WaterProjectedMesh::WorldKey key{0x7fc00000u,0,0};
	WaterSurfaceModel::Sample offshore{0,0,0};
	float damping=1.0f,obstacle=1.0f,terrainDepth=0.0f,terrainDamping=1.0f;
};

class Cache {
	struct Patch {
		const void *field=nullptr;
		std::vector<float> inputs;
		std::vector<Entry> entries;
	};
	std::vector<Patch> patches;
	size_t next=0,used=0;
public:
	void BeginRender() { next=0; used=0; }
	void Clear() { patches.clear(); next=0; used=0; }
	size_t PatchCount() const { return patches.size(); }
	Entry *Claim(const void *field,const std::vector<float> &inputs,size_t count)
	{
		if (count>WaterSurfaceModel::VertexBudget-used) return nullptr;
		used+=count;
		if (next==patches.size()) patches.emplace_back();
		Patch &patch=patches[next++];
		if (patch.field!=field || patch.inputs!=inputs || patch.entries.size()!=count) {
			patch.field=field;
			patch.inputs=inputs;
			patch.entries.assign(count,Entry());
		}
		return patch.entries.data();
	}
};
}
