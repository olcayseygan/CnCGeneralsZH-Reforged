/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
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
// Modified 2026 by Olcay Seygan for Zero Hour Reforged; see the git history.

// CliffWalls.h: rock walls grown from a height map's own steps, nothing placed by hand
// (W3DCliffWallBuffer draws them).
//
// A cell side whose two ends lie a pathfinder's cliff apart is a cut (TerrainSubdivide::isCut).  The
// cuts of a cell join into the wall's line, the line is smoothed with its neighbours, and the cell
// then grows its own rocks along its stretch from a seed made of its coordinates.  So a corner is
// only a line that turns, a wall beside a ramp comes down with it, two plateaus of different heights
// meet where three cuts do, and an edit moves no rock more than REACH cells away.
//
// Lengths are world units from the map's first sample, border included, z up.  Nothing here knows
// the engine: test_cliff_walls includes it bare.

#pragma once

#ifndef CLIFF_WALLS_H
#define CLIFF_WALLS_H

#include "W3DDevice/GameClient/TerrainSubdivide.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <utility>
#include <vector>

namespace CliffWalls
{
	using TerrainSubdivide::Heights;
	using TerrainSubdivide::isCut;

	const float CELL = 10.0f;
	const float HEIGHT_STEP = 0.625f;		///< world units a byte of the height map
	const int REACH = 8;					///< cells round a cell that its rocks depend on
	const size_t MOST_INDICES = 65535;		///< an index buffer counts them in 16 bits, and there are never more vertices

	const int SMOOTH_ROUNDS = 3;
	const float MOST_SHIFT = 3.0f;			///< how far smoothing may carry the line off its cut
	const float MOST_BEHIND = 0.5f;			///< how far smoothing may take the line back into the hill, whose slope ends where the cut was
	const float BAND_HEIGHT = 16.0f;		///< a rock layer's thickness, the same layers all over the map
	const float BAND_JITTER = 5.0f;
	const float BACK_DEPTH = 7.0f;			///< how deep a rock reaches into the hill behind the line
	const float LID_BACK = 8.5f;			///< the turf over the rocks begins this far behind the line, on the plateau and not on its slope
	const float LID_RISE = 0.05f;			///< over the plateau it lies on, or the two fight for the depth
	const float ROOT = 3.0f;				///< how far the rocks go on under the ground
	const float MOST_FRONT = 8.5f;			///< how far a block may stand out of the line
	const float MOST_DEBRIS = 13.5f;		///< fallen rock ends here, short of the ground a unit can stand on
	const float TALLEST_BLOCK = 45.0f;		///< a splinter or a shoulder on a mountain's side is no longer than on a plateau's
	const float LOOKS_DOWN = -0.6f;			///< a face whose normal points lower than this is never seen from the sky
	const float SHEET_SIZE = 64.0f;			///< world units a repeat of the rock texture
	const float FULL_TURN = 6.2831853f;

	/// Which slow noise is asked: every use has a field of its own.
	enum Field
	{
		FIELD_BOLD = 3, FIELD_BACKING = 5, FIELD_LAYERS = 7, FIELD_TORN_FINE = 9, FIELD_LAYER_SWAY = 11,
		FIELD_TORN_BROAD = 13, FIELD_RIM_CROWD = 17, FIELD_FOOT_CROWD = 19, FIELD_WORN = 21, FIELD_CRAG = 23,
		FIELD_STREWN = 25
	};

	/// A place or a direction on the map.
	struct Flat { float x, y; };
	struct Point { float x, y, z; };
	struct Tone { float red, green, blue; };

	/// What a wall is made of: three tones from the foot's to the rim's.
	struct Stone { Tone deep, face, rim; };

	const Stone SANDSTONE = { { 0.62f, 0.27f, 0.11f }, { 1.00f, 0.46f, 0.17f }, { 1.00f, 0.62f, 0.27f } };
	const Stone GRANITE = { { 0.30f, 0.30f, 0.33f }, { 0.52f, 0.52f, 0.55f }, { 0.78f, 0.78f, 0.80f } };
	const Stone LIMESTONE = { { 0.27f, 0.24f, 0.17f }, { 0.50f, 0.44f, 0.32f }, { 0.68f, 0.64f, 0.46f } };

	struct RockVertex
	{
		Point at;
		Point normal;	///< the face's own: rocks are flat sided, so no vertex is shared by two faces
		Tone tone;
		float u, v;		///< v runs up the wall: the rock sheet's first row is its bottom one
	};

	/// A piece of the plateau's own ground carried out over the rocks, counter-clockwise from above.
	struct Lid
	{
		Point corner[4];
		int cellX, cellY;	///< the cut cell it belongs to
	};

	struct Mesh
	{
		std::vector<RockVertex> rocks;
		std::vector<unsigned short> indices;
		std::vector<Lid> lids;
		bool full;		///< rocks were left out for want of indices

		Mesh() : full(false) {}
	};

	// Chance ----------------------------------------------------------------------------------------

	inline unsigned mixed(std::initializer_list<int> words)
	{
		unsigned state = 0x9E3779B9u;
		for (int word : words)
		{
			state = (state ^ (unsigned)word) * 0x85EBCA6Bu;
			state = (state ^ (state >> 13)) * 0xC2B2AE35u;
			state ^= state >> 16;
		}
		return state;
	}

	inline float asShare(unsigned hash) { return (float)(hash >> 8) * (1.0f / 16777216.0f); }

	/// A row of random numbers of its own for whatever the words name, the same on every run.
	class Rolls
	{
	public:
		Rolls(std::initializer_list<int> words) : m_seed((int)mixed(words)), m_drawn(0) {}

		float between(float low, float high) { return low + (high - low) * asShare(mixed({ m_seed, ++m_drawn })); }
		bool happens(float share) { return between(0.0f, 1.0f) < share; }

	private:
		int m_seed;
		int m_drawn;
	};

	/// Smooth value noise, 0 to 1, a new value every whole step.
	inline float noise(Field field, float x, float y)
	{
		const float left = std::floor(x), low = std::floor(y);
		float across = x - left, up = y - low;
		across *= across * (3.0f - 2.0f * across);
		up *= up * (3.0f - 2.0f * up);
		const int cellX = (int)left, cellY = (int)low;
		const float bottom = asShare(mixed({ field, cellX, cellY })) * (1.0f - across) + asShare(mixed({ field, cellX + 1, cellY })) * across;
		const float top = asShare(mixed({ field, cellX, cellY + 1 })) * (1.0f - across) + asShare(mixed({ field, cellX + 1, cellY + 1 })) * across;
		return bottom * (1.0f - up) + top * up;
	}

	inline float clamped(float value, float low, float high) { return value < low ? low : value > high ? high : value; }
	inline float blended(float from, float to, float share) { return from + (to - from) * share; }

	// The line --------------------------------------------------------------------------------------

	/// A point of the wall's line: where it crosses a cell side, or the middle of a cell where walls meet or end.
	struct Node
	{
		Flat at;
		Flat home;			///< before the smoothing
		float top, foot;
		int neighbour[3];
		int neighbours;
		Flat outward;
	};

	/// One cell's stretch of the wall.
	struct Piece
	{
		int cellX, cellY;
		int start, end;		///< of Line::nodes
		Flat outward;
	};

	struct Line
	{
		std::vector<Node> nodes;
		std::vector<Piece> pieces;
	};

	inline Node lineNode(float x, float y, float top, float foot)
	{
		const Node node = { { x, y }, { x, y }, top, foot, { 0, 0, 0 }, 0, { 0.0f, 0.0f } };
		return node;
	}

	/// The stretch's normal from where its ends are now, on the side it already looks to.
	inline void turnOut(const std::vector<Node> &nodes, Piece &piece)
	{
		const Flat &start = nodes[piece.start].at, &end = nodes[piece.end].at;
		const float alongX = end.x - start.x, alongY = end.y - start.y;
		const float length = std::sqrt(alongX * alongX + alongY * alongY);
		const float side = alongY * piece.outward.x - alongX * piece.outward.y > 0.0f ? 1.0f : -1.0f;
		if (length > 0.0f)
		{
			piece.outward.x = side * alongY / length;
			piece.outward.y = -side * alongX / length;
		}
	}

	/** Joins two nodes across a cell.  Outward is the unit normal that points at the low side, by which
		way the cell's four corners lean about the stretch. */
	inline void joinNodes(Line &line, const Heights &h, int cellX, int cellY, int start, int end)
	{
		Node &from = line.nodes[start], &to = line.nodes[end];
		Piece piece = { cellX, cellY, start, end, { to.at.y - from.at.y, from.at.x - to.at.x } };
		turnOut(line.nodes, piece);
		const float middle = 0.5f * (from.foot + to.foot);
		float lean = 0.0f;
		for (int k = 0; k < 4; ++k)
		{
			const int x = cellX + (k & 1), y = cellY + (k >> 1);
			const float away = (x * CELL - from.at.x) * piece.outward.x + (y * CELL - from.at.y) * piece.outward.y;
			lean += away * (h.at(x, y) * HEIGHT_STEP - middle);
		}
		const float side = lean < 0.0f ? 1.0f : -1.0f;
		piece.outward.x *= side;
		piece.outward.y *= side;
		from.neighbour[from.neighbours++] = end;
		to.neighbour[to.neighbours++] = start;
		line.pieces.push_back(piece);
	}

	/** Rounds the line's steps off, then gives every node the normal of the stretches it joins.  Every
		round reads only the round before it, so a node's place depends on the nodes near it and never
		on where the walk began: two chunks of one map agree on the wall that runs between them. */
	inline void settle(Line &line)
	{
		std::vector<Node> &nodes = line.nodes;
		std::vector<Flat> next(nodes.size());
		for (int round = 0; round < SMOOTH_ROUNDS; ++round)
		{
			for (size_t i = 0; i < nodes.size(); ++i)
			{
				const Node &node = nodes[i];
				next[i] = node.at;
				if (node.neighbours != 2)
					continue;
				const Flat &one = nodes[node.neighbour[0]].at, &other = nodes[node.neighbour[1]].at;
				const float shiftX = 0.5f * node.at.x + 0.25f * (one.x + other.x) - node.home.x;
				const float shiftY = 0.5f * node.at.y + 0.25f * (one.y + other.y) - node.home.y;
				const float shift = std::sqrt(shiftX * shiftX + shiftY * shiftY);
				const float keep = shift > MOST_SHIFT ? MOST_SHIFT / shift : 1.0f;
				next[i].x = node.home.x + shiftX * keep;
				next[i].y = node.home.y + shiftY * keep;
			}
			for (size_t i = 0; i < nodes.size(); ++i)
				nodes[i].at = next[i];

			std::vector<Flat> push(nodes.size(), Flat());
			for (Piece &piece : line.pieces)
			{
				turnOut(nodes, piece);
				const Flat &start = nodes[piece.start].at;
				float room = 0.0f;
				for (int end : { piece.start, piece.end })
					room = (std::max)(room, (nodes[end].home.x - start.x) * piece.outward.x
						+ (nodes[end].home.y - start.y) * piece.outward.y - MOST_BEHIND);
				for (int end : { piece.start, piece.end })
				{
					const float missing = room - push[end].x * piece.outward.x - push[end].y * piece.outward.y;
					if (missing <= 0.0f || nodes[end].neighbours != 2)
						continue;
					push[end].x += missing * piece.outward.x;
					push[end].y += missing * piece.outward.y;
				}
			}
			for (size_t i = 0; i < nodes.size(); ++i)
			{
				nodes[i].at.x += push[i].x;
				nodes[i].at.y += push[i].y;
			}
		}
		for (Piece &piece : line.pieces)
		{
			turnOut(nodes, piece);
			for (int end : { piece.start, piece.end })
			{
				nodes[end].outward.x += piece.outward.x;
				nodes[end].outward.y += piece.outward.y;
			}
		}
	}

	/// The wall's line through cells x0..x1 by y0..y1, inclusive.
	inline Line traced(const Heights &h, int x0, int y0, int x1, int y1)
	{
		Line line;
		const int stride = x1 - x0 + 2;
		std::vector<int> crossings((size_t)stride * (y1 - y0 + 2) * 2, -1);
		// the node on the side that leaves sample (x, y) along x, or along y when upward; -1 uncut
		auto crossing = [&](int x, int y, int upward)
		{
			const int here = h.at(x, y), there = upward ? h.at(x, y + 1) : h.at(x + 1, y);
			if (!isCut(here, there))
				return -1;
			int &node = crossings[((size_t)(y - y0) * stride + (x - x0)) * 2 + upward];
			if (node < 0)
			{
				node = (int)line.nodes.size();
				line.nodes.push_back(lineNode((x + (upward ? 0.0f : 0.5f)) * CELL, (y + (upward ? 0.5f : 0.0f)) * CELL,
					(std::max)(here, there) * HEIGHT_STEP, (std::min)(here, there) * HEIGHT_STEP));
			}
			return node;
		};
		for (int y = y0; y <= y1; ++y)
			for (int x = x0; x <= x1; ++x)
			{
				// the sides in turn round the cell
				const int side[4] = { crossing(x, y, 0), crossing(x + 1, y, 1), crossing(x, y + 1, 0), crossing(x, y, 1) };
				int cut[4], cuts = 0;
				for (int k = 0; k < 4; ++k)
					if (side[k] >= 0)
						cut[cuts++] = side[k];
				if (cuts == 2)
					joinNodes(line, h, x, y, cut[0], cut[1]);
				else if (cuts == 4)
				{
					// two corners cut off, the pair that lies farther apart
					const int first = TerrainSubdivide::risesAlongDiagonal(h, x, y) ? 1 : 0;
					joinNodes(line, h, x, y, side[first], side[first + 1]);
					joinNodes(line, h, x, y, side[first + 2], side[(first + 3) & 3]);
				}
				else if (cuts != 0)
				{
					float top = line.nodes[cut[0]].top, foot = line.nodes[cut[0]].foot;
					for (int k = 1; k < cuts; ++k)
					{
						top = (std::max)(top, line.nodes[cut[k]].top);
						foot = (std::min)(foot, line.nodes[cut[k]].foot);
					}
					if (cuts == 1)	// it runs out here, halfway down (TerrainSubdivide::walledHeight)
						top = foot = 0.5f * (top + foot);
					const int middle = (int)line.nodes.size();
					line.nodes.push_back(lineNode((x + 0.5f) * CELL, (y + 0.5f) * CELL, top, foot));
					for (int k = 0; k < cuts; ++k)
						joinNodes(line, h, x, y, cut[k], middle);
				}
			}
		settle(line);
		return line;
	}

	// A rock ----------------------------------------------------------------------------------------

	/** A short list that never touches the heap.  Cutting a rock goes through hundreds of them, and in the game
		every allocation waits on one lock: as vectors they were nearly all the time a wall took to grow.  What
		does not fit is left out, which costs a face a corner. */
	template <typename Item, int MOST>
	class ShortList
	{
	public:
		ShortList() : m_count(0) {}
		ShortList(const Item *first, const Item *last) : m_count(0) { append(first, last); }
		ShortList(std::initializer_list<Item> items) : m_count(0) { append(items.begin(), items.end()); }
		ShortList(const ShortList &other) : m_count(0) { append(other.begin(), other.end()); }
		ShortList &operator=(const ShortList &other)
		{
			m_count = (int)(std::copy(other.begin(), other.end(), m_items) - m_items);
			return *this;
		}

		size_t size() const { return (size_t)m_count; }
		bool empty() const { return m_count == 0; }
		Item *begin() { return m_items; }
		Item *end() { return m_items + m_count; }
		const Item *begin() const { return m_items; }
		const Item *end() const { return m_items + m_count; }
		const Item &operator[](size_t i) const { return m_items[i]; }
		const Item &back() const { return m_items[m_count - 1]; }
		void push_back(const Item &item)
		{
			if (m_count < MOST)
				m_items[m_count++] = item;
		}
		void endAt(const Item *end) { m_count = (int)(end - m_items); }

	private:
		int m_count;
		Item m_items[MOST];

		void append(const Item *first, const Item *last)
		{
			for (; first != last; ++first)
				push_back(*first);
		}
	};

	const int MOST_FACES = 24;		///< a box's six and one for each of a boulder's chips
	const int MOST_SIDES = 24;		///< a box's four, and a chip adds one to a face at most
	typedef ShortList<Point, MOST_SIDES> Face;
	typedef ShortList<Tone, MOST_SIDES> Tones;
	typedef ShortList<Face, MOST_FACES> Solid;

	/// Newell's normal, unit length.
	inline Point facing(const Face &face)
	{
		Point normal = { 0.0f, 0.0f, 0.0f };
		for (size_t i = 0; i < face.size(); ++i)
		{
			const Point &a = face[i], &b = face[(i + 1) % face.size()];
			normal.x += (a.y - b.y) * (a.z + b.z);
			normal.y += (a.z - b.z) * (a.x + b.x);
			normal.z += (a.x - b.x) * (a.y + b.y);
		}
		const float length = std::sqrt(normal.x * normal.x + normal.y * normal.y + normal.z * normal.z);
		const float scale = length > 0.0f ? 1.0f / length : 0.0f;
		const Point unit = { normal.x * scale, normal.y * scale, normal.z * scale };
		return unit;
	}

	inline Solid box(const Point &low, const Point &high)
	{
		const float x0 = low.x, y0 = low.y, z0 = low.z, x1 = high.x, y1 = high.y, z1 = high.z;
		return Solid{
			{ { x0, y0, z0 }, { x0, y1, z0 }, { x1, y1, z0 }, { x1, y0, z0 } },
			{ { x0, y0, z1 }, { x1, y0, z1 }, { x1, y1, z1 }, { x0, y1, z1 } },
			{ { x0, y0, z0 }, { x1, y0, z0 }, { x1, y0, z1 }, { x0, y0, z1 } },
			{ { x1, y1, z0 }, { x0, y1, z0 }, { x0, y1, z1 }, { x1, y1, z1 } },
			{ { x0, y1, z0 }, { x0, y0, z0 }, { x0, y0, z1 }, { x0, y1, z1 } },
			{ { x1, y0, z0 }, { x1, y1, z0 }, { x1, y1, z1 }, { x1, y0, z1 } } };
	}

	/// Everything past the plane normal . point = reach broken off the solid, and the break closed.
	inline void chip(Solid &solid, Point normal, float reach)
	{
		const float SAME_POINT = 1e-4f;
		const float length = std::sqrt(normal.x * normal.x + normal.y * normal.y + normal.z * normal.z);
		normal.x /= length;
		normal.y /= length;
		normal.z /= length;
		reach /= length;
		const int MOST_CROSSINGS = 2 * MOST_FACES;
		Solid kept;
		ShortList<Point, MOST_CROSSINGS> rim;
		for (const Face &face : solid)
		{
			Face outline;
			for (size_t i = 0; i < face.size(); ++i)
			{
				const Point &here = face[i], &there = face[(i + 1) % face.size()];
				const float a = here.x * normal.x + here.y * normal.y + here.z * normal.z - reach;
				const float b = there.x * normal.x + there.y * normal.y + there.z * normal.z - reach;
				if (a <= 0.0f)
					outline.push_back(here);
				if ((a < 0.0f && b > 0.0f) || (b < 0.0f && a > 0.0f))
				{
					const float share = a / (a - b);
					const Point point = { blended(here.x, there.x, share), blended(here.y, there.y, share), blended(here.z, there.z, share) };
					outline.push_back(point);
					rim.push_back(point);
				}
			}
			if (outline.size() >= 3)
				kept.push_back(outline);
		}
		if (rim.size() >= 3)
		{
			Point middle = { 0.0f, 0.0f, 0.0f };
			for (const Point &point : rim)
			{
				middle.x += point.x / rim.size();
				middle.y += point.y / rim.size();
				middle.z += point.z / rim.size();
			}
			Point side = { normal.y, -normal.x, 0.0f };
			if (std::fabs(normal.z) >= 0.9f)
			{
				side.x = 0.0f;
				side.y = normal.z;
				side.z = -normal.y;
			}
			// not unit length, and only the order of the turns matters
			const Point other = { normal.y * side.z - normal.z * side.y, normal.z * side.x - normal.x * side.z,
				normal.x * side.y - normal.y * side.x };
			ShortList<std::pair<float, Point>, MOST_CROSSINGS> turned;
			for (const Point &point : rim)
			{
				const float x = point.x - middle.x, y = point.y - middle.y, z = point.z - middle.z;
				turned.push_back(std::make_pair(std::atan2(x * other.x + y * other.y + z * other.z,
					x * side.x + y * side.y + z * side.z), point));
			}
			std::sort(turned.begin(), turned.end(), [](const std::pair<float, Point> &a, const std::pair<float, Point> &b) { return a.first < b.first; });
			Face cap;
			for (const std::pair<float, Point> &next : turned)
			{
				const Point &point = next.second;
				if (cap.empty() || std::fabs(point.x - cap.back().x) > SAME_POINT || std::fabs(point.y - cap.back().y) > SAME_POINT
						|| std::fabs(point.z - cap.back().z) > SAME_POINT)
					cap.push_back(point);
			}
			if (cap.size() >= 3)
				kept.push_back(cap);
		}
		solid = kept;
	}

	/// A quarried block: x along the wall, y out of it, its back in the hill and left open unless it looks over the rim.
	inline Solid block(Rolls &rolls, float width, float front, float low, float high, bool backed)
	{
		const float half = 0.5f * width, tall = high - low, waist = 0.5f * (low + high);
		Solid faces = box({ -half, -BACK_DEPTH, low }, { half, front, high });
		const float yaw = rolls.between(-0.22f, 0.22f);
		const float lean = rolls.between(0.02f, 0.16f);
		chip(faces, { yaw, 1.0f, lean }, front * std::cos(yaw) - std::fabs(yaw) * half * 0.4f + lean * waist);
		for (float side : { -1.0f, 1.0f })
		{
			const float slant = rolls.between(0.45f, 1.5f);
			const float tilt = rolls.between(-0.3f, 0.4f);
			chip(faces, { side * slant, 1.0f, tilt },
				slant * half + front - rolls.between(0.15f, 0.55f) * (std::min)(width, 8.0f) + tilt * waist);
		}
		const float crown = rolls.between(0.5f, 1.6f);
		const float swing = rolls.between(-0.35f, 0.35f);
		chip(faces, { swing, 1.0f, crown }, front + crown * high - rolls.between(0.12f, 0.35f) * (std::min)(tall, 7.0f) * crown);
		if (rolls.happens(0.6f))
		{
			const float side = rolls.happens(0.5f) ? -1.0f : 1.0f;
			const float across = side * rolls.between(0.6f, 1.2f);
			const float up = rolls.between(0.5f, 1.2f);
			chip(faces, { across, 1.0f, up }, half * 0.75f + front + 0.8f * high - rolls.between(0.1f, 0.35f) * width);
		}
		if (backed)
			return faces;
		faces.endAt(std::remove_if(faces.begin(), faces.end(), [](const Face &face)
		{
			const Point normal = facing(face);
			return normal.y < -0.4f && normal.z < 0.4f;
		}));
		return faces;
	}

	inline Solid boulder(Rolls &rolls, float size)
	{
		const int CHIPS = 15;
		const float GOLDEN_ANGLE = 2.39996f;
		const float wide = size * rolls.between(0.95f, 1.35f);
		const float deep = size * rolls.between(0.8f, 1.1f);
		const float tall = size * rolls.between(0.6f, 0.85f);
		Solid faces = box({ -1.0f, -1.0f, -1.0f }, { 1.0f, 1.0f, 1.0f });
		for (int i = 0; i < CHIPS; ++i)
		{
			const float up = 1.0f - (2 * i + 1) / (float)CHIPS;
			const float turn = i * GOLDEN_ANGLE + rolls.between(-0.35f, 0.35f);
			const float flat = std::sqrt(1.0f - up * up);
			chip(faces, { flat * std::cos(turn), flat * std::sin(turn), up }, rolls.between(0.76f, 0.98f));
		}
		for (Face &face : faces)
			for (Point &point : face)
			{
				point.x *= wide;
				point.y *= deep;
				point.z *= tall;
			}
		return faces;
	}

	/// A block that broke off and came to lie tipped over, about size long each way from its middle.
	inline Solid slab(Rolls &rolls, float size)
	{
		const int CHIPS = 6;
		const float CORNER = 3.0f;		// how far out a box's corner lies when every half side counts one
		const float wide = size * rolls.between(0.8f, 1.0f);
		const float deep = size * rolls.between(0.45f, 0.75f);
		const float tall = size * rolls.between(0.3f, 0.5f);
		const float heel = rolls.between(-0.55f, 0.55f), pitch = rolls.between(-0.45f, 0.45f);
		Solid faces = box({ -1.0f, -1.0f, -1.0f }, { 1.0f, 1.0f, 1.0f });
		for (int i = 0; i < CHIPS; ++i)
		{
			const Point corner = { rolls.happens(0.5f) ? 1.0f : -1.0f, rolls.happens(0.5f) ? 1.0f : -1.0f, rolls.happens(0.5f) ? 1.0f : -1.0f };
			const Point normal = { corner.x * rolls.between(0.4f, 1.6f), corner.y * rolls.between(0.4f, 1.6f), corner.z * rolls.between(0.3f, 1.2f) };
			const float whole = std::fabs(normal.x) + std::fabs(normal.y) + std::fabs(normal.z);
			chip(faces, normal, whole * rolls.between(1.9f, 2.7f) / CORNER);
		}
		for (Face &face : faces)
			for (Point &point : face)
			{
				const Point flat = { point.x * wide, point.y * deep, point.z * tall };
				const float up = flat.y * std::sin(pitch) + flat.z * std::cos(pitch);
				point.x = flat.x * std::cos(heel) - up * std::sin(heel);
				point.y = flat.y * std::cos(pitch) - flat.z * std::sin(pitch);
				point.z = flat.x * std::sin(heel) + up * std::cos(heel);
			}
		return faces;
	}

	// The wall --------------------------------------------------------------------------------------

	inline Tone tinted(const Tone &tone, float by)
	{
		const Tone result = { (std::min)(1.0f, tone.red * by), (std::min)(1.0f, tone.green * by), (std::min)(1.0f, tone.blue * by) };
		return result;
	}

	inline Tone blendedTone(const Tone &from, const Tone &to, float share)
	{
		share = clamped(share, 0.0f, 1.0f);
		const Tone result = { blended(from.red, to.red, share), blended(from.green, to.green, share), blended(from.blue, to.blue, share) };
		return result;
	}

	inline Flat swung(const Flat &out, float by)
	{
		const Flat result = { out.x * std::cos(by) - out.y * std::sin(by), out.x * std::sin(by) + out.y * std::cos(by) };
		return result;
	}

	/// Where the rock's layers part between two heights: level lines that run on from rock to rock.
	inline std::vector<float> layers(float x, float y, float low, float high)
	{
		const float LEAST_LAYER = 4.0f;
		const float sway = (noise(FIELD_LAYER_SWAY, x / 70.0f, y / 70.0f) - 0.5f) * 8.0f;
		std::vector<float> levels;
		for (int k = (int)std::floor(low / BAND_HEIGHT) - 1; k <= (int)std::ceil(high / BAND_HEIGHT) + 1; ++k)
		{
			const float level = k * BAND_HEIGHT + Rolls({ FIELD_LAYERS, k }).between(-BAND_JITTER, BAND_JITTER) + sway;
			if (level > low + LEAST_LAYER && level < high - LEAST_LAYER)
				levels.push_back(level);
		}
		return levels;
	}

	/// Grows the rocks and the turf of one stretch at a time into a mesh.
	class Grower
	{
	public:
		Grower(const Heights &heights, const Stone &stone, const Line &line, Mesh &mesh)
			: m_heights(heights), m_stone(stone), m_line(line), m_mesh(mesh) {}

		void grow(const Piece &piece)
		{
			const Node &start = m_line.nodes[piece.start], &end = m_line.nodes[piece.end];
			const float length = std::sqrt((end.at.x - start.at.x) * (end.at.x - start.at.x) + (end.at.y - start.at.y) * (end.at.y - start.at.y));
			// where the smoothing took the line is left out of the seed: a nudge of it rolls no new rocks
			Rolls rolls({ piece.cellX, piece.cellY, (int)(start.home.x * 2.0f), (int)(start.home.y * 2.0f) });
			addBacking(piece);
			addLid(piece);
			const int columns = length > 7.0f || rolls.happens(0.4f) ? 2 : 1;
			for (int i = 0; i < columns; ++i)
				addColumn(piece, rolls, (i + 0.5f + rolls.between(-0.3f, 0.3f)) / columns);
			addRimStones(piece, rolls);
			addFootStones(piece, rolls);
			for (const Node *node : { &start, &end })
				if (node->neighbours == 1)
					addRubble(*node, rolls);
		}

		/// Here and there a rock on a cell of a ledge, with smaller ones beside it.
		void strew(int cellX, int cellY, int percent)
		{
			const int MOST_BESIDE = 3;
			Rolls rolls({ FIELD_STREWN, cellX, cellY });
			if (!rolls.happens(0.01f * percent * noise(FIELD_STREWN, cellX / 2.5f, cellY / 2.5f)))
				return;
			const int beside = (int)rolls.between(0.0f, MOST_BESIDE + 1.0f);
			for (int i = 0; i <= beside; ++i)
			{
				const float size = i == 0 ? rolls.between(1.6f, 4.0f) : rolls.between(0.6f, 1.6f);
				const float x = (cellX + rolls.between(0.0f, 1.0f)) * CELL, y = (cellY + rolls.between(0.0f, 1.0f)) * CELL;
				const bool broken = i == 0 && rolls.happens(0.3f);
				const Solid solid = broken ? slab(rolls, size) : boulder(rolls, size);
				addFallen(rolls, solid, size, x, y, rolls.between(0.05f, 0.35f));
			}
		}

		/** Sets a solid down.  out is the way its y looks; foot and top the heights its tones run
			between; rim how much of the sunlit tone a face that looks up takes. */
		void place(const Solid &solid, const Point &at, const Flat &out, float foot, float top, float tint, float rim)
		{
			const float tall = (std::max)(top - foot, 1.0f);
			for (const Face &face : solid)
			{
				Face placed;
				for (const Point &point : face)
				{
					const Point moved = { at.x + point.x * out.y + point.y * out.x, at.y - point.x * out.x + point.y * out.y, at.z + point.z };
					placed.push_back(moved);
				}
				const Point normal = facing(placed);
				if (normal.z < LOOKS_DOWN)
					continue;
				Tones tones;
				for (const Point &point : placed)
				{
					const float share = (point.z - foot) / tall;
					Tone tone = blendedTone(m_stone.deep, m_stone.face, 0.25f + share * 1.1f);
					tone = blendedTone(tone, m_stone.rim, rim * (std::max)(0.0f, normal.z) + 0.35f * (std::max)(0.0f, share - 0.7f));
					tones.push_back(tinted(tone, tint * (0.72f + 0.28f * clamped(share * 3.0f, 0.0f, 1.0f))));
				}
				addFace(placed, normal, tones);
			}
		}

	private:
		struct Spot { float x, y, top, foot; Flat out; };

		const Heights &m_heights;
		const Stone &m_stone;
		const Line &m_line;
		Mesh &m_mesh;

		/// The rock texture is laid on the face's own plane, so no side of a block is smeared.
		void addFace(const Face &face, const Point &normal, const Tones &tones)
		{
			const float LIES_FLAT = 0.75f;
			const size_t first = m_mesh.rocks.size();
			if (m_mesh.indices.size() + 3 * (face.size() - 2) > MOST_INDICES)
			{
				m_mesh.full = true;
				return;
			}
			const float level = std::sqrt(normal.x * normal.x + normal.y * normal.y);
			const bool flat = std::fabs(normal.z) > LIES_FLAT || level <= 0.0f;
			for (size_t i = 0; i < face.size(); ++i)
			{
				const Point &at = face[i];
				const float along = flat ? at.x : (at.y * normal.x - at.x * normal.y) / level;
				const float across = flat ? at.y : at.z;
				const RockVertex vertex = { at, normal, tones[i], along / SHEET_SIZE, across / SHEET_SIZE };
				m_mesh.rocks.push_back(vertex);
			}
			for (size_t i = 2; i < face.size(); ++i)
			{
				m_mesh.indices.push_back((unsigned short)first);
				m_mesh.indices.push_back((unsigned short)(first + i - 1));
				m_mesh.indices.push_back((unsigned short)(first + i));
			}
		}

		Spot spotAt(const Piece &piece, float share) const
		{
			const Node &start = m_line.nodes[piece.start], &end = m_line.nodes[piece.end];
			const float outX = blended(start.outward.x, end.outward.x, share), outY = blended(start.outward.y, end.outward.y, share);
			const float length = std::sqrt(outX * outX + outY * outY);
			Spot spot = { blended(start.at.x, end.at.x, share), blended(start.at.y, end.at.y, share),
				blended(start.top, end.top, share), blended(start.foot, end.foot, share), piece.outward };
			if (length > 0.0f)
			{
				spot.out.x = outX / length;
				spot.out.y = outY / length;
			}
			return spot;
		}

		/// The lowest corner under a point, so that a stone at the foot never floats.
		float lowGround(float x, float y) const
		{
			const int cellX = (int)std::floor(x / CELL), cellY = (int)std::floor(y / CELL);
			const int one = (std::min)(m_heights.at(cellX, cellY), m_heights.at(cellX + 1, cellY));
			const int other = (std::min)(m_heights.at(cellX, cellY + 1), m_heights.at(cellX + 1, cellY + 1));
			return (std::min)(one, other) * HEIGHT_STEP;
		}

		/** The plateau as it is drawn under the lid's back edge.  Where a cut runs through that cell too, what the
			corners say that lie on the plateau and not over or under a cut, or its rim's height top when none does. */
		float plateau(float x, float y, float top) const
		{
			const int cellX = (int)std::floor(x / CELL), cellY = (int)std::floor(y / CELL);
			const int c[4] = { m_heights.at(cellX, cellY), m_heights.at(cellX + 1, cellY),
				m_heights.at(cellX + 1, cellY + 1), m_heights.at(cellX, cellY + 1) };
			bool cut = false;
			for (int k = 0; k < 4; ++k)
				cut = cut || isCut(c[k], c[(k + 1) & 3]);
			if (cut)
			{
				const float shareX = x / CELL - cellX, shareY = y / CELL - cellY;
				const float weight[4] = { (1.0f - shareX) * (1.0f - shareY), shareX * (1.0f - shareY), shareX * shareY, (1.0f - shareX) * shareY };
				float sum = 0.0f, weights = 0.0f;
				for (int k = 0; k < 4; ++k)
					if (std::fabs(c[k] * HEIGHT_STEP - top) < TerrainSubdivide::STEEP_END * HEIGHT_STEP)
					{
						sum += weight[k] * c[k] * HEIGHT_STEP;
						weights += weight[k];
					}
				return weights > 0.0f ? sum / weights : top;
			}
			const float half = 0.5f * CELL;
			const int x2 = (int)std::floor(x / half), y2 = (int)std::floor(y / half);
			const float across = x / half - x2, up = y / half - y2;
			const auto drawn = [&](int alongX, int alongY) { return TerrainSubdivide::height(m_heights, x2 + alongX, y2 + alongY, false); };
			return HEIGHT_STEP * blended(blended(drawn(0, 0), drawn(1, 0), across), blended(drawn(0, 1), drawn(1, 1), across), up);
		}

		/// Dark rock behind the blocks, so that a gap between two of them shows a crack and no hill.
		void addBacking(const Piece &piece)
		{
			const int STEPS = 2, RISES = 3;
			Point grid[STEPS + 1][RISES + 1];
			for (int i = 0; i <= STEPS; ++i)
			{
				const Spot spot = spotAt(piece, i / (float)STEPS);
				for (int j = 0; j <= RISES; ++j)
				{
					const float share = j / (float)RISES;
					const float z = blended(spot.foot - ROOT, spot.top - 0.8f, share);
					const float push = 0.9f - 0.5f * share + 0.8f * noise(FIELD_BACKING, (spot.x + z) / 5.0f, (spot.y - z) / 5.0f);
					const Point point = { spot.x + spot.out.x * push, spot.y + spot.out.y * push, z };
					grid[i][j] = point;
				}
			}
			const Tone dark = tinted(m_stone.deep, 0.62f);
			const Tones tones = { dark, dark, dark, dark };
			for (int i = 0; i < STEPS; ++i)
				for (int j = 0; j < RISES; ++j)
				{
					Face face = { grid[i][j], grid[i + 1][j], grid[i + 1][j + 1], grid[i][j + 1] };
					Point normal = facing(face);
					if (normal.x * piece.outward.x + normal.y * piece.outward.y < 0.0f)
					{
						std::reverse(face.begin(), face.end());
						normal = facing(face);
					}
					addFace(face, normal, tones);
				}
		}

		/// The plateau's own ground carried out over the rocks, with a torn edge.
		void addLid(const Piece &piece)
		{
			const int STEPS = 4, ROWS = 3;
			const float LEAST_TURF = 5.6f;		// of it is left where it is torn back farthest
			Point before[ROWS] = {};
			for (int i = 0; i <= STEPS; ++i)
			{
				const Spot spot = spotAt(piece, i / (float)STEPS);
				const float torn = noise(FIELD_TORN_FINE, spot.x / 4.5f, spot.y / 4.5f) * 4.0f
					+ noise(FIELD_TORN_BROAD, spot.x / 13.0f, spot.y / 13.0f) * 8.0f - 5.5f;
				const float reach = clamped(torn, LEAST_TURF - LID_BACK, (spot.top - spot.foot) * 0.2f);
				const float backX = spot.x - spot.out.x * LID_BACK, backY = spot.y - spot.out.y * LID_BACK;
				const Point here[ROWS] = {
					{ backX, backY, plateau(backX, backY, spot.top) + LID_RISE },
					{ spot.x + spot.out.x * (reach - 1.6f), spot.y + spot.out.y * (reach - 1.6f), spot.top + 0.28f },
					{ spot.x + spot.out.x * reach, spot.y + spot.out.y * reach, spot.top - 0.75f } };
				for (int row = 0; i > 0 && row + 1 < ROWS; ++row)
				{
					Lid lid = { { before[row], before[row + 1], here[row + 1], here[row] }, piece.cellX, piece.cellY };
					if (facing(Face(lid.corner, lid.corner + 4)).z < 0.0f)
						std::swap(lid.corner[1], lid.corner[3]);
					m_mesh.lids.push_back(lid);
				}
				std::copy(here, here + ROWS, before);
			}
		}

		/// How far the rim has come down here, 0 to 1; what fell lies at the foot of the same place.
		static float wornAt(const Spot &spot) { return noise(FIELD_WORN, spot.x / 17.0f, spot.y / 17.0f); }

		/// One stack of blocks from the foot to the rim, parted where the rock's layers are.
		void addColumn(const Piece &piece, Rolls &rolls, float share)
		{
			const Spot spot = spotAt(piece, share);
			const float drop = spot.top - spot.foot;
			if (drop < 3.0f)
				return;
			const float tall = (std::min)(1.0f, drop / 30.0f);		// a low step has small rocks
			const float bold = noise(FIELD_BOLD, spot.x / 16.0f, spot.y / 16.0f);
			const bool buttress = rolls.happens(0.22f);
			float width = rolls.between(1.5f, 7.0f);
			if (buttress)
				width += rolls.between(3.0f, 6.0f);
			width = 4.0f + width * tall;
			const float front = (std::min)(MOST_FRONT, 0.9f + (8.0f * bold * bold + rolls.between(-1.4f, 2.6f) + (buttress ? 1.6f : 0.0f)) * tall);
			// crags that look over the plateau, blocks the turf hides, and gaps where the rim has come down
			const float crag = noise(FIELD_CRAG, spot.x / 15.0f, spot.y / 15.0f);
			const float rise = blended(-3.5f, 6.5f, clamped(1.7f * crag - 0.35f, 0.0f, 1.0f)) + rolls.between(-1.6f, 1.6f);
			const float head = spot.top + (rise - 7.0f * (std::max)(0.0f, wornAt(spot) - 0.5f) * rolls.between(0.4f, 2.0f)) * tall;
			const float tint = rolls.between(0.84f, 1.1f);

			std::vector<float> edges(1, spot.foot - ROOT);
			for (float level : layers(spot.x, spot.y, spot.foot, head))
				if (rolls.happens(0.6f))
					edges.push_back(level + rolls.between(-0.8f, 0.8f));
			edges.push_back(head);
			float setback = 0.0f;
			for (size_t i = 0; i + 1 < edges.size(); ++i)
			{
				setback += rolls.between(-0.4f, 2.0f);
				const float least = rolls.between(0.4f, 0.4f + 2.2f * tall);	// not one plane for all the blocks that stand far back
				const float blockWidth = width * rolls.between(0.88f, 1.08f);
				const float blockFront = (std::max)(least, front - setback + rolls.between(-0.8f, 0.8f));
				addBlock(rolls, spot, 0.0f, 0.2f, blockWidth, blockFront, edges[i], edges[i + 1], tint * rolls.between(0.92f, 1.06f), 0.45f);
			}
			if (drop <= 16.0f)
				return;
			if (rolls.happens(0.16f))		// a splinter that breaks a wide flat face
			{
				const float slide = rolls.between(-5.0f, 5.0f);
				const float splinterWidth = rolls.between(2.4f, 4.6f);
				const float splinterFront = front + rolls.between(0.3f, 1.7f);
				const float high = spot.foot + (std::min)(TALLEST_BLOCK, drop * rolls.between(0.5f, 1.02f));
				addBlock(rolls, spot, slide, 0.25f, splinterWidth, splinterFront, spot.foot - ROOT, high, tint * rolls.between(0.9f, 1.1f), 0.7f);
			}
			if (rolls.happens(0.42f))		// a lower shoulder in front of it
			{
				const float high = spot.foot + (std::min)(TALLEST_BLOCK, drop * rolls.between(0.15f, 0.62f));
				const float slide = rolls.between(-4.0f, 4.0f);
				const float shoulderWidth = rolls.between(5.0f, 8.5f);
				const float shoulderFront = front + rolls.between(1.0f, 2.8f);
				addBlock(rolls, spot, slide, 0.3f, shoulderWidth, shoulderFront, spot.foot - ROOT, high, tint * 0.97f, 0.6f);
			}
		}

		void addBlock(Rolls &rolls, const Spot &spot, float slide, float mostSwing, float width, float front, float low, float high, float tint, float rim)
		{
			const Solid solid = block(rolls, width, front, low, high, high > spot.top);
			const Point at = { spot.x - spot.out.y * slide, spot.y + spot.out.x * slide, 0.0f };
			place(solid, at, swung(spot.out, rolls.between(-mostSwing, mostSwing)), spot.foot, spot.top, tint, rim);
		}

		/// Sets a loose rock down, turned any way; sunk is how much of its size its middle stands over the ground.
		void addLoose(Rolls &rolls, const Solid &solid, float size, float x, float y, float ground, float sunk, float foot, float top)
		{
			const float turn = rolls.between(0.0f, FULL_TURN);
			const Flat out = { std::cos(turn), std::sin(turn) };
			const Point at = { x, y, ground + size * sunk };
			place(solid, at, out, foot, top, rolls.between(0.84f, 1.1f), 0.65f);
		}

		/** Loose stones on the rim.  A wall that faces north is out of the player's sight, who looks north over it,
			and these are all that tells the drop: there they lie thicker and larger, though still in uneven heaps. */
		void addRimStones(const Piece &piece, Rolls &rolls)
		{
			const float hidden = clamped(1.6f * piece.outward.y, 0.0f, 1.0f);
			const int tries = 2 + (int)(3.0f * hidden + 0.5f);
			for (int i = 0; i < tries; ++i)
			{
				const Spot spot = spotAt(piece, rolls.between(0.0f, 1.0f));
				const float crowd = noise(FIELD_RIM_CROWD, spot.x / 19.0f, spot.y / 19.0f);
				const float drop = spot.top - spot.foot;
				if (drop < 5.0f || !rolls.happens(1.5f * crowd * crowd + 0.3f * hidden))
					continue;
				const bool broken = drop > 16.0f && rolls.happens(0.3f);
				const float size = broken ? rolls.between(3.0f, 6.0f)
					: rolls.between(1.0f, 2.4f) + (4.0f * crowd * crowd + 1.5f * hidden) * rolls.between(0.0f, 1.0f);
				const float off = rolls.between(-3.0f, 2.4f);
				const Solid solid = broken ? slab(rolls, size) : boulder(rolls, size);
				addLoose(rolls, solid, size, spot.x + spot.out.x * off, spot.y + spot.out.y * off, spot.top, rolls.between(0.05f, 0.3f),
					spot.top - 5.0f * size, spot.top + size);
			}
		}

		/// Loose stones all along the wall, and a heap with a slab or two in it where the rim has come down.
		void addFootStones(const Piece &piece, Rolls &rolls)
		{
			const float WIDEST = 1.35f;		// a boulder's half length for its size
			for (int i = 0; i < 7; ++i)
			{
				const Spot spot = spotAt(piece, rolls.between(0.0f, 1.0f));
				const float crowd = noise(FIELD_FOOT_CROWD, spot.x / 26.0f, spot.y / 26.0f);
				const float heap = clamped(3.0f * wornAt(spot) - 1.4f, 0.0f, 1.0f);
				const float high = (std::min)(1.0f, (spot.top - spot.foot) / 25.0f);
				if (!rolls.happens((std::max)(1.2f * crowd * crowd, heap) * high))
					continue;
				const bool broken = rolls.happens(0.16f * heap * high);
				float size = broken ? rolls.between(3.5f, 6.5f) : rolls.between(0.6f, 1.7f);
				if (!broken && rolls.happens(0.35f))
					size += rolls.between(0.8f, 2.8f);
				const float strewn = 4.5f + size * 0.5f + rolls.between(0.0f, 5.5f) * (1.2f - (std::min)(size, 3.0f) / 3.4f);
				const float off = (std::min)(strewn, MOST_DEBRIS - WIDEST * size);
				const Solid solid = broken ? slab(rolls, size) : boulder(rolls, size);
				addFallen(rolls, solid, size, spot.x + spot.out.x * off, spot.y + spot.out.y * off, rolls.between(0.05f, 0.3f));
			}
		}

		/// Fallen rocks where a wall runs out beside a ramp, so that it does not stop like a cut plank.
		void addRubble(const Node &node, Rolls &rolls)
		{
			for (int i = 0; i < 7; ++i)
			{
				const float size = rolls.between(1.4f, 4.2f);
				const float away = rolls.between(0.0f, 6.5f);
				const float turn = rolls.between(0.0f, FULL_TURN);
				const Solid solid = boulder(rolls, size);
				addFallen(rolls, solid, size, node.at.x + away * std::cos(turn), node.at.y + away * std::sin(turn), rolls.between(0.2f, 0.6f));
			}
		}

		void addFallen(Rolls &rolls, const Solid &solid, float size, float x, float y, float sunk)
		{
			const float ground = lowGround(x, y);
			addLoose(rolls, solid, size, x, y, ground, sunk, ground - size, ground + 3.0f * size);
		}
	};

	/** For every sample the chance in percent that loose rock lies in the cell it begins: none in a wall or within
		a cell of ground that units reach, the most on a ledge or a small summit, a little out on a wide one.  Units
		reach whatever the pathfinder leaves open from their entries, the samples of the start positions and of the
		bridges' ends; it shuts the cells a cut runs through and those round them.  Without entries, as on a map
		still being made, any wide ground counts as reached. */
	inline std::vector<unsigned char> ledges(const Heights &h, const std::vector<int> &entries = {})
	{
		const size_t MOST_NARROW = 200;			// Canyon Fodder's largest summit has 137 cells, the ground round it 232000
		const int ENTRY_REACH = 4;				// a bridge ends on the shut cells of a rim
		const unsigned char CROWDED = 45, SPARSE = 3;
		enum { OPEN, SHUT, CUT, NARROW, WIDE, REACHED };
		const int across = h.width - 1, up = h.height - 1;
		std::vector<unsigned char> ground((size_t)h.width * h.height, OPEN), chance(ground.size(), 0);
		const auto around = [&](int cell, int reach, const auto &visit)
		{
			const int cellX = cell % h.width, cellY = cell / h.width;
			for (int y = (std::max)(cellY - reach, 0); y <= (std::min)(cellY + reach, up - 1); ++y)
				for (int x = (std::max)(cellX - reach, 0); x <= (std::min)(cellX + reach, across - 1); ++x)
					visit(y * h.width + x);
		};
		for (int y = 0; y < up; ++y)
			for (int x = 0; x < across; ++x)
			{
				const int corners[4] = { h.at(x, y), h.at(x + 1, y), h.at(x, y + 1), h.at(x + 1, y + 1) };
				if (!isCut(*std::min_element(corners, corners + 4), *std::max_element(corners, corners + 4)))
					continue;
				around(y * h.width + x, 1, [&](int cell) { ground[cell] = (std::max)(ground[cell], (unsigned char)SHUT); });
				ground[y * h.width + x] = CUT;
			}

		std::vector<int> patch;
		const auto fill = [&](int from, unsigned char kind)
		{
			patch.clear();
			const auto take = [&](int cell)
			{
				if (ground[cell] != OPEN)
					return;
				ground[cell] = kind;
				patch.push_back(cell);
			};
			take(from);
			for (size_t next = 0; next < patch.size(); ++next)
				around(patch[next], 1, take);
		};
		for (int entry : entries)
			around(entry, ENTRY_REACH, [&](int cell) { fill(cell, REACHED); });
		for (int y = 0; y < up; ++y)
			for (int x = 0; x < across; ++x)
			{
				fill(y * h.width + x, NARROW);
				if (patch.size() > MOST_NARROW)
					for (int cell : patch)
						ground[cell] = entries.empty() ? REACHED : WIDE;
			}

		for (int y = 0; y < up; ++y)
			for (int x = 0; x < across; ++x)
			{
				const int here = y * h.width + x;
				unsigned char widest = OPEN;
				around(here, 1, [&](int cell) { widest = (std::max)(widest, ground[cell]); });
				if (ground[here] != CUT && widest != REACHED)
					chance[here] = widest == WIDE ? SPARSE : CROWDED;
			}
		return chance;
	}

	/** The walls of cells x0..x1 by y0..y1, inclusive, and the loose rock on their ledges.  The line is traced
		REACH cells farther out, so cells grown together or chunk by chunk come out the same. */
	inline Mesh grown(const Heights &h, const Stone &stone, const std::vector<unsigned char> &ledge, int x0, int y0, int x1, int y1)
	{
		const Line line = traced(h, (std::max)(x0 - REACH, 0), (std::max)(y0 - REACH, 0),
			(std::min)(x1 + REACH, h.width - 2), (std::min)(y1 + REACH, h.height - 2));
		Mesh mesh;
		Grower grower(h, stone, line, mesh);
		for (const Piece &piece : line.pieces)
			if (piece.cellX >= x0 && piece.cellX <= x1 && piece.cellY >= y0 && piece.cellY <= y1)
				grower.grow(piece);
		for (int y = y0; y <= (std::min)(y1, h.height - 2); ++y)
			for (int x = x0; x <= (std::min)(x1, h.width - 2); ++x)
				if (const int percent = ledge[(size_t)y * h.width + x])
					grower.strew(x, y, percent);
		return mesh;
	}
}

#endif // CLIFF_WALLS_H
