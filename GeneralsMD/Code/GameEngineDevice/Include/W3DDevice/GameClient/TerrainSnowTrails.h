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

#pragma once

#include <math.h>
#include <string.h>
#include <vector>

namespace TerrainSnowTrails
{

const int TEXELS_PER_CELL = 4;
const int MAX_TEXTURE_SIDE = 2048;
const unsigned int FADE_INTERVAL_MS = 1500;
const unsigned char VEHICLE_TREAD_DEPTH = 150;
const unsigned char VEHICLE_BELLY_DEPTH = 38;
const unsigned char INFANTRY_STEP_DEPTH = 68;
const unsigned char STRUCTURE_FOOTPRINT_DEPTH = 115;
const float STRUCTURE_APRON_CELLS = 0.48f;
const unsigned char BASE_PATH_DEPTH = 78;
const float BASE_PATH_RADIUS_TEXELS = 1.25f;
const float BASE_PATH_MAX_DIST_CELLS = 36.0f;
const int BASE_PATH_SEGMENTS = 12;
const float VEHICLE_TRACK_OFFSET_RATIO = 0.62f;
const float VEHICLE_TREAD_RADIUS_RATIO = 0.28f;
const float VEHICLE_TREAD_RADIUS_MIN = 0.85f;
const float VEHICLE_TREAD_RADIUS_MAX = 3.2f;
const float INFANTRY_RADIUS_TEXELS = 0.82f;
const float INFANTRY_STRIDE_OFFSET_CELLS = 0.16f;

class Grid
{
public:
	Grid()
		: m_width(0)
		, m_height(0)
		, m_scaleX(0.0f)
		, m_scaleY(0.0f)
		, m_dirty(false)
		, m_dirtyMinX(0)
		, m_dirtyMinY(0)
		, m_dirtyMaxX(0)
		, m_dirtyMaxY(0)
		, m_fadeAccumMs(0)
	{
	}

	void init(int heightmapWidth, int heightmapHeight)
	{
		if (heightmapWidth <= 0 || heightmapHeight <= 0) {
			clear();
			return;
		}
		int w = heightmapWidth * TEXELS_PER_CELL;
		int h = heightmapHeight * TEXELS_PER_CELL;
		if (w > MAX_TEXTURE_SIDE) w = MAX_TEXTURE_SIDE;
		if (h > MAX_TEXTURE_SIDE) h = MAX_TEXTURE_SIDE;
		m_width = w;
		m_height = h;
		m_scaleX = (float)w / (float)heightmapWidth;
		m_scaleY = (float)h / (float)heightmapHeight;
		m_data.assign((size_t)w * h, 0);
		m_dirty = true;
		m_dirtyMinX = 0;
		m_dirtyMinY = 0;
		m_dirtyMaxX = w;
		m_dirtyMaxY = h;
		m_fadeAccumMs = 0;
	}

	void clear()
	{
		m_width = 0;
		m_height = 0;
		m_scaleX = 0.0f;
		m_scaleY = 0.0f;
		m_data.clear();
		m_dirty = false;
		m_fadeAccumMs = 0;
	}

	bool valid() const { return m_width > 0 && m_height > 0 && !m_data.empty(); }
	int width() const { return m_width; }
	int height() const { return m_height; }
	const unsigned char *data() const { return m_data.empty() ? NULL : m_data.data(); }
	bool isDirty() const { return m_dirty; }

	void clearDirty()
	{
		m_dirty = false;
		m_dirtyMinX = m_width;
		m_dirtyMinY = m_height;
		m_dirtyMaxX = 0;
		m_dirtyMaxY = 0;
	}

	void dirtyRect(int &minX, int &minY, int &maxX, int &maxY) const
	{
		minX = m_dirtyMinX;
		minY = m_dirtyMinY;
		maxX = m_dirtyMaxX;
		maxY = m_dirtyMaxY;
	}

	void stampDisk(float tx, float ty, float radiusTexels, unsigned char targetDepth)
	{
		if (!valid() || radiusTexels <= 0.05f || targetDepth == 0) {
			return;
		}
		const float outer = radiusTexels + 1.0f;
		int x0 = (int)floorf(tx - outer);
		int y0 = (int)floorf(ty - outer);
		int x1 = (int)ceilf(tx + outer);
		int y1 = (int)ceilf(ty + outer);
		if (x0 < 0) x0 = 0;
		if (y0 < 0) y0 = 0;
		if (x1 >= m_width) x1 = m_width - 1;
		if (y1 >= m_height) y1 = m_height - 1;
		if (x0 > x1 || y0 > y1) {
			return;
		}
		const float invRadius = 1.0f / radiusTexels;
		bool changed = false;
		for (int y = y0; y <= y1; ++y) {
			unsigned char *row = &m_data[(size_t)y * m_width];
			const float dy = ((float)y + 0.5f) - ty;
			for (int x = x0; x <= x1; ++x) {
				const float dx = ((float)x + 0.5f) - tx;
				const float dist = sqrtf(dx * dx + dy * dy) * invRadius;
				if (dist >= 1.25f) {
					continue;
				}
				float weight = 1.0f - (dist - 0.35f) / 0.90f;
				if (weight > 1.0f) weight = 1.0f;
				if (weight <= 0.0f) continue;
				weight = weight * weight * (3.0f - 2.0f * weight);
				const unsigned char val = (unsigned char)(weight * (float)targetDepth + 0.5f);
				if (val > row[x]) {
					row[x] = val;
					changed = true;
				}
			}
		}
		if (changed) {
			markDirty(x0, y0, x1 + 1, y1 + 1);
		}
	}

	void stampCapsule(float tx0, float ty0, float tx1, float ty1, float radiusTexels, unsigned char targetDepth)
	{
		if (!valid() || radiusTexels <= 0.05f || targetDepth == 0) {
			return;
		}
		const float outer = radiusTexels + 1.25f;
		const float minXf = tx0 < tx1 ? tx0 : tx1;
		const float maxXf = tx0 > tx1 ? tx0 : tx1;
		const float minYf = ty0 < ty1 ? ty0 : ty1;
		const float maxYf = ty0 > ty1 ? ty0 : ty1;
		int x0 = (int)floorf(minXf - outer);
		int y0 = (int)floorf(minYf - outer);
		int x1 = (int)ceilf(maxXf + outer);
		int y1 = (int)ceilf(maxYf + outer);
		if (x0 < 0) x0 = 0;
		if (y0 < 0) y0 = 0;
		if (x1 >= m_width) x1 = m_width - 1;
		if (y1 >= m_height) y1 = m_height - 1;
		if (x0 > x1 || y0 > y1) {
			return;
		}
		const float segX = tx1 - tx0;
		const float segY = ty1 - ty0;
		const float segLenSq = segX * segX + segY * segY;
		const float invRadius = 1.0f / radiusTexels;
		bool changed = false;
		for (int y = y0; y <= y1; ++y) {
			unsigned char *row = &m_data[(size_t)y * m_width];
			const float py = (float)y + 0.5f;
			for (int x = x0; x <= x1; ++x) {
				const float px = (float)x + 0.5f;
				float t = 0.0f;
				if (segLenSq > 1e-5f) {
					t = ((px - tx0) * segX + (py - ty0) * segY) / segLenSq;
					if (t < 0.0f) t = 0.0f;
					if (t > 1.0f) t = 1.0f;
				}
				const float dx = px - (tx0 + segX * t);
				const float dy = py - (ty0 + segY * t);
				const float dist = sqrtf(dx * dx + dy * dy) * invRadius;
				if (dist >= 1.35f) {
					continue;
				}
				float weight = 1.0f - (dist - 0.25f) / 1.10f;
				if (weight > 1.0f) weight = 1.0f;
				if (weight <= 0.0f) continue;
				weight = weight * weight * (3.0f - 2.0f * weight);
				const unsigned char val = (unsigned char)(weight * (float)targetDepth + 0.5f);
				if (val > row[x]) {
					row[x] = val;
					changed = true;
				}
			}
		}
		if (changed) {
			markDirty(x0, y0, x1 + 1, y1 + 1);
		}
	}

	void stampVehicle(float gridX, float gridY, float dirX, float dirY,
		float halfWidthCells, float halfLengthCells)
	{
		if (!valid()) {
			return;
		}
		const float len = sqrtf(dirX * dirX + dirY * dirY);
		const float fx = len > 1e-4f ? dirX / len : 1.0f;
		const float fy = len > 1e-4f ? dirY / len : 0.0f;
		const float rx = -fy;
		const float ry = fx;
		const float clampedWidth = halfWidthCells < 0.35f ? 0.35f : (halfWidthCells > 2.2f ? 2.2f : halfWidthCells);
		const float clampedLen = halfLengthCells < 0.35f ? 0.35f : (halfLengthCells > 2.6f ? 2.6f : halfLengthCells);
		const float treadOffset = clampedWidth * VEHICLE_TRACK_OFFSET_RATIO;
		float treadRadius = clampedWidth * VEHICLE_TREAD_RADIUS_RATIO * m_scaleX;
		if (treadRadius < VEHICLE_TREAD_RADIUS_MIN) treadRadius = VEHICLE_TREAD_RADIUS_MIN;
		if (treadRadius > VEHICLE_TREAD_RADIUS_MAX) treadRadius = VEHICLE_TREAD_RADIUS_MAX;
		const float stepAlong = clampedLen * 0.55f;
		for (int side = -1; side <= 1; side += 2) {
			const float ox = rx * treadOffset * (float)side;
			const float oy = ry * treadOffset * (float)side;
			stampCapsule(
				(gridX + ox - fx * stepAlong) * m_scaleX, (gridY + oy - fy * stepAlong) * m_scaleY,
				(gridX + ox + fx * stepAlong) * m_scaleX, (gridY + oy + fy * stepAlong) * m_scaleY,
				treadRadius, VEHICLE_TREAD_DEPTH);
		}
		stampCapsule(
			(gridX - fx * stepAlong * 0.5f) * m_scaleX, (gridY - fy * stepAlong * 0.5f) * m_scaleY,
			(gridX + fx * stepAlong * 0.5f) * m_scaleX, (gridY + fy * stepAlong * 0.5f) * m_scaleY,
			treadRadius * 1.15f, VEHICLE_BELLY_DEPTH);
	}

	void stampInfantry(float gridX, float gridY, float dirX, float dirY, int stepPhase)
	{
		if (!valid()) {
			return;
		}
		const float len = sqrtf(dirX * dirX + dirY * dirY);
		const float fx = len > 1e-4f ? dirX / len : 1.0f;
		const float fy = len > 1e-4f ? dirY / len : 0.0f;
		const float side = (stepPhase & 1) ? 1.0f : -1.0f;
		const float ox = -fy * INFANTRY_STRIDE_OFFSET_CELLS * side;
		const float oy = fx * INFANTRY_STRIDE_OFFSET_CELLS * side;
		stampDisk((gridX + ox) * m_scaleX, (gridY + oy) * m_scaleY, INFANTRY_RADIUS_TEXELS, INFANTRY_STEP_DEPTH);
	}

	void stampStructureBox(float gridX, float gridY, float dirX, float dirY,
		float halfLengthCells, float halfWidthCells)
	{
		if (!valid() || halfLengthCells <= 0.1f || halfWidthCells <= 0.1f) {
			return;
		}
		const float len = sqrtf(dirX * dirX + dirY * dirY);
		const float fx = len > 1e-4f ? dirX / len : 1.0f;
		const float fy = len > 1e-4f ? dirY / len : 0.0f;
		const float rx = -fy;
		const float ry = fx;
		const float padL = halfLengthCells + STRUCTURE_APRON_CELLS;
		const float padW = halfWidthCells + STRUCTURE_APRON_CELLS;
		const float extX = fabsf(fx) * padL + fabsf(rx) * padW;
		const float extY = fabsf(fy) * padL + fabsf(ry) * padW;
		int x0 = (int)floorf((gridX - extX) * m_scaleX);
		int y0 = (int)floorf((gridY - extY) * m_scaleY);
		int x1 = (int)ceilf((gridX + extX) * m_scaleX);
		int y1 = (int)ceilf((gridY + extY) * m_scaleY);
		if (x0 < 0) x0 = 0;
		if (y0 < 0) y0 = 0;
		if (x1 >= m_width) x1 = m_width - 1;
		if (y1 >= m_height) y1 = m_height - 1;
		if (x0 > x1 || y0 > y1) {
			return;
		}
		const float invScaleX = 1.0f / m_scaleX;
		const float invScaleY = 1.0f / m_scaleY;
		const float invApron = 1.0f / STRUCTURE_APRON_CELLS;
		bool changed = false;
		for (int y = y0; y <= y1; ++y) {
			unsigned char *row = &m_data[(size_t)y * m_width];
			const float dy = ((float)y + 0.5f) * invScaleY - gridY;
			for (int x = x0; x <= x1; ++x) {
				const float dx = ((float)x + 0.5f) * invScaleX - gridX;
				const float localL = fabsf(dx * fx + dy * fy) - halfLengthCells;
				const float localW = fabsf(dx * rx + dy * ry) - halfWidthCells;
				const float outsideL = localL > 0.0f ? localL : 0.0f;
				const float outsideW = localW > 0.0f ? localW : 0.0f;
				const float dist = sqrtf(outsideL * outsideL + outsideW * outsideW);
				if (dist >= STRUCTURE_APRON_CELLS) {
					continue;
				}
				float weight = 1.0f - dist * invApron;
				weight = weight * weight * (3.0f - 2.0f * weight);
				const unsigned char val = (unsigned char)(weight * (float)STRUCTURE_FOOTPRINT_DEPTH + 0.5f);
				if (val > row[x]) {
					row[x] = val;
					changed = true;
				}
			}
		}
		if (changed) {
			markDirty(x0, y0, x1 + 1, y1 + 1);
		}
	}

	void stampStructureCircle(float gridX, float gridY, float radiusCells)
	{
		if (!valid() || radiusCells <= 0.1f) {
			return;
		}
		stampDisk(gridX * m_scaleX, gridY * m_scaleY,
			(radiusCells + STRUCTURE_APRON_CELLS * 0.5f) * m_scaleX, STRUCTURE_FOOTPRINT_DEPTH);
	}

	void stampBasePath(float gx0, float gy0, float gx1, float gy1)
	{
		if (!valid()) {
			return;
		}
		const float dx = gx1 - gx0;
		const float dy = gy1 - gy0;
		const float dist = sqrtf(dx * dx + dy * dy);
		if (dist < 1.5f || dist > BASE_PATH_MAX_DIST_CELLS) {
			return;
		}
		const unsigned int h = (unsigned int)((int)gx0 * 73856093 ^ (int)gy0 * 19349663
			^ (int)gx1 * 83492791 ^ (int)gy1 * 297121507);
		const float bendSign = ((float)(h & 255u) * (1.0f / 255.0f) - 0.5f) * 0.28f;
		const float perpX = -dy / dist;
		const float perpY = dx / dist;
		const float cx = (gx0 + gx1) * 0.5f + perpX * (dist * bendSign);
		const float cy = (gy0 + gy1) * 0.5f + perpY * (dist * bendSign);
		float prevX = gx0 * m_scaleX;
		float prevY = gy0 * m_scaleY;
		for (int s = 1; s <= BASE_PATH_SEGMENTS; ++s) {
			const float t = (float)s / (float)BASE_PATH_SEGMENTS;
			const float u = 1.0f - t;
			const float px = (u * u * gx0 + 2.0f * u * t * cx + t * t * gx1) * m_scaleX;
			const float py = (u * u * gy0 + 2.0f * u * t * cy + t * t * gy1) * m_scaleY;
			stampCapsule(prevX, prevY, px, py, BASE_PATH_RADIUS_TEXELS, BASE_PATH_DEPTH);
			prevX = px;
			prevY = py;
		}
	}

	void fade(unsigned int elapsedMs)
	{
		if (!valid() || elapsedMs == 0) {
			return;
		}
		m_fadeAccumMs += elapsedMs;
		const unsigned int steps = m_fadeAccumMs / FADE_INTERVAL_MS;
		if (steps == 0) {
			return;
		}
		m_fadeAccumMs %= FADE_INTERVAL_MS;
		const unsigned int dec = steps > 255 ? 255 : steps;
		int minX = m_width, minY = m_height, maxX = 0, maxY = 0;
		bool changed = false;
		for (int y = 0; y < m_height; ++y) {
			unsigned char *row = &m_data[(size_t)y * m_width];
			for (int x = 0; x < m_width; ++x) {
				if (row[x] > 0) {
					row[x] = row[x] > dec ? (unsigned char)(row[x] - dec) : 0;
					if (x < minX) minX = x;
					if (x >= maxX) maxX = x + 1;
					if (y < minY) minY = y;
					if (y >= maxY) maxY = y + 1;
					changed = true;
				}
			}
		}
		if (changed) {
			markDirty(minX, minY, maxX, maxY);
		}
	}

private:
	void markDirty(int minX, int minY, int maxX, int maxY)
	{
		if (!m_dirty) {
			m_dirty = true;
			m_dirtyMinX = minX;
			m_dirtyMinY = minY;
			m_dirtyMaxX = maxX;
			m_dirtyMaxY = maxY;
		} else {
			if (minX < m_dirtyMinX) m_dirtyMinX = minX;
			if (minY < m_dirtyMinY) m_dirtyMinY = minY;
			if (maxX > m_dirtyMaxX) m_dirtyMaxX = maxX;
			if (maxY > m_dirtyMaxY) m_dirtyMaxY = maxY;
		}
	}

	int m_width;
	int m_height;
	float m_scaleX;
	float m_scaleY;
	std::vector<unsigned char> m_data;
	bool m_dirty;
	int m_dirtyMinX;
	int m_dirtyMinY;
	int m_dirtyMaxX;
	int m_dirtyMaxY;
	unsigned int m_fadeAccumMs;
};

}
