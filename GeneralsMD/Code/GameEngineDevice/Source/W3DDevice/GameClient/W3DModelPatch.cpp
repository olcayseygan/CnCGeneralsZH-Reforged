/*
**	Copyright 2026 İlyas Akın
**	Additional terms under GNU GPL section 7 apply: see LICENSE.md.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// FILE: W3DModelPatch.cpp
// See W3DModelPatch.h.  The file is read as a tree of chunks (id, size with the container bit, bytes),
// changed there and written back with the sizes worked out again.  Only the chunks below are read; any
// other chunk travels as bytes.

#include "W3DDevice/GameClient/W3DModelPatch.h"
#include "Platform/MSVCCompat.h"	// strcasecmp, taught to MSVC

#include <cmath>
#include <cstring>
#include <string>

namespace {

// chunk ids, as w3d_file.h has them
enum
{
	CHUNK_MESH = 0x000,
	CHUNK_VERTICES = 0x002,
	CHUNK_VERTEX_NORMALS = 0x003,
	CHUNK_MESH_USER_TEXT = 0x00C,
	CHUNK_MESH_HEADER3 = 0x01F,
	CHUNK_TRIANGLES = 0x020,
	CHUNK_VERTEX_SHADE_INDICES = 0x022,
	CHUNK_MATERIAL_INFO = 0x028,
	CHUNK_SHADERS = 0x029,
	CHUNK_VERTEX_MATERIALS = 0x02A,
	CHUNK_TEXTURES = 0x030,
	CHUNK_MATERIAL_PASS = 0x038,
	CHUNK_VERTEX_MATERIAL_IDS = 0x039,
	CHUNK_SHADER_IDS = 0x03A,
	CHUNK_DCG = 0x03B,
	CHUNK_DIG = 0x03C,
	CHUNK_SCG = 0x03E,
	CHUNK_TEXTURE_STAGE = 0x048,
	CHUNK_TEXTURE_IDS = 0x049,
	CHUNK_STAGE_TEXCOORDS = 0x04A,
	CHUNK_AABTREE = 0x090,
	CHUNK_HIERARCHY = 0x100,
	CHUNK_HIERARCHY_HEADER = 0x101,
	CHUNK_PIVOTS = 0x102,
	CHUNK_PIVOT_FIXUPS = 0x103,
	CHUNK_HLOD = 0x700,
	CHUNK_HLOD_LOD_ARRAY = 0x702,
	CHUNK_HLOD_SUB_OBJECT_ARRAY_HEADER = 0x703,
	CHUNK_HLOD_SUB_OBJECT = 0x704,
};

const unsigned CONTAINER_BIT = 0x80000000u;
const int NAME_LEN = 16;
const int PIVOT_SIZE = 60;					// W3dPivotStruct: name, parent, translation, euler, quaternion
const int FIXUP_SIZE = 48;					// W3dPivotFixupStruct: a 4x3 matrix
const int HEADER3_SIZE = 116;				// W3dMeshHeader3Struct
const int TRI_SIZE = 32;						// W3dTriStruct
const int SUB_OBJECT_SIZE = 36;			// W3dHLodSubObjectStruct: bone index, name of 32
const unsigned GEOMETRY_TYPE_MASK = 0x00FF0000u;

const char *const GUN_BONE = "GUNTURRET";
const char *const GUN_FX_BONE = "GUNFX01";

/* The turret's axis in CHASSIS's frame, where the hull's Y is up and +X the nose: the middle of the
	 turret's flat top, where it meets the strut that holds it (x 17.48 to 20.05 at y -2.02).  And the box
	 the turret and the barrel lie in, which the strut above them and the hull around them do not: every
	 connected piece of CHASSIS inside it turns with the gun.  In EA's model that is the turret (16
	 triangles, x 17.3 to 20.7) and the barrel (12, x 18.3 to 22.6, ending at MUZZLE01). */
const float GUN_AXIS_X = 18.6f, GUN_AXIS_Y = -2.02f, GUN_AXIS_Z = 0.0f;
const float GUN_BOX_MIN_X = 17.0f, GUN_BOX_MAX_X = 22.8f;
const float GUN_BOX_MIN_Y = -4.1f, GUN_BOX_MAX_Y = -1.95f;
const float GUN_BOX_HALF_Z = 1.5f;
const float GUN_BARREL_REACH_X = 21.5f;	///< the barrel must reach this far, or what was found is not the gun

thread_local W3DModelPatch::Report theReport = { false, 0 };

struct Chunk
{
	unsigned id;
	bool container;
	std::vector<unsigned char> data;		///< a plain chunk's bytes
	std::vector<Chunk> kids;						///< a container's chunks
};

bool parseChunks(const unsigned char *p, size_t size, std::vector<Chunk> &out)
{
	size_t at = 0;
	while (at < size)
	{
		if (size - at < 8)
			return false;
		unsigned id, word;
		memcpy(&id, p + at, 4);
		memcpy(&word, p + at + 4, 4);
		const size_t len = word & ~CONTAINER_BIT;
		at += 8;
		if (len > size - at)
			return false;
		Chunk c;
		c.id = id;
		c.container = (word & CONTAINER_BIT) != 0;
		if (c.container)
		{
			if (!parseChunks(p + at, len, c.kids))
				return false;
		}
		else
		{
			c.data.assign(p + at, p + at + len);
		}
		out.push_back(c);
		at += len;
	}
	return true;
}

void writeChunks(const std::vector<Chunk> &chunks, std::vector<unsigned char> &out)
{
	for (size_t i = 0; i < chunks.size(); ++i)
	{
		const Chunk &c = chunks[i];
		std::vector<unsigned char> body;
		if (c.container)
			writeChunks(c.kids, body);
		else
			body = c.data;
		unsigned word = (unsigned)body.size() | (c.container ? CONTAINER_BIT : 0u);
		const size_t at = out.size();
		out.resize(at + 8);
		memcpy(&out[at], &c.id, 4);
		memcpy(&out[at + 4], &word, 4);
		out.insert(out.end(), body.begin(), body.end());
	}
}

Chunk *findKid(Chunk &parent, unsigned id)
{
	for (size_t i = 0; i < parent.kids.size(); ++i)
		if (parent.kids[i].id == id)
			return &parent.kids[i];
	return NULL;
}

template <typename T> T get(const std::vector<unsigned char> &d, size_t at) { T v; memcpy(&v, &d[at], sizeof(T)); return v; }
template <typename T> void put(std::vector<unsigned char> &d, size_t at, T v) { memcpy(&d[at], &v, sizeof(T)); }

std::string nameAt(const std::vector<unsigned char> &d, size_t at, int len)
{
	std::string s;
	for (int i = 0; i < len && d[at + i] != 0; ++i)
		s += (char)d[at + i];
	return s;
}

void putName(std::vector<unsigned char> &d, size_t at, int len, const std::string &name)
{
	memset(&d[at], 0, len);
	memcpy(&d[at], name.c_str(), name.size() < (size_t)len - 1 ? name.size() : (size_t)len - 1);
}

bool sameName(const std::string &a, const char *b) { return strcasecmp(a.c_str(), b) == 0; }

/// The part of a sub-object name after the container's: "AVCOMANCHE.CHASSIS" -> "CHASSIS".
std::string meshPart(const std::string &subObject)
{
	const size_t dot = subObject.rfind('.');
	return dot == std::string::npos ? subObject : subObject.substr(dot + 1);
}

struct Vec { float x, y, z; };
struct Quat { float x, y, z, w; };

Quat qmul(const Quat &a, const Quat &b)
{
	Quat r;
	r.w = a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z;
	r.x = a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y;
	r.y = a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x;
	r.z = a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w;
	return r;
}

Quat qconj(const Quat &q) { Quat r = { -q.x, -q.y, -q.z, q.w }; return r; }

Quat qnorm(const Quat &q)
{
	const float n = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
	Quat r = { q.x / n, q.y / n, q.z / n, q.w / n };
	return r;
}

Vec rotate(const Quat &q, const Vec &v)
{
	Quat p = { v.x, v.y, v.z, 0.0f };
	Quat r = qmul(qmul(q, p), qconj(q));
	Vec out = { r.x, r.y, r.z };
	return out;
}

struct Pivot
{
	std::string name;
	unsigned parent;
	Vec translation;
	Quat rotation;
};

Pivot readPivot(const std::vector<unsigned char> &d, size_t at)
{
	Pivot p;
	p.name = nameAt(d, at, NAME_LEN);
	p.parent = get<unsigned>(d, at + 16);
	p.translation.x = get<float>(d, at + 20);
	p.translation.y = get<float>(d, at + 24);
	p.translation.z = get<float>(d, at + 28);
	p.rotation.x = get<float>(d, at + 44);
	p.rotation.y = get<float>(d, at + 48);
	p.rotation.z = get<float>(d, at + 52);
	p.rotation.w = get<float>(d, at + 56);
	return p;
}

void appendPivot(std::vector<unsigned char> &d, const std::string &name, unsigned parent, const Vec &t, const Quat &q)
{
	const size_t at = d.size();
	d.resize(at + PIVOT_SIZE, 0);
	putName(d, at, NAME_LEN, name);
	put<unsigned>(d, at + 16, parent);
	put<float>(d, at + 20, t.x);
	put<float>(d, at + 24, t.y);
	put<float>(d, at + 28, t.z);
	// the euler angles (32..43) stay 0: HTreeClass reads the quaternion alone
	put<float>(d, at + 44, q.x);
	put<float>(d, at + 48, q.y);
	put<float>(d, at + 52, q.z);
	put<float>(d, at + 56, q.w);
}

void appendIdentityFixup(std::vector<unsigned char> &d)
{
	const size_t at = d.size();
	d.resize(at + FIXUP_SIZE, 0);
	put<float>(d, at + 0, 1.0f);
	put<float>(d, at + 16, 1.0f);
	put<float>(d, at + 32, 1.0f);
}

/// Copies every element of a per-vertex or per-triangle array whose index is kept, in the order given.
std::vector<unsigned char> subset(const std::vector<unsigned char> &d, size_t elemSize, const std::vector<int> &keep)
{
	std::vector<unsigned char> out(keep.size() * elemSize);
	for (size_t i = 0; i < keep.size(); ++i)
		memcpy(&out[i * elemSize], &d[keep[i] * elemSize], elemSize);
	return out;
}

/** The pieces of CHASSIS the gun is made of, as triangle indices.  Triangles are joined into pieces through
		the vertices they share and through vertices at one position (a hard edge splits a vertex in two); a
		piece belongs to the gun when all of it lies in the gun's box.  Empty when the barrel is not among
		them, which is how a CHASSIS that is not EA's is told. */
std::vector<int> findGunTriangles(const std::vector<unsigned char> &verts, const std::vector<unsigned char> &tris)
{
	const int numVerts = (int)(verts.size() / 12);
	const int numTris = (int)(tris.size() / TRI_SIZE);
	std::vector<int> root(numVerts);
	for (int i = 0; i < numVerts; ++i)
		root[i] = i;
	struct Find { static int at(std::vector<int> &r, int x) { while (r[x] != x) { r[x] = r[r[x]]; x = r[x]; } return x; } };
	for (int i = 0; i < numVerts; ++i)
		for (int j = 0; j < i; ++j)
		{
			if (fabsf(get<float>(verts, i * 12) - get<float>(verts, j * 12)) < 0.001f
					&& fabsf(get<float>(verts, i * 12 + 4) - get<float>(verts, j * 12 + 4)) < 0.001f
					&& fabsf(get<float>(verts, i * 12 + 8) - get<float>(verts, j * 12 + 8)) < 0.001f)
			{
				root[Find::at(root, i)] = Find::at(root, j);
				break;
			}
		}
	for (int t = 0; t < numTris; ++t)
	{
		const unsigned a = get<unsigned>(tris, t * TRI_SIZE), b = get<unsigned>(tris, t * TRI_SIZE + 4), c = get<unsigned>(tris, t * TRI_SIZE + 8);
		if (a >= (unsigned)numVerts || b >= (unsigned)numVerts || c >= (unsigned)numVerts)
			return std::vector<int>();
		root[Find::at(root, b)] = Find::at(root, a);
		root[Find::at(root, c)] = Find::at(root, a);
	}
	std::vector<char> outside(numVerts, 0);
	std::vector<float> reach(numVerts, -1e9f);
	for (int v = 0; v < numVerts; ++v)
	{
		const float x = get<float>(verts, v * 12), y = get<float>(verts, v * 12 + 4), z = get<float>(verts, v * 12 + 8);
		const int r = Find::at(root, v);
		if (x < GUN_BOX_MIN_X || x > GUN_BOX_MAX_X || y < GUN_BOX_MIN_Y || y > GUN_BOX_MAX_Y || fabsf(z) > GUN_BOX_HALF_Z)
			outside[r] = 1;
		if (x > reach[r])
			reach[r] = x;
	}
	std::vector<int> gun;
	bool barrel = false;
	for (int t = 0; t < numTris; ++t)
	{
		const int r = Find::at(root, (int)get<unsigned>(tris, t * TRI_SIZE));
		if (!outside[r])
		{
			gun.push_back(t);
			if (reach[r] > GUN_BARREL_REACH_X)
				barrel = true;
		}
	}
	if (!barrel)
		gun.clear();
	return gun;
}

/// Whether the mesh holds only what the split knows how to carry over: a rigid mesh with per-vertex
/// texture coordinates.  Skinned meshes, damage stages and per-face texture coordinates stay whole.
bool meshIsSplittable(Chunk &mesh)
{
	for (size_t i = 0; i < mesh.kids.size(); ++i)
	{
		const unsigned id = mesh.kids[i].id;
		if (id != CHUNK_MESH_HEADER3 && id != CHUNK_VERTICES && id != CHUNK_VERTEX_NORMALS && id != CHUNK_MESH_USER_TEXT
				&& id != CHUNK_TRIANGLES && id != CHUNK_VERTEX_SHADE_INDICES && id != CHUNK_MATERIAL_INFO && id != CHUNK_SHADERS
				&& id != CHUNK_VERTEX_MATERIALS && id != CHUNK_TEXTURES && id != CHUNK_MATERIAL_PASS && id != CHUNK_AABTREE)
			return false;
		if (id != CHUNK_MATERIAL_PASS)
			continue;
		Chunk &pass = mesh.kids[i];
		for (size_t j = 0; j < pass.kids.size(); ++j)
		{
			const unsigned pid = pass.kids[j].id;
			if (pid == CHUNK_TEXTURE_STAGE)
			{
				for (size_t k = 0; k < pass.kids[j].kids.size(); ++k)
					if (pass.kids[j].kids[k].id != CHUNK_TEXTURE_IDS && pass.kids[j].kids[k].id != CHUNK_STAGE_TEXCOORDS)
						return false;
			}
			else if (pid != CHUNK_VERTEX_MATERIAL_IDS && pid != CHUNK_SHADER_IDS && pid != CHUNK_DCG && pid != CHUNK_DIG && pid != CHUNK_SCG)
				return false;
		}
	}
	Chunk *header = findKid(mesh, CHUNK_MESH_HEADER3);
	if (header == NULL || header->data.size() < (size_t)HEADER3_SIZE)
		return false;
	if ((get<unsigned>(header->data, 4) & GEOMETRY_TYPE_MASK) != 0 || get<unsigned>(header->data, 52) != 0)
		return false;
	Chunk *verts = findKid(mesh, CHUNK_VERTICES);
	Chunk *tris = findKid(mesh, CHUNK_TRIANGLES);
	return verts != NULL && tris != NULL && verts->data.size() == get<unsigned>(header->data, 44) * 12u
		&& tris->data.size() == get<unsigned>(header->data, 40) * (size_t)TRI_SIZE;
}

/** Cuts a per-vertex or per-triangle chunk down to the elements kept, where its size says it holds one per
		vertex (or triangle); a chunk with one value for the whole mesh is left as it is. */
void cutArray(Chunk &c, size_t count, const std::vector<int> &keep)
{
	if (count == 0 || c.data.size() % count != 0 || c.data.size() / count == 0)
		return;
	if (c.data.size() == 4 && count != 1)
		return;		// a single id for the whole mesh
	c.data = subset(c.data, c.data.size() / count, keep);
}

/// Every per-vertex and per-triangle array in the mesh's material passes, cut to what is kept.
void cutPasses(Chunk &mesh, size_t numVerts, const std::vector<int> &keepVerts, size_t numTris, const std::vector<int> &keepTris)
{
	for (size_t i = 0; i < mesh.kids.size(); ++i)
	{
		if (mesh.kids[i].id != CHUNK_MATERIAL_PASS)
			continue;
		Chunk &pass = mesh.kids[i];
		for (size_t j = 0; j < pass.kids.size(); ++j)
		{
			Chunk &c = pass.kids[j];
			if (c.id == CHUNK_VERTEX_MATERIAL_IDS || c.id == CHUNK_DCG || c.id == CHUNK_DIG || c.id == CHUNK_SCG)
			{
				if (!keepVerts.empty())
					cutArray(c, numVerts, keepVerts);
			}
			else if (c.id == CHUNK_SHADER_IDS)
				cutArray(c, numTris, keepTris);
			else if (c.id == CHUNK_TEXTURE_STAGE)
			{
				for (size_t k = 0; k < c.kids.size(); ++k)
				{
					if (c.kids[k].id == CHUNK_TEXTURE_IDS)
						cutArray(c.kids[k], numTris, keepTris);
					else if (c.kids[k].id == CHUNK_STAGE_TEXCOORDS && !keepVerts.empty())
						cutArray(c.kids[k], numVerts, keepVerts);
				}
			}
		}
	}
}

void removeKids(Chunk &parent, unsigned id)
{
	for (size_t i = parent.kids.size(); i-- > 0;)
		if (parent.kids[i].id == id)
			parent.kids.erase(parent.kids.begin() + i);
}

/** Builds the GUNTURRET mesh out of CHASSIS's gun triangles and takes them off CHASSIS.  The gun's
		vertices go into the frame of the bone GUNTURRET, which sits at (axis, rotation) in CHASSIS's frame;
		CHASSIS keeps its vertices, the gun's among them, with nothing drawn from them. */
Chunk splitGun(Chunk &chassis, const std::vector<int> &gunTris, const Vec &axis, const Quat &rotation)
{
	Chunk gun = chassis;
	Chunk *header = findKid(chassis, CHUNK_MESH_HEADER3);
	const size_t numVerts = get<unsigned>(header->data, 44);
	const size_t numTris = get<unsigned>(header->data, 40);

	std::vector<char> isGun(numTris, 0);
	for (size_t i = 0; i < gunTris.size(); ++i)
		isGun[gunTris[i]] = 1;
	std::vector<int> hullTris;
	for (size_t t = 0; t < numTris; ++t)
		if (!isGun[t])
			hullTris.push_back((int)t);

	// CHASSIS: the hull's triangles only.  An AABTree indexes the old triangles, so it goes; the mesh
	// does without one.
	Chunk *tris = findKid(chassis, CHUNK_TRIANGLES);
	std::vector<unsigned char> allTris = tris->data;
	tris->data = subset(allTris, TRI_SIZE, hullTris);
	put<unsigned>(header->data, 40, (unsigned)hullTris.size());
	cutPasses(chassis, numVerts, std::vector<int>(), numTris, hullTris);
	removeKids(chassis, CHUNK_AABTREE);

	// GUNTURRET: the gun's vertices, renumbered in the order first used
	std::vector<int> newIndex(numVerts, -1), keepVerts;
	for (size_t i = 0; i < gunTris.size(); ++i)
		for (int k = 0; k < 3; ++k)
		{
			const unsigned v = get<unsigned>(allTris, gunTris[i] * TRI_SIZE + k * 4);
			if (newIndex[v] < 0)
			{
				newIndex[v] = (int)keepVerts.size();
				keepVerts.push_back((int)v);
			}
		}
	const Quat inverse = qconj(rotation);
	Chunk *gheader = findKid(gun, CHUNK_MESH_HEADER3);
	putName(gheader->data, 8, NAME_LEN, GUN_BONE);
	put<unsigned>(gheader->data, 40, (unsigned)gunTris.size());
	put<unsigned>(gheader->data, 44, (unsigned)keepVerts.size());

	Chunk *gverts = findKid(gun, CHUNK_VERTICES);
	gverts->data = subset(gverts->data, 12, keepVerts);
	Vec lo = { 1e9f, 1e9f, 1e9f }, hi = { -1e9f, -1e9f, -1e9f };
	for (size_t v = 0; v < keepVerts.size(); ++v)
	{
		Vec p = { get<float>(gverts->data, v * 12) - axis.x, get<float>(gverts->data, v * 12 + 4) - axis.y, get<float>(gverts->data, v * 12 + 8) - axis.z };
		p = rotate(inverse, p);
		put<float>(gverts->data, v * 12, p.x);
		put<float>(gverts->data, v * 12 + 4, p.y);
		put<float>(gverts->data, v * 12 + 8, p.z);
		lo.x = fminf(lo.x, p.x); lo.y = fminf(lo.y, p.y); lo.z = fminf(lo.z, p.z);
		hi.x = fmaxf(hi.x, p.x); hi.y = fmaxf(hi.y, p.y); hi.z = fmaxf(hi.z, p.z);
	}
	if (Chunk *normals = findKid(gun, CHUNK_VERTEX_NORMALS))
	{
		normals->data = subset(normals->data, 12, keepVerts);
		for (size_t v = 0; v < keepVerts.size(); ++v)
		{
			Vec n = { get<float>(normals->data, v * 12), get<float>(normals->data, v * 12 + 4), get<float>(normals->data, v * 12 + 8) };
			n = rotate(inverse, n);
			put<float>(normals->data, v * 12, n.x);
			put<float>(normals->data, v * 12 + 4, n.y);
			put<float>(normals->data, v * 12 + 8, n.z);
		}
	}
	if (Chunk *shade = findKid(gun, CHUNK_VERTEX_SHADE_INDICES))
	{
		shade->data = subset(shade->data, 4, keepVerts);
		for (size_t v = 0; v < keepVerts.size(); ++v)
		{
			const unsigned old = get<unsigned>(shade->data, v * 4);
			put<unsigned>(shade->data, v * 4, (old < numVerts && newIndex[old] >= 0) ? (unsigned)newIndex[old] : (unsigned)v);
		}
	}
	Chunk *gtris = findKid(gun, CHUNK_TRIANGLES);
	gtris->data = subset(allTris, TRI_SIZE, gunTris);
	for (size_t t = 0; t < gunTris.size(); ++t)
	{
		const size_t at = t * TRI_SIZE;
		for (int k = 0; k < 3; ++k)
			put<unsigned>(gtris->data, at + k * 4, (unsigned)newIndex[get<unsigned>(gtris->data, at + k * 4)]);
		Vec n = { get<float>(gtris->data, at + 16), get<float>(gtris->data, at + 20), get<float>(gtris->data, at + 24) };
		n = rotate(inverse, n);
		const unsigned v0 = get<unsigned>(gtris->data, at);
		const float dist = n.x * get<float>(gverts->data, v0 * 12) + n.y * get<float>(gverts->data, v0 * 12 + 4) + n.z * get<float>(gverts->data, v0 * 12 + 8);
		put<float>(gtris->data, at + 16, n.x);
		put<float>(gtris->data, at + 20, n.y);
		put<float>(gtris->data, at + 24, n.z);
		put<float>(gtris->data, at + 28, dist);
	}
	cutPasses(gun, numVerts, keepVerts, numTris, gunTris);
	removeKids(gun, CHUNK_AABTREE);
	removeKids(gun, CHUNK_MESH_USER_TEXT);

	const Vec centre = { (lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f, (lo.z + hi.z) * 0.5f };
	float radius = 0.0f;
	for (size_t v = 0; v < keepVerts.size(); ++v)
	{
		const float dx = get<float>(gverts->data, v * 12) - centre.x, dy = get<float>(gverts->data, v * 12 + 4) - centre.y, dz = get<float>(gverts->data, v * 12 + 8) - centre.z;
		radius = fmaxf(radius, sqrtf(dx * dx + dy * dy + dz * dz));
	}
	put<float>(gheader->data, 76, lo.x); put<float>(gheader->data, 80, lo.y); put<float>(gheader->data, 84, lo.z);
	put<float>(gheader->data, 88, hi.x); put<float>(gheader->data, 92, hi.y); put<float>(gheader->data, 96, hi.z);
	put<float>(gheader->data, 100, centre.x); put<float>(gheader->data, 104, centre.y); put<float>(gheader->data, 108, centre.z);
	put<float>(gheader->data, 112, radius);
	return gun;
}

}

namespace W3DModelPatch {

bool wantsModel(const char *fileName)
{
	if (fileName == NULL)
		return false;
	const char *base = fileName;
	for (const char *p = fileName; *p; ++p)
		if (*p == '/' || *p == '\\')
			base = p + 1;
	std::string name(base);
	const size_t dot = name.rfind('.');
	if (dot != std::string::npos && strcasecmp(name.c_str() + dot, ".w3d") == 0)
		name.erase(dot);
	static const char *const models[] = { "AVComanche", "AVComanche_D", "AVComancheAG", "AVComancheAG_D" };
	for (size_t i = 0; i < sizeof(models) / sizeof(models[0]); ++i)
		if (strcasecmp(name.c_str(), models[i]) == 0)
			return true;
	return false;
}

Report lastReport()
{
	return theReport;
}

bool patchModel(std::vector<unsigned char> &bytes)
{
	theReport.bonesAdded = false;
	theReport.trianglesMoved = 0;

	std::vector<Chunk> top;
	if (bytes.empty() || !parseChunks(&bytes[0], bytes.size(), top))
		return false;

	// the hierarchy: CHASSIS and TURRETFX01 must be there, and GUNTURRET not yet
	Chunk *hierarchy = NULL;
	for (size_t i = 0; i < top.size() && hierarchy == NULL; ++i)
		if (top[i].id == CHUNK_HIERARCHY && top[i].container)
			hierarchy = &top[i];
	if (hierarchy == NULL)
		return false;
	Chunk *hheader = findKid(*hierarchy, CHUNK_HIERARCHY_HEADER);
	Chunk *pivots = findKid(*hierarchy, CHUNK_PIVOTS);
	if (hheader == NULL || pivots == NULL || hheader->data.size() < 24 || pivots->data.size() % PIVOT_SIZE != 0)
		return false;
	const unsigned numPivots = get<unsigned>(hheader->data, 20);
	if (numPivots * (size_t)PIVOT_SIZE != pivots->data.size())
		return false;
	std::vector<Pivot> pivot;
	int chassis = -1, flash = -1;
	for (unsigned i = 0; i < numPivots; ++i)
	{
		pivot.push_back(readPivot(pivots->data, i * PIVOT_SIZE));
		if (sameName(pivot[i].name, "CHASSIS"))
			chassis = (int)i;
		else if (sameName(pivot[i].name, "TURRETFX01"))
			flash = (int)i;
		else if (sameName(pivot[i].name, GUN_BONE) || sameName(pivot[i].name, GUN_FX_BONE))
			return false;
	}
	if (chassis < 0 || flash < 0 || pivot[flash].parent != (unsigned)chassis)
		return false;

	// GUNTURRET stands upright in the model's frame, so the turret the draw module turns about the bone's
	// Z turns about the vertical: its rotation undoes CHASSIS's and everything CHASSIS hangs from
	Quat chassisWorld = { 0.0f, 0.0f, 0.0f, 1.0f };
	for (unsigned at = (unsigned)chassis; at < numPivots; at = pivot[at].parent)
	{
		chassisWorld = qmul(qnorm(pivot[at].rotation), chassisWorld);
		if (pivot[at].parent == at)
			break;
	}
	const Quat gunRotation = qnorm(qconj(chassisWorld));
	const Vec axis = { GUN_AXIS_X, GUN_AXIS_Y, GUN_AXIS_Z };
	// GUNFX01 lands where TURRETFX01 is, seen from GUNTURRET
	const Vec flashOffset = { pivot[flash].translation.x - axis.x, pivot[flash].translation.y - axis.y, pivot[flash].translation.z - axis.z };
	const Vec fxTranslation = rotate(qconj(gunRotation), flashOffset);
	const Quat fxRotation = qnorm(qmul(qconj(gunRotation), qnorm(pivot[flash].rotation)));

	const unsigned gunBone = numPivots, fxBone = numPivots + 1;
	appendPivot(pivots->data, GUN_BONE, (unsigned)chassis, axis, gunRotation);
	appendPivot(pivots->data, GUN_FX_BONE, gunBone, fxTranslation, fxRotation);
	put<unsigned>(hheader->data, 20, numPivots + 2);
	if (Chunk *fixups = findKid(*hierarchy, CHUNK_PIVOT_FIXUPS))
	{
		if (fixups->data.size() == numPivots * (size_t)FIXUP_SIZE)
		{
			appendIdentityFixup(fixups->data);
			appendIdentityFixup(fixups->data);
		}
	}
	theReport.bonesAdded = true;

	// CHASSIS's gun, when it is EA's
	std::vector<Chunk> gunMeshes;
	for (size_t i = 0; i < top.size(); ++i)
	{
		if (top[i].id != CHUNK_MESH || !top[i].container)
			continue;
		Chunk *header = findKid(top[i], CHUNK_MESH_HEADER3);
		if (header == NULL || header->data.size() < (size_t)HEADER3_SIZE || !sameName(nameAt(header->data, 8, NAME_LEN), "CHASSIS"))
			continue;
		if (!meshIsSplittable(top[i]))
			break;
		const std::vector<int> gunTris = findGunTriangles(findKid(top[i], CHUNK_VERTICES)->data, findKid(top[i], CHUNK_TRIANGLES)->data);
		if (gunTris.empty())
			break;
		Chunk gun = splitGun(top[i], gunTris, axis, gunRotation);
		theReport.trianglesMoved = (int)gunTris.size();
		top.insert(top.begin() + i + 1, gun);
		break;
	}

	// the HLOD: the flash onto GUNFX01, and GUNTURRET beside CHASSIS in every level that draws CHASSIS
	for (size_t i = 0; i < top.size(); ++i)
	{
		if (top[i].id != CHUNK_HLOD || !top[i].container)
			continue;
		for (size_t l = 0; l < top[i].kids.size(); ++l)
		{
			Chunk &lod = top[i].kids[l];
			if (lod.id != CHUNK_HLOD_LOD_ARRAY || !lod.container)
				continue;
			Chunk *arrayHeader = findKid(lod, CHUNK_HLOD_SUB_OBJECT_ARRAY_HEADER);
			std::string chassisSubObject;
			for (size_t k = 0; k < lod.kids.size(); ++k)
			{
				Chunk &sub = lod.kids[k];
				if (sub.id != CHUNK_HLOD_SUB_OBJECT || sub.data.size() < (size_t)SUB_OBJECT_SIZE)
					continue;
				const std::string name = nameAt(sub.data, 4, 2 * NAME_LEN);
				if (get<unsigned>(sub.data, 0) == (unsigned)flash && sameName(meshPart(name), "TURRETFX01"))
					put<unsigned>(sub.data, 0, fxBone);
				else if (sameName(meshPart(name), "CHASSIS"))
					chassisSubObject = name;
			}
			if (theReport.trianglesMoved > 0 && !chassisSubObject.empty() && arrayHeader != NULL && arrayHeader->data.size() >= 4)
			{
				Chunk sub;
				sub.id = CHUNK_HLOD_SUB_OBJECT;
				sub.container = false;
				sub.data.assign(SUB_OBJECT_SIZE, 0);
				put<unsigned>(sub.data, 0, gunBone);
				putName(sub.data, 4, 2 * NAME_LEN, chassisSubObject.substr(0, chassisSubObject.size() - meshPart(chassisSubObject).size()) + GUN_BONE);
				put<unsigned>(arrayHeader->data, 0, get<unsigned>(arrayHeader->data, 0) + 1);
				lod.kids.push_back(sub);		// last: it may move the header the line above changed
			}
		}
	}

	std::vector<unsigned char> out;
	writeChunks(top, out);
	bytes.swap(out);
	return true;
}

}
