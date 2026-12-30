#include "PreRTS.h"
#include "Common/JobSystem.h"
#include "GameLogic/FlowFieldPathfinder.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameClient/LoadScreen.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace
{
	constexpr int32_t kDirCount = 8;
	constexpr int32_t kCardinalCount = 4;
	constexpr int32_t kDx[kDirCount] = { 0, 1, 0, -1, 1, 1, -1, -1 };
	constexpr int32_t kDy[kDirCount] = { -1, 0, 1, 0, -1, 1, 1, -1 };
	constexpr uint8_t kWallEdgePenalty = 35;
	constexpr uint8_t kWallNearPenalty = 22;
	constexpr uint8_t kWallOuterPenalty = 12;
	constexpr uint8_t kWallFarPenalty = 5;
	constexpr uint8_t kCrushFenceCost = 3;
	constexpr uint8_t kRubbleCost = 2;
	constexpr uint8_t kWaterCost = 2;
	constexpr uint8_t kNormalCost = 1;
	constexpr int32_t kClusterCellCount = FlowFieldEngine::kClusterSize * FlowFieldEngine::kClusterSize;
	constexpr int32_t kShortRangeClusterDist = 2;
	constexpr Real kDirectGoalSnapDist = PATHFIND_CELL_SIZE_F * 1.5f;
	constexpr Real kCellHalfOffset = 0.5f;
	constexpr int32_t kBridgeApproachMargin = 2;
	constexpr UnsignedInt kStaleIdleFrames = 2 * LOGICFRAMES_PER_SECOND;
	constexpr UnsignedInt kDensityPeriod = 10u;	///< stamped on phase 0, cleared on the last phase
	/* A vehicle's step costs more within three cells (clearance is 5 a cell) of a blocked one, +7 of a
		 10 step beside the wall, +1 two cells out: about classic A*'s 1.6x wall hug.  Four cells and a
		 peak of 32 (+18 beside the wall, +8 in a three-cell gap) priced every building face and the
		 lane between two buildings so high that orders swung wide round the outside of a base. */
	constexpr uint32_t kClearanceWallMax = 15;
	constexpr uint32_t kClearancePenaltyPeak = 16;
	/* The wall cost above keeps a vehicle three cells off a face, so a field's shortest line ran along
		 every building at that distance and turned at its corner; a tank arriving at a building's foot
		 swung 49 degrees on the spot onto the road past it (PathLab corner.py, todo #1102). A cell
		 further from the middle of its open ground costs up to kMedialPeak more a step:
		 peak * (top - c) / top, top the largest clearance within kMedialRadius cells. The line then
		 bends round the corner in one arc (49 to 30 degrees on the street, path length and time within
		 half a percent), and 10 is soft enough that the Urban Crusader still threads the rocks (length
		 1.060 against 1.058; 30 sent it round the north at 1.178). The charge fades in from
		 kMedialFadeNear to kMedialFadeFull cells off the goal anchor, so a goal by a wall is not pushed
		 off it. Vehicles only, like the wall cost. */
	constexpr uint32_t kMedialPeak = 10;
	constexpr int32_t kMedialRadius = 8;
	constexpr int32_t kMedialFadeNear = 8;
	constexpr int32_t kMedialFadeFull = 16;
	/* A step onto a road cell costs kRoadStepNum / kRoadStepDen of its open-ground price, wall band
		 included, never under 1, and pays no medial charge: the road is the middle it should keep to.
		 Every class but infantry, which drives no faster there. One half, not the old A*'s two thirds
		 (roadAdjustedStep): over six PathLab routes on Tournament Urban, Desert and Golden Oasis
		 (Crusaders and Humvees, six seeds) the road share of the drive went from 42% with no discount to
		 67% at two thirds and 74% at one half, and the last vehicle arrived 6% and 8% sooner; two
		 fifths took 80% but drove a Golden Oasis crossing 1.30 of the straight line against 1.06 and
		 arrived later there than with no discount at all. */
	constexpr uint32_t kRoadStepNum = 1;
	constexpr uint32_t kRoadStepDen = 2;
	/* sampleDirection reads the gradient of the chain cell this many steps ahead too and steers on the
		 sum, so the turn at a corner starts before the unit reaches it. Not within kMedialFadeFull of
		 the goal. */
	constexpr int32_t kGradientAheadSteps = 4;
	static_assert(kGradientAheadSteps <= FlowFieldEngine::kLookaheadSteps, "the look-ahead reads a chain cell");
	/* The slope at one cell turned a tank off a road's line by 30 degrees one cell off its middle (the
		 field is a valley there, steeper still since roads cost half), and it snaked from side to side
		 down the road: 27 swings of 5 degrees or more every 10 s on Tournament Urban's diagonal road in
		 PathLab, 36 on Tournament City's. sampleDirection now follows the slope, blended between the four
		 cell centres round each point, this many one-cell steps and aims where that ends up, the way a
		 driver aims at the road ahead and not at its kerb: 3.3 and 2.5 swings, arrival 3% sooner, and
		 round PathLab corner.py's buildings 1 to 3 swings where it was 7 to 13 with the turns no worse. */
	constexpr int32_t kStreamSteps = 5;
	constexpr int32_t kClusterShift = 4;
	static_assert((1 << kClusterShift) == FlowFieldEngine::kClusterSize, "kClusterShift follows kClusterSize");

	inline int32_t octileHeuristic(int32_t ax, int32_t ay, int32_t bx, int32_t by)
	{
		const int32_t dx = std::abs(ax - bx);
		const int32_t dy = std::abs(ay - by);
		const int32_t hi = (dx > dy) ? dx : dy;
		const int32_t lo = (dx < dy) ? dx : dy;
		return hi * FlowFieldEngine::kCardinalCost + lo * (FlowFieldEngine::kDiagonalCost - FlowFieldEngine::kCardinalCost);
	}

	inline int32_t directionFromDelta(int32_t dx, int32_t dy)
	{
		for (int32_t d = 0; d < kDirCount; ++d)
		{
			if (kDx[d] == dx && kDy[d] == dy)
				return d;
		}
		return -1;
	}
}

static const FlowFieldEngine *s_activeDebugFlowEngine = nullptr;

const FlowFieldEngine *FlowFieldEngine::getActiveDebugInstance()
{
	return s_activeDebugFlowEngine;
}

FlowFieldEngine::FlowFieldEngine()
	: width_(0)
	, height_(0)
	, groundCellCount_(0)
	, totalNodeCount_(0)
	, clustersX_(0)
	, clustersY_(0)
	, totalClusters_(0)
	, ready_(FALSE)
	, dirtyBatchDepth_(0)
	, dirtyBatchPending_(FALSE)
	, dirtyBatchBounds_{ { 0, 0 }, { -1, -1 } }
	, dirtyBatchMap_(nullptr)
	, dirtyBatchClearance_(nullptr)
	, topologyEpoch_(1)
	, cacheHits_(0)
	, cacheMisses_(0)
	, fieldExpansions_(0)
	, fieldRefreshes_(0)
	, fullMapBuilds_(0)
	, totalWork_(0)
	, frameWork_(0)
	, refreshCredit_(0)
	, refreshCursor_(0)
	, groundCursor_(0)
	, congestionDirty_(FALSE)
	, congestionDirtyBounds_{ 0, 0, -1, -1 }
	, lastCongestionDecayFrame_(0)
	, lastCongestionRefreshFrame_(0)
	, astarStamp_(1)
{
	for (int32_t i = 0; i < kMaxCachedFields; ++i)
	{
		cache_[i].inUse = FALSE;
		cache_[i].topologyEpoch = 0;
		cache_[i].lastUsedFrame = 0;
		cache_[i].fullMapComputed = FALSE;
		cache_[i].stale = FALSE;
	}
}

FlowFieldEngine::~FlowFieldEngine()
{
	reset();
}

void FlowFieldEngine::BuildScratch::clear()
{
	for (auto &b : buckets)
		b.clear();
	seamSeeds.clear();
	smoothCells.clear();
	liftQueue.clear();
}

void FlowFieldEngine::BuildScratch::reserve(int32_t groundCells)
{
	constexpr size_t kCellsPerBucket = 512;
	for (auto &b : buckets)
		b.reserve(kCellsPerBucket);
	smoothOpen.assign(groundCells, 0);
	smoothCells.reserve(groundCells);
	liftQueue.reserve(groundCells);
}

void FlowFieldEngine::reset()
{
	if (s_activeDebugFlowEngine == this)
		s_activeDebugFlowEngine = nullptr;
	JobSystem::finishBackground();	// it reads all of what goes below
	refresh_.running = FALSE;
	refresh_.scratch.clear();
	refresh_.layout.integration.clear();	// sized again by its next clearComputedClusters
	width_ = 0;
	height_ = 0;
	groundCellCount_ = 0;
	totalNodeCount_ = 0;
	clustersX_ = 0;
	clustersY_ = 0;
	totalClusters_ = 0;
	ready_ = FALSE;
	dirtyBatchDepth_ = 0;
	dirtyBatchPending_ = FALSE;
	topologyEpoch_ = 1;
	cacheHits_ = 0;
	cacheMisses_ = 0;
	fieldExpansions_ = 0;
	fieldRefreshes_ = 0;
	fullMapBuilds_ = 0;
	totalWork_ = 0;
	frameWork_ = 0;
	refreshCredit_ = 0;
	refreshCursor_ = 0;
	groundCursor_ = 0;
	astarStamp_ = 1;

	road_.clear();
	for (uint8_t c = 0; c < FLOW_LOCO_CLASS_COUNT; ++c)
	{
		cost_[c].clear();
		clearance_[c].clear();
		medial_[c].clear();
		hpaLayers_[c].nodes.clear();
		hpaLayers_[c].freeNodeIds.clear();
		hpaLayers_[c].hBorders.clear();
		hpaLayers_[c].vBorders.clear();
		hpaLayers_[c].clusterDirty.clear();
	}

	bridges_.clear();
	groundBridgeIndex_.clear();
	groundNearBridge_.clear();
	groundBridgePortal_.clear();
	congestion_.clear();
	activeCongestionCells_.clear();
	congestionDirty_ = FALSE;
	congestionDirtyBounds_ = { 0, 0, -1, -1 };
	lastCongestionDecayFrame_ = 0;
	lastCongestionRefreshFrame_ = 0;
	scratchAllowedClusters_.clear();
	scratch_.clear();
	scratchAstarG_.clear();
	scratchAstarStamp_.clear();
	scratchAstarParent_.clear();

	for (int32_t i = 0; i < kMaxCachedFields; ++i)
	{
		cache_[i].inUse = FALSE;
		cache_[i].clusterComputed.clear();
		cache_[i].integration.clear();
		cache_[i].direction.clear();
		cache_[i].fullMapComputed = FALSE;
		cache_[i].stale = FALSE;
	}
}

FlowLocoClass FlowFieldEngine::classifyUnit(const Object *obj, const LocomotorSet &locomotorSet)
{
	const LocomotorSurfaceTypeMask surfaces = locomotorSet.getValidSurfaces();
	if ((surfaces & LOCOMOTORSURFACE_WATER) && (surfaces & LOCOMOTORSURFACE_GROUND))
		return FLOW_LOCO_AMPHIBIOUS;

	if (obj && obj->isKindOf(KINDOF_INFANTRY))
		return FLOW_LOCO_INFANTRY;

	if (obj && obj->getCrusherLevel() > 0)
		return FLOW_LOCO_HEAVY_CRUSHER;

	return FLOW_LOCO_VEHICLE;
}

uint8_t FlowFieldEngine::requiredClearance(uint8_t loco)
{
	return (loco == FLOW_LOCO_HEAVY_CRUSHER) ? 1 : 1;
}

FlowGridRect FlowFieldEngine::clampRect(const FlowGridRect &r) const
{
	FlowGridRect out;
	out.minX = std::max<int32_t>(0, r.minX);
	out.minY = std::max<int32_t>(0, r.minY);
	out.maxX = std::min<int32_t>(width_ - 1, r.maxX);
	out.maxY = std::min<int32_t>(height_ - 1, r.maxY);
	return out;
}

uint16_t FlowFieldEngine::computeStepCost(uint8_t loco, int32_t x, int32_t y, Bool diagonal, const uint8_t *congestionRow) const
{
	const int32_t idx = cellIndex(x, y);
	const uint8_t baseCost = cost_[loco][idx];
	if (baseCost == kBlockedCost)
		return kUnreachableCost;

	uint32_t step = static_cast<uint32_t>(diagonal ? kDiagonalCost : kCardinalCost) * static_cast<uint32_t>(baseCost);
	if (loco != FLOW_LOCO_INFANTRY)
	{
		const uint32_t clr = static_cast<uint32_t>(clearance_[loco][idx]);
		if (clr < kClearanceWallMax)
		{
			const uint32_t deficit = kClearanceWallMax - clr;
			step += (kClearancePenaltyPeak * deficit * deficit) / (kClearanceWallMax * kClearanceWallMax);
		}
		if (road_[idx])
			step = std::max<uint32_t>(1, step * kRoadStepNum / kRoadStepDen);
	}
	if (congestionRow)
		step += congestionRow[idx];

	return (step > kMaxValidCost) ? kMaxValidCost : static_cast<uint16_t>(step);
}

Bool FlowFieldEngine::isGroundPassable(uint8_t loco, int32_t x, int32_t y) const
{
	if (!inBounds(x, y))
		return FALSE;
	return cost_[loco][cellIndex(x, y)] != kBlockedCost;
}

Bool FlowFieldEngine::isGroundLineClear(uint8_t loco, int32_t x0, int32_t y0, int32_t x1, int32_t y1) const
{
	int32_t dx = std::abs(x1 - x0);
	int32_t dy = std::abs(y1 - y0);
	const int32_t sx = (x0 < x1) ? 1 : -1;
	const int32_t sy = (y0 < y1) ? 1 : -1;
	int32_t err = dx - dy;
	int32_t cx = x0;
	int32_t cy = y0;

	while (cx != x1 || cy != y1)
	{
		const int32_t e2 = err << 1;
		const Bool stepX = (e2 > -dy);
		const Bool stepY = (e2 < dx);
		if (stepX && stepY)
		{
			if (!isGroundPassable(loco, cx + sx, cy) || !isGroundPassable(loco, cx, cy + sy))
				return FALSE;
		}
		if (stepX)
		{
			err -= dy;
			cx += sx;
		}
		if (stepY)
		{
			err += dx;
			cy += sy;
		}
		if (!isGroundPassable(loco, cx, cy))
			return FALSE;
	}
	return TRUE;
}

int32_t FlowFieldEngine::findBridgeSlot(PathfindLayerEnum layer) const
{
	if (layer <= LAYER_GROUND)
		return -1;
	for (size_t i = 0; i < bridges_.size(); ++i)
	{
		if (bridges_[i].layer == layer)
			return static_cast<int32_t>(i);
	}
	return -1;
}

int32_t FlowFieldEngine::toNodeIndex(int32_t x, int32_t y, PathfindLayerEnum layer) const
{
	if (!inBounds(x, y))
		return -1;
	if (layer == LAYER_GROUND)
		return cellIndex(x, y);

	const int32_t slot = findBridgeSlot(layer);
	if (slot < 0)
		return -1;

	const BridgeData &b = bridges_[slot];
	if (b.destroyed)
		return -1;
	if (x < b.x0 || x >= b.x0 + b.width || y < b.y0 || y >= b.y0 + b.height)
		return -1;

	const int32_t localIdx = (y - b.y0) * b.width + (x - b.x0);
	if (!b.passable[localIdx])
		return -1;

	return b.nodeBase + localIdx;
}

void FlowFieldEngine::fromNodeIndex(
	int32_t nodeIdx,
	int32_t &outX,
	int32_t &outY,
	PathfindLayerEnum &outLayer,
	int32_t &outBridgeSlot
) const
{
	if (nodeIdx < groundCellCount_)
	{
		outX = nodeIdx % width_;
		outY = nodeIdx / width_;
		outLayer = LAYER_GROUND;
		outBridgeSlot = -1;
		return;
	}

	for (size_t i = 0; i < bridges_.size(); ++i)
	{
		const BridgeData &b = bridges_[i];
		const int32_t count = b.width * b.height;
		if (nodeIdx >= b.nodeBase && nodeIdx < b.nodeBase + count)
		{
			const int32_t localIdx = nodeIdx - b.nodeBase;
			outX = b.x0 + (localIdx % b.width);
			outY = b.y0 + (localIdx / b.width);
			outLayer = b.layer;
			outBridgeSlot = static_cast<int32_t>(i);
			return;
		}
	}

	outX = 0;
	outY = 0;
	outLayer = LAYER_GROUND;
	outBridgeSlot = -1;
}

Bool FlowFieldEngine::syncCellsFromMap(
	PathfindCell **map,
	const FlowGridRect &rect,
	const UnsignedByte *clearance
)
{
	if (!map)
		return FALSE;

	Bool changed = FALSE;
	const FlowGridRect r = clampRect(rect);
	for (int32_t y = r.minY; y <= r.maxY; ++y)
	{
		for (int32_t x = r.minX; x <= r.maxX; ++x)
		{
			const PathfindCell &cell = map[x][y];
			const PathfindCell::CellType type = cell.getType();
			const Bool isFence = cell.isObstacleFence();
			const int32_t idx = cellIndex(x, y);
			const uint8_t clr = clearance ? static_cast<uint8_t>(clearance[x * height_ + y]) : 60;

			uint8_t cInf = kBlockedCost;
			uint8_t cVeh = kBlockedCost;
			uint8_t cHvy = kBlockedCost;
			uint8_t cAmp = kBlockedCost;

			switch (type)
			{
				case PathfindCell::CELL_CLEAR:
					cInf = kNormalCost;
					cVeh = kNormalCost;
					cHvy = kNormalCost;
					cAmp = kNormalCost;
					break;
				case PathfindCell::CELL_RUBBLE:
					cInf = kRubbleCost;
					cVeh = kRubbleCost;
					cHvy = kRubbleCost;
					cAmp = kRubbleCost;
					break;
				case PathfindCell::CELL_WATER:
					cAmp = kWaterCost;
					break;
				case PathfindCell::CELL_OBSTACLE:
					if (isFence)
						cHvy = kCrushFenceCost;
					break;
				case PathfindCell::CELL_CLIFF:
				case PathfindCell::CELL_BRIDGE_IMPASSABLE:
				case PathfindCell::CELL_IMPASSABLE:
				default:
					break;
			}

			const uint8_t costs[FLOW_LOCO_CLASS_COUNT] = { cInf, cVeh, cHvy, cAmp };
			static_assert(FLOW_LOCO_INFANTRY == 0 && FLOW_LOCO_VEHICLE == 1 && FLOW_LOCO_HEAVY_CRUSHER == 2 && FLOW_LOCO_AMPHIBIOUS == 3,
				"the costs above are in the classes' order");
			for (uint8_t loco = 0; loco < FLOW_LOCO_CLASS_COUNT; ++loco)
			{
				const uint8_t cellClearance = (costs[loco] == kBlockedCost) ? 0 : clr;
				changed |= cost_[loco][idx] != costs[loco] || clearance_[loco][idx] != cellClearance;
				cost_[loco][idx] = costs[loco];
				clearance_[loco][idx] = cellClearance;
			}
			const uint8_t road = cell.isRoad() ? 1 : 0;
			changed |= road_[idx] != road;
			road_[idx] = road;
		}
	}
	return changed;
}

void FlowFieldEngine::rebuildBridgeLookup()
{
	groundBridgeIndex_.assign(groundCellCount_, -1);
	groundNearBridge_.assign(groundCellCount_, 0);
	groundBridgePortal_.assign(groundCellCount_, -1);
	totalNodeCount_ = groundCellCount_;

	for (size_t i = 0; i < bridges_.size(); ++i)
	{
		BridgeData &b = bridges_[i];
		b.nodeBase = totalNodeCount_;
		totalNodeCount_ += b.width * b.height;

		for (int32_t portalIdx : b.groundPortals)
		{
			if (portalIdx >= 0 && portalIdx < groundCellCount_)
			{
				groundBridgePortal_[portalIdx] = static_cast<int8_t>(i);
				groundNearBridge_[portalIdx] = 1;
			}
		}

		for (int32_t ly = 0; ly < b.height; ++ly)
		{
			for (int32_t lx = 0; lx < b.width; ++lx)
			{
				if (!b.passable[ly * b.width + lx])
					continue;
				const int32_t gx = b.x0 + lx;
				const int32_t gy = b.y0 + ly;
				if (inBounds(gx, gy))
					groundBridgeIndex_[cellIndex(gx, gy)] = static_cast<int8_t>(i);
			}
		}
	}
}

/* A cell at the corner of a bridge's mouth can lie too far under the deck for the unit on it to be taken
	 up.  While it counted as a way up, the field told the unit to step up on the spot and it stood there for
	 good: a Missile Defender on three cells of Golden Oasis, 11 to 14 below the deck.  An end with no cell
	 in reach keeps them all, or the field would call the bridge shut. */
void FlowFieldEngine::dropPortalsOutOfReach(std::vector<int32_t> &portals, int32_t mapWidth,
	const ICoord2D &startCell, const ICoord2D &endCell, const std::function<Bool(int32_t)> &isInReach)
{
	const auto isAtStart = [&](int32_t portal)
	{
		const auto distanceSqr = [&](const ICoord2D &cell)
		{
			const int32_t dx = portal % mapWidth - cell.x, dy = portal / mapWidth - cell.y;
			return dx * dx + dy * dy;
		};
		return distanceSqr(startCell) <= distanceSqr(endCell);
	};
	Bool startHasOne = FALSE, endHasOne = FALSE;
	for (int32_t portal : portals)
	{
		if (isInReach(portal))
			(isAtStart(portal) ? startHasOne : endHasOne) = TRUE;
	}
	portals.erase(std::remove_if(portals.begin(), portals.end(), [&](int32_t portal)
	{
		return (isAtStart(portal) ? startHasOne : endHasOne) && !isInReach(portal);
	}), portals.end());
}

void FlowFieldEngine::initFromMap(
	PathfindCell **map,
	PathfindLayer layers[],
	const IRegion2D &extent,
	const UnsignedByte *clearance
)
{
	reset();
	width_ = extent.hi.x + 1;
	height_ = extent.hi.y + 1;
	if (width_ <= 0 || height_ <= 0 || !map)
		return;

	groundCellCount_ = width_ * height_;
	clustersX_ = (width_ + kClusterSize - 1) / kClusterSize;
	clustersY_ = (height_ + kClusterSize - 1) / kClusterSize;
	totalClusters_ = clustersX_ * clustersY_;

	for (uint8_t c = 0; c < FLOW_LOCO_CLASS_COUNT; ++c)
	{
		cost_[c].assign(groundCellCount_, kBlockedCost);
		clearance_[c].assign(groundCellCount_, 0);
		medial_[c].assign(groundCellCount_, 0);
	}
	road_.assign(groundCellCount_, 0);
	congestion_.assign(groundCellCount_, 0);
	activeCongestionCells_.clear();
	congestionDirty_ = FALSE;
	congestionDirtyBounds_ = { 0, 0, -1, -1 };

	// half a second on a 4-player map: the load screen draws between the steps (LoadScreen::pump draws
	// only the client and reads nothing here)
	FlowGridRect fullRect{ 0, 0, width_ - 1, height_ - 1 };
	syncCellsFromMap(map, fullRect, clearance);
	LoadScreen::pump();
	rebuildMedial(fullRect);
	LoadScreen::pump();

	if (layers)
	{
		for (Int l = LAYER_GROUND + 1; l < LAYER_WALL; ++l)
		{
			PathfindLayer &pl = layers[l];
			if (pl.isUnused() || !pl.hasCells())
				continue;

			BridgeData b;
			b.layer = static_cast<PathfindLayerEnum>(l);
			b.x0 = pl.getOriginX();
			b.y0 = pl.getOriginY();
			b.width = pl.getWidth();
			b.height = pl.getHeight();
			b.destroyed = pl.isDestroyed();
			pl.getStartCellIndex(&b.startCell);
			pl.getEndCellIndex(&b.endCell);
			if (b.width <= 0 || b.height <= 0)
				continue;

			b.passable.assign(b.width * b.height, 0);
			for (int32_t ly = 0; ly < b.height; ++ly)
			{
				for (int32_t lx = 0; lx < b.width; ++lx)
				{
					const int32_t gx = b.x0 + lx;
					const int32_t gy = b.y0 + ly;
					PathfindCell *bc = pl.getCell(gx, gy);
					if (bc && bc->getType() == PathfindCell::CELL_CLEAR)
						b.passable[ly * b.width + lx] = 1;
				}
			}

			const int32_t pMinX = std::max<int32_t>(0, b.x0 - kBridgeApproachMargin);
			const int32_t pMaxX = std::min<int32_t>(width_ - 1, b.x0 + b.width + kBridgeApproachMargin);
			const int32_t pMinY = std::max<int32_t>(0, b.y0 - kBridgeApproachMargin);
			const int32_t pMaxY = std::min<int32_t>(height_ - 1, b.y0 + b.height + kBridgeApproachMargin);
			for (int32_t gy = pMinY; gy <= pMaxY; ++gy)
			{
				for (int32_t gx = pMinX; gx <= pMaxX; ++gx)
				{
					if (map[gx][gy].getConnectLayer() == b.layer)
						b.groundPortals.push_back(cellIndex(gx, gy));
				}
			}

			Bridge *bridge = TheTerrainLogic ? TheTerrainLogic->getFirstBridge() : NULL;
			while (bridge && bridge->getLayer() != b.layer)
				bridge = bridge->getNext();
			if (bridge)
			{
				dropPortalsOutOfReach(b.groundPortals, width_, b.startCell, b.endCell, [&](int32_t portal)
				{
					Coord3D center;
					center.x = (portal % width_ + 0.5f) * PATHFIND_CELL_SIZE_F;
					center.y = (portal / width_ + 0.5f) * PATHFIND_CELL_SIZE_F;
					center.z = TheTerrainLogic->getLayerHeight(center.x, center.y, LAYER_GROUND);
					const Real height = bridge->getBridgeHeight(&center, NULL);
					return Bridge::isWithinStepOfDeck(center.z - height, bridge->isPointOnBridge(&center));
				});
			}
			if (b.groundPortals.empty())
			{
				if (inBounds(b.startCell.x, b.startCell.y))
					b.groundPortals.push_back(cellIndex(b.startCell.x, b.startCell.y));
				if (inBounds(b.endCell.x, b.endCell.y))
					b.groundPortals.push_back(cellIndex(b.endCell.x, b.endCell.y));
			}

			bridges_.push_back(std::move(b));
		}
	}

	rebuildBridgeLookup();

	const int32_t hBorderCount = clustersX_ * std::max<int32_t>(0, clustersY_ - 1);
	const int32_t vBorderCount = std::max<int32_t>(0, clustersX_ - 1) * clustersY_;
	for (uint8_t c = 0; c < FLOW_LOCO_CLASS_COUNT; ++c)
	{
		hpaLayers_[c].clusterDirty.assign(totalClusters_, 0);
		hpaLayers_[c].hBorders.resize(hBorderCount);
		hpaLayers_[c].vBorders.resize(vBorderCount);
		hpaLayers_[c].nodes.reserve(totalClusters_ * 6);
	}

	scratchAllowedClusters_.assign(totalClusters_, 0);
	refresh_.scratch.reserve(groundCellCount_);
	buildFullHpaGraph();
	ready_ = TRUE;
	++topologyEpoch_;
	s_activeDebugFlowEngine = this;
}

void FlowFieldEngine::initBlankForTest(int32_t width, int32_t height)
{
	reset();
	width_ = width;
	height_ = height;
	groundCellCount_ = width_ * height_;
	clustersX_ = (width_ + kClusterSize - 1) / kClusterSize;
	clustersY_ = (height_ + kClusterSize - 1) / kClusterSize;
	totalClusters_ = clustersX_ * clustersY_;

	for (uint8_t c = 0; c < FLOW_LOCO_CLASS_COUNT; ++c)
	{
		cost_[c].assign(groundCellCount_, kNormalCost);
		clearance_[c].assign(groundCellCount_, 8);
		medial_[c].assign(groundCellCount_, 0);
	}
	road_.assign(groundCellCount_, 0);
	congestion_.assign(groundCellCount_, 0);
	activeCongestionCells_.clear();
	congestionDirty_ = FALSE;
	congestionDirtyBounds_ = { 0, 0, -1, -1 };
}

void FlowFieldEngine::setTestCellCost(uint8_t locoClass, int32_t x, int32_t y, uint8_t cost, uint8_t clearance)
{
	if (locoClass >= FLOW_LOCO_CLASS_COUNT || !inBounds(x, y))
		return;
	JobSystem::finishBackground();
	const int32_t idx = cellIndex(x, y);
	cost_[locoClass][idx] = cost;
	clearance_[locoClass][idx] = clearance;
}

void FlowFieldEngine::setTestRoad(int32_t x, int32_t y, Bool road)
{
	if (inBounds(x, y))
		road_[cellIndex(x, y)] = road ? 1 : 0;
}

uint32_t FlowFieldEngine::countStrandedCellsForTest(int32_t anchorX, int32_t anchorY, FlowLocoClass locoClass) const
{
	for (const CachedField &field : cache_)
	{
		if (!field.inUse || field.goalX != anchorX || field.goalY != anchorY || field.locoClass != locoClass)
			continue;
		const int32_t goalNode = cellIndex(anchorX, anchorY);
		uint32_t stranded = 0;
		for (int32_t idx = 0; idx < totalNodeCount_; ++idx)
		{
			if (idx != goalNode && field.integration[idx] < kUnreachableCost && field.direction[idx] == kDirGoal)
				++stranded;
		}
		return stranded;
	}
	return 0;
}

void FlowFieldEngine::addTestBridge(const FlowBridgeDesc &desc)
{
	BridgeData b;
	b.layer = desc.layer;
	b.x0 = desc.x0;
	b.y0 = desc.y0;
	b.width = desc.width;
	b.height = desc.height;
	b.destroyed = desc.destroyed;
	b.startCell = desc.startCell;
	b.endCell = desc.endCell;
	b.passable = desc.passable;
	if (inBounds(b.startCell.x, b.startCell.y))
		b.groundPortals.push_back(cellIndex(b.startCell.x, b.startCell.y));
	if (inBounds(b.endCell.x, b.endCell.y))
		b.groundPortals.push_back(cellIndex(b.endCell.x, b.endCell.y));
	bridges_.push_back(std::move(b));
}

void FlowFieldEngine::finalizeTestMap()
{
	rebuildBridgeLookup();
	rebuildMedial({ 0, 0, width_ - 1, height_ - 1 });

	const int32_t hBorderCount = clustersX_ * std::max<int32_t>(0, clustersY_ - 1);
	const int32_t vBorderCount = std::max<int32_t>(0, clustersX_ - 1) * clustersY_;
	for (uint8_t c = 0; c < FLOW_LOCO_CLASS_COUNT; ++c)
	{
		hpaLayers_[c].clusterDirty.assign(totalClusters_, 0);
		hpaLayers_[c].hBorders.resize(hBorderCount);
		hpaLayers_[c].vBorders.resize(vBorderCount);
		hpaLayers_[c].nodes.reserve(totalClusters_ * 6);
	}

	scratchAllowedClusters_.assign(totalClusters_, 0);
	buildFullHpaGraph();
	ready_ = TRUE;
	++topologyEpoch_;
	s_activeDebugFlowEngine = this;
}

void FlowFieldEngine::onDirtyRegion(
	PathfindCell **map,
	PathfindLayer layers[],
	const IRegion2D &dirtyBounds,
	const UnsignedByte *clearance
)
{
	(void)layers;
	if (!ready_ || !map)
		return;
	if (dirtyBatchDepth_ > 0)
	{
		if (!dirtyBatchPending_)
		{
			dirtyBatchBounds_ = dirtyBounds;
			dirtyBatchPending_ = TRUE;
		}
		else
		{
			dirtyBatchBounds_.lo.x = std::min(dirtyBatchBounds_.lo.x, dirtyBounds.lo.x);
			dirtyBatchBounds_.lo.y = std::min(dirtyBatchBounds_.lo.y, dirtyBounds.lo.y);
			dirtyBatchBounds_.hi.x = std::max(dirtyBatchBounds_.hi.x, dirtyBounds.hi.x);
			dirtyBatchBounds_.hi.y = std::max(dirtyBatchBounds_.hi.y, dirtyBounds.hi.y);
		}
		dirtyBatchMap_ = map;
		dirtyBatchClearance_ = clearance;
		return;
	}
	applyDirtyRegion(map, dirtyBounds, clearance);
}

void FlowFieldEngine::beginDirtyBatch()
{
	++dirtyBatchDepth_;
}

void FlowFieldEngine::endDirtyBatch()
{
	if (dirtyBatchDepth_ <= 0 || --dirtyBatchDepth_ > 0 || !dirtyBatchPending_)
		return;
	dirtyBatchPending_ = FALSE;
	if (ready_)
		applyDirtyRegion(dirtyBatchMap_, dirtyBatchBounds_, dirtyBatchClearance_);
}

void FlowFieldEngine::applyDirtyRegion(PathfindCell **map, const IRegion2D &dirtyBounds, const UnsignedByte *clearance)
{
	FlowGridRect dirty = clampRect({ dirtyBounds.lo.x - 1, dirtyBounds.lo.y - 1, dirtyBounds.hi.x + 1, dirtyBounds.hi.y + 1 });
	if (dirty.minX > dirty.maxX || dirty.minY > dirty.maxY)
		return;
	JobSystem::finishBackground();	// the refresh reads the ground as it was when it began

	// a footprint put back as it was, a finished structure's, leaves the graph and every field as they were; rebuilt
	// anyway, the ground's graph was a twentieth of a 32 Insane match's tick
	if (!syncCellsFromMap(map, dirty, clearance))
		return;
	updateHpaInDirtyRect(dirty);
	++topologyEpoch_;
	// the medial charge reads clearance kMedialRadius cells away, so a field that far out is stale too
	const FlowGridRect reach = clampRect({ dirty.minX - kMedialRadius, dirty.minY - kMedialRadius, dirty.maxX + kMedialRadius, dirty.maxY + kMedialRadius });
	rebuildMedial(reach);
	noteGroundMoved(reach);
}

void FlowFieldEngine::onTestDirtyRegion(const FlowGridRect &dirtyBounds)
{
	if (!ready_)
		return;

	FlowGridRect dirty = clampRect(dirtyBounds);
	if (dirty.minX > dirty.maxX || dirty.minY > dirty.maxY)
		return;
	JobSystem::finishBackground();

	updateHpaInDirtyRect(dirty);
	++topologyEpoch_;
	const FlowGridRect reach = clampRect({ dirty.minX - kMedialRadius, dirty.minY - kMedialRadius, dirty.maxX + kMedialRadius, dirty.maxY + kMedialRadius });
	rebuildMedial(reach);
	noteGroundMoved(reach);
}

void FlowFieldEngine::rebuildMedial(const FlowGridRect &rect)
{
	const FlowGridRect r = clampRect(rect);
	if (r.minX > r.maxX || r.minY > r.maxY)
		return;

	// the largest clearance in a (2 * kMedialRadius + 1) square, a row pass then a column pass
	const int32_t rowMinY = std::max<int32_t>(0, r.minY - kMedialRadius);
	const int32_t rowMaxY = std::min<int32_t>(height_ - 1, r.maxY + kMedialRadius);
	const int32_t spanW = r.maxX - r.minX + 1;
	std::vector<uint8_t> rowTop(static_cast<size_t>(spanW) * static_cast<size_t>(rowMaxY - rowMinY + 1));
	for (uint8_t loco = 0; loco < FLOW_LOCO_CLASS_COUNT; ++loco)
	{
		if (loco == FLOW_LOCO_INFANTRY)
			continue;
		const uint8_t *clear = clearance_[loco].data();
		uint8_t *medial = medial_[loco].data();
		for (int32_t y = rowMinY; y <= rowMaxY; ++y)
		{
			for (int32_t x = r.minX; x <= r.maxX; ++x)
			{
				const int32_t x0 = std::max<int32_t>(0, x - kMedialRadius);
				const int32_t x1 = std::min<int32_t>(width_ - 1, x + kMedialRadius);
				uint8_t top = 0;
				for (int32_t sx = x0; sx <= x1; ++sx)
					top = std::max(top, clear[cellIndex(sx, y)]);
				rowTop[(y - rowMinY) * spanW + (x - r.minX)] = top;
			}
		}
		for (int32_t y = r.minY; y <= r.maxY; ++y)
		{
			const int32_t y0 = std::max<int32_t>(0, y - kMedialRadius);
			const int32_t y1 = std::min<int32_t>(height_ - 1, y + kMedialRadius);
			for (int32_t x = r.minX; x <= r.maxX; ++x)
			{
				uint32_t top = 0;
				for (int32_t sy = y0; sy <= y1; ++sy)
					top = std::max<uint32_t>(top, rowTop[(sy - rowMinY) * spanW + (x - r.minX)]);
				const int32_t idx = cellIndex(x, y);
				medial[idx] = top ? static_cast<uint8_t>(kMedialPeak * (top - clear[idx]) / top) : 0;
			}
		}
	}
}

void FlowFieldEngine::noteCongestion(const Coord3D &worldPos)
{
	if (!ready_ || congestion_.empty())
		return;

	const int32_t cx = REAL_TO_INT_FLOOR(worldPos.x / PATHFIND_CELL_SIZE_F);
	const int32_t cy = REAL_TO_INT_FLOOR(worldPos.y / PATHFIND_CELL_SIZE_F);
	if (!inBounds(cx, cy))
		return;

	static constexpr uint8_t kMaxDensity = 96;
	static constexpr uint8_t kCenterDensity = 24;
	static constexpr uint8_t kRing1Ortho = 18;
	static constexpr uint8_t kRing1Diag = 14;
	static constexpr uint8_t kRing2Ortho = 8;
	static constexpr uint8_t kRing2Knight = 5;

	auto bumpCell = [&](int32_t x, int32_t y, uint8_t amount)
	{
		if (!inBounds(x, y))
			return;
		const int32_t idx = cellIndex(x, y);
		const uint8_t prev = congestion_[idx];
		const uint8_t next = (prev + amount > kMaxDensity) ? kMaxDensity : static_cast<uint8_t>(prev + amount);
		if (next != prev)
		{
			if (prev == 0)
				activeCongestionCells_.push_back(idx);
			congestion_[idx] = next;
			if (!congestionDirty_)
			{
				congestionDirtyBounds_ = { x, y, x, y };
				congestionDirty_ = TRUE;
			}
			else
			{
				if (x < congestionDirtyBounds_.minX) congestionDirtyBounds_.minX = x;
				if (y < congestionDirtyBounds_.minY) congestionDirtyBounds_.minY = y;
				if (x > congestionDirtyBounds_.maxX) congestionDirtyBounds_.maxX = x;
				if (y > congestionDirtyBounds_.maxY) congestionDirtyBounds_.maxY = y;
			}
		}
	};

	for (int32_t dy = -2; dy <= 2; ++dy)
	{
		for (int32_t dx = -2; dx <= 2; ++dx)
		{
			const int32_t dSq = dx * dx + dy * dy;
			if (dSq > 5)
				continue;
			uint8_t amount = kRing2Knight;
			if (dSq == 0) amount = kCenterDensity;
			else if (dSq == 1) amount = kRing1Ortho;
			else if (dSq == 2) amount = kRing1Diag;
			else if (dSq == 4) amount = kRing2Ortho;
			bumpCell(cx + dx, cy + dy, amount);
		}
	}
}

void FlowFieldEngine::updateCongestion(UnsignedInt currentFrame)
{
	frameWork_ = 0;
	if (!ready_ || congestion_.empty())
		return;

	const UnsignedInt phase = currentFrame % kDensityPeriod;

	if (phase == (kDensityPeriod - 1u))
	{
		if (!activeCongestionCells_.empty())
		{
			for (int32_t idx : activeCongestionCells_)
			{
				const int32_t x = idx % width_;
				const int32_t y = idx / width_;
				congestion_[idx] = 0;
				if (!congestionDirty_)
				{
					congestionDirtyBounds_ = { x, y, x, y };
					congestionDirty_ = TRUE;
				}
				else
				{
					if (x < congestionDirtyBounds_.minX) congestionDirtyBounds_.minX = x;
					if (y < congestionDirtyBounds_.minY) congestionDirtyBounds_.minY = y;
					if (x > congestionDirtyBounds_.maxX) congestionDirtyBounds_.maxX = x;
					if (y > congestionDirtyBounds_.maxY) congestionDirtyBounds_.maxY = y;
				}
			}
			activeCongestionCells_.clear();
		}
		return;
	}

	/* The density is a soft cost, so a field it changed under stays good to steer by until its turn
		 to be rebuilt (refreshStaleFields). Dropping them all here is what made every tenth frame
		 rebuild every moving army's field at once: 90-140 ms on a 180-unit cross-map order. */
	if (phase == 1u && congestionDirty_)
	{
		lastCongestionRefreshFrame_ = currentFrame;
		congestionDirty_ = FALSE;
		markIntersectingFieldsStale(congestionDirtyBounds_);
		congestionDirtyBounds_ = { 0, 0, -1, -1 };
	}
}

/* Stale fields in use are laid out again beside the tick, one at a time, in slot order from where the
	 last one was. Every frame earns kRefreshWorkPerFrame clusters of credit and a field goes once the
	 credit covers all of it, so the cost averages out to the credit whatever size the fields are. One
	 that nobody has steered by for a while waits until someone does. A field whose ground moved goes
	 before them and on no credit, until the credit is full: the crowds keep a turn of their own. */
void FlowFieldEngine::refreshStaleFields(UnsignedInt currentFrame)
{
	if (refresh_.running && currentFrame >= refresh_.dueFrame)
		takeRefresh();
	// the last phase has just wiped the density for the next stamp: a field laid out now would see none
	if (ready_ && currentFrame % kDensityPeriod != kDensityPeriod - 1u)
	{
		refreshCredit_ += kRefreshWorkPerFrame;
		const Bool crowdsTurn = refreshCredit_ >= static_cast<uint32_t>(totalClusters_);
		Bool busy = refresh_.running || (!crowdsTurn && beginGroundRefresh(currentFrame));
		for (int32_t n = 0; n < kMaxCachedFields && !busy; ++n)
		{
			const int32_t slot = refreshCursor_;
			const CachedField &cf = cache_[slot];
			if (cf.inUse && cf.stale && currentFrame - cf.lastUsedFrame <= kStaleIdleFrames)
			{
				busy = TRUE;
				if (refreshCredit_ < cf.clusterCount)
					break;	// it goes first once the credit covers it
				refreshCredit_ -= cf.clusterCount;
				beginRefresh(slot, currentFrame);
			}
			refreshCursor_ = (refreshCursor_ + 1) % kMaxCachedFields;
		}
		busy = busy || beginGroundRefresh(currentFrame);
		// nothing waiting: no credit is banked for a burst later; else never more than the largest field asks
		refreshCredit_ = std::min(refreshCredit_, busy ? std::max(static_cast<uint32_t>(totalClusters_), kRefreshWorkPerFrame) : kRefreshWorkPerFrame);
	}
	// from here to the next queue the count is the object walk's, which sampleDirection budgets
	frameWork_ = 0;
}

Bool FlowFieldEngine::beginGroundRefresh(UnsignedInt currentFrame)
{
	for (int32_t n = 0; n < kMaxCachedFields; ++n)
	{
		const int32_t slot = (groundCursor_ + n) % kMaxCachedFields;
		const CachedField &cf = cache_[slot];
		if (!cf.inUse || !cf.groundMoved() || currentFrame - cf.lastUsedFrame > kStaleIdleFrames)
			continue;
		groundCursor_ = (slot + 1) % kMaxCachedFields;
		beginRefresh(slot, currentFrame);
		return TRUE;
	}
	return FALSE;
}

void FlowFieldEngine::beginRefresh(int32_t slot, UnsignedInt currentFrame)
{
	CachedField &field = cache_[slot];
	++fieldRefreshes_;
	totalWork_ += field.clusterCount;
	fullMapBuilds_ += field.fullMapComputed ? 1u : 0u;
	field.stale = FALSE;

	refresh_.running = TRUE;
	refresh_.slot = slot;
	refresh_.revision = field.revision;
	refresh_.dueFrame = currentFrame + 1u + field.clusterCount / kBackgroundWorkPerFrame;
	refresh_.wholeMap = field.fullMapComputed;
	refresh_.clusters = field.clusterComputed;
	refresh_.congestion = congestion_;

	CachedField &layout = refresh_.layout;
	clearComputedClusters(layout);
	layout.goalX = field.goalX;
	layout.goalY = field.goalY;
	layout.goalLayer = field.goalLayer;
	layout.locoClass = field.locoClass;
	layout.activeBounds = field.activeBounds;
	layout.clusterCount = field.clusterCount;
	layout.fullMapComputed = FALSE;
	layout.layoutEpoch = topologyEpoch_;
	JobSystem::runInBackground(refreshJob, this);
}

void FlowFieldEngine::refreshJob(Int, void *context)
{
	FlowFieldEngine *engine = static_cast<FlowFieldEngine *>(context);
	BackgroundRefresh &refresh = engine->refresh_;
	engine->layOutCorridor(refresh.layout, refresh.clusters, refresh.wholeMap, FALSE, refresh.congestion, refresh.scratch);
}

void FlowFieldEngine::takeRefresh()
{
	JobSystem::finishBackground();
	refresh_.running = FALSE;
	CachedField &field = cache_[refresh_.slot];
	if (!field.inUse)
		return;
	if (field.revision != refresh_.revision)
	{
		field.stale = TRUE;	// grown, or another goal's by now: laid out again in a later turn
		return;
	}
	CachedField &layout = refresh_.layout;
	field.clusterComputed.swap(layout.clusterComputed);
	field.integration.swap(layout.integration);
	field.direction.swap(layout.direction);
	std::swap(field.fullMapComputed, layout.fullMapComputed);
	field.activeBounds = layout.activeBounds;
	field.clusterCount = layout.clusterCount;
	field.layoutEpoch = layout.layoutEpoch;
	++field.revision;
}

void FlowFieldEngine::onBridgeStateChanged(PathfindLayerEnum layer, Bool repaired, PathfindLayer layers[])
{
	if (!ready_)
		return;

	const int32_t slot = findBridgeSlot(layer);
	if (slot < 0)
		return;

	JobSystem::finishBackground();	// the refresh reads the bridges as they were when it began
	BridgeData &b = bridges_[slot];
	b.destroyed = !repaired;
	if (layers && !layers[layer].isUnused() && layers[layer].hasCells())
	{
		for (int32_t ly = 0; ly < b.height; ++ly)
		{
			for (int32_t lx = 0; lx < b.width; ++lx)
			{
				PathfindCell *bc = layers[layer].getCell(b.x0 + lx, b.y0 + ly);
				b.passable[ly * b.width + lx] = (repaired && bc && bc->getType() == PathfindCell::CELL_CLEAR) ? 1 : 0;
			}
		}
	}

	++topologyEpoch_;
	FlowGridRect dirty = clampRect({
		b.x0 - kBridgeApproachMargin,
		b.y0 - kBridgeApproachMargin,
		b.x0 + b.width + kBridgeApproachMargin,
		b.y0 + b.height + kBridgeApproachMargin
	});
	invalidateIntersectingFields(dirty);
}

int32_t FlowFieldEngine::allocateHpaNode(HpaLayer &layer, int32_t x, int32_t y, uint16_t clusterId, uint8_t clr)
{
	int32_t id = -1;
	if (!layer.freeNodeIds.empty())
	{
		id = layer.freeNodeIds.back();
		layer.freeNodeIds.pop_back();
	}
	else
	{
		id = static_cast<int32_t>(layer.nodes.size());
		layer.nodes.emplace_back();
	}
	AbstractNode &n = layer.nodes[id];
	n.x = x;
	n.y = y;
	n.clusterId = clusterId;
	n.clearance = clr;
	n.active = 1;
	n.edges.clear();
	return id;
}

void FlowFieldEngine::releaseHpaNode(HpaLayer &layer, int32_t nodeId)
{
	if (nodeId < 0 || nodeId >= static_cast<int32_t>(layer.nodes.size()))
		return;
	AbstractNode &n = layer.nodes[nodeId];
	if (!n.active)
		return;
	n.active = 0;
	n.edges.clear();
	layer.freeNodeIds.push_back(nodeId);
}

void FlowFieldEngine::buildFullHpaGraph()
{
	// updateHpaInDirtyRect over the whole grid, a locomotor class at a time with a load screen picture
	// between them
	for (uint8_t loco = 0; loco < FLOW_LOCO_CLASS_COUNT; ++loco)
	{
		updateHpaLayerInRegion(loco, 0, 0, clustersX_ - 1, clustersY_ - 1);
		layClusterWays();
		LoadScreen::pump();
	}
}

/* Every class at once, asked about or not. Left until a class was asked about, the wait gathered every building
	 since the start, and the first question stopped the game for a quarter of a second. */
void FlowFieldEngine::updateHpaInDirtyRect(const FlowGridRect &dirty)
{
	if (dirty.minX > dirty.maxX || dirty.minY > dirty.maxY)
		return;

	const int32_t minCx = std::max<int32_t>(0, dirty.minX / kClusterSize);
	const int32_t maxCx = std::min<int32_t>(clustersX_ - 1, dirty.maxX / kClusterSize);
	const int32_t minCy = std::max<int32_t>(0, dirty.minY / kClusterSize);
	const int32_t maxCy = std::min<int32_t>(clustersY_ - 1, dirty.maxY / kClusterSize);

	for (uint8_t loco = 0; loco < FLOW_LOCO_CLASS_COUNT; ++loco)
		updateHpaLayerInRegion(loco, minCx, minCy, maxCx, maxCy);
	layClusterWays();
}

void FlowFieldEngine::updateHpaLayerInRegion(uint8_t loco, int32_t minCx, int32_t minCy, int32_t maxCx, int32_t maxCy)
{
	HpaLayer &layer = hpaLayers_[loco];

	for (int32_t cy = minCy; cy <= maxCy; ++cy)
	{
		for (int32_t cx = minCx; cx <= maxCx; ++cx)
		{
			layer.clusterDirty[clusterIndex(cx, cy)] = 1;
			if (cy > 0)
				layer.hBorders[hBorderIndex(cx, cy - 1)].dirty = 1;
			if (cy < clustersY_ - 1)
				layer.hBorders[hBorderIndex(cx, cy)].dirty = 1;
			if (cx > 0)
				layer.vBorders[vBorderIndex(cx - 1, cy)].dirty = 1;
			if (cx < clustersX_ - 1)
				layer.vBorders[vBorderIndex(cx, cy)].dirty = 1;
		}
	}

	const int32_t hMinCy = std::max<int32_t>(0, minCy - 1);
	const int32_t hMaxCy = std::min<int32_t>(clustersY_ - 2, maxCy);
	for (int32_t cy = hMinCy; cy <= hMaxCy; ++cy)
	{
		for (int32_t cx = minCx; cx <= maxCx; ++cx)
		{
			Border &b = layer.hBorders[hBorderIndex(cx, cy)];
			if (!b.dirty)
				continue;
			b.dirty = 0;
			rebuildBorderPortals(layer, loco, cx, cy, TRUE);
			layer.clusterDirty[clusterIndex(cx, cy)] = 1;
			layer.clusterDirty[clusterIndex(cx, cy + 1)] = 1;
		}
		LoadScreen::pump();
	}

	const int32_t vMinCx = std::max<int32_t>(0, minCx - 1);
	const int32_t vMaxCx = std::min<int32_t>(clustersX_ - 2, maxCx);
	for (int32_t cy = minCy; cy <= maxCy; ++cy)
	{
		for (int32_t cx = vMinCx; cx <= vMaxCx; ++cx)
		{
			Border &b = layer.vBorders[vBorderIndex(cx, cy)];
			if (!b.dirty)
				continue;
			b.dirty = 0;
			rebuildBorderPortals(layer, loco, cx, cy, FALSE);
			layer.clusterDirty[clusterIndex(cx, cy)] = 1;
			layer.clusterDirty[clusterIndex(cx + 1, cy)] = 1;
		}
		LoadScreen::pump();
	}

	const int32_t extMinCx = std::max<int32_t>(0, minCx - 1);
	const int32_t extMaxCx = std::min<int32_t>(clustersX_ - 1, maxCx + 1);
	const int32_t extMinCy = std::max<int32_t>(0, minCy - 1);
	const int32_t extMaxCy = std::min<int32_t>(clustersY_ - 1, maxCy + 1);
	for (int32_t cy = extMinCy; cy <= extMaxCy; ++cy)
	{
		for (int32_t cx = extMinCx; cx <= extMaxCx; ++cx)
		{
			const int32_t cIdx = clusterIndex(cx, cy);
			if (!layer.clusterDirty[cIdx])
				continue;
			layer.clusterDirty[cIdx] = 0;
			queueClusterWays(loco, cx, cy);
		}
		// the whole grid at a map's load is a tenth of a second a class: a load screen picture a row
		LoadScreen::pump();
	}
}

void FlowFieldEngine::rebuildBorderPortals(HpaLayer &layer, uint8_t loco, int32_t cx, int32_t cy, Bool horizontal)
{
	Border &border = horizontal
		? layer.hBorders[hBorderIndex(cx, cy)]
		: layer.vBorders[vBorderIndex(cx, cy)];

	for (const PortalSpan &oldP : border.portals)
	{
		releaseHpaNode(layer, oldP.nodeA);
		releaseHpaNode(layer, oldP.nodeB);
	}
	border.portals.clear();

	const uint8_t reqClr = requiredClearance(loco);
	const int32_t startCoord = horizontal ? (cx * kClusterSize) : (cy * kClusterSize);
	const int32_t endCoord = std::min<int32_t>(horizontal ? width_ : height_, startCoord + kClusterSize);
	const int32_t fixedA = horizontal ? ((cy + 1) * kClusterSize - 1) : ((cx + 1) * kClusterSize - 1);
	const int32_t fixedB = fixedA + 1;

	auto isBridgeable = [&](int32_t t) -> Bool
	{
		const int32_t ax = horizontal ? t : fixedA;
		const int32_t ay = horizontal ? fixedA : t;
		const int32_t bx = horizontal ? t : fixedB;
		const int32_t by = horizontal ? fixedB : t;
		if (!isGroundPassable(loco, ax, ay) || !isGroundPassable(loco, bx, by))
			return FALSE;
		const uint8_t cA = clearance_[loco][cellIndex(ax, ay)];
		const uint8_t cB = clearance_[loco][cellIndex(bx, by)];
		return (std::min(cA, cB) >= reqClr) ? TRUE : FALSE;
	};

	int32_t runStart = -1;
	for (int32_t t = startCoord; t <= endCoord; ++t)
	{
		const Bool passable = (t < endCoord) && isBridgeable(t);
		if (passable)
		{
			if (runStart < 0)
				runStart = t;
		}
		else if (runStart >= 0)
		{
			emitPortalsForSpan(layer, cx, cy, horizontal, fixedA, fixedB, runStart, t - 1, loco);
			runStart = -1;
		}
	}
}

void FlowFieldEngine::emitPortalsForSpan(
	HpaLayer &layer,
	int32_t cx,
	int32_t cy,
	Bool horizontal,
	int32_t fixedA,
	int32_t fixedB,
	int32_t spanStart,
	int32_t spanEnd,
	uint8_t loco
)
{
	const uint16_t clusterA = static_cast<uint16_t>(clusterIndex(cx, cy));
	const uint16_t clusterB = static_cast<uint16_t>(
		horizontal ? clusterIndex(cx, cy + 1) : clusterIndex(cx + 1, cy)
	);

	for (int32_t segStart = spanStart; segStart <= spanEnd; segStart += kMaxPortalSpan)
	{
		const int32_t segEnd = std::min<int32_t>(spanEnd, segStart + kMaxPortalSpan - 1);
		const int32_t mid = (segStart + segEnd) / 2;

		int32_t bestT = mid;
		uint8_t bestClr = 0;
		for (int32_t t = segStart; t <= segEnd; ++t)
		{
			const int32_t ax = horizontal ? t : fixedA;
			const int32_t ay = horizontal ? fixedA : t;
			const int32_t bx = horizontal ? t : fixedB;
			const int32_t by = horizontal ? fixedB : t;
			const uint8_t c = std::min(clearance_[loco][cellIndex(ax, ay)], clearance_[loco][cellIndex(bx, by)]);
			if (c > bestClr || (c == bestClr && std::abs(t - mid) < std::abs(bestT - mid)))
			{
				bestClr = c;
				bestT = t;
			}
		}

		const int32_t ax = horizontal ? bestT : fixedA;
		const int32_t ay = horizontal ? fixedA : bestT;
		const int32_t bx = horizontal ? bestT : fixedB;
		const int32_t by = horizontal ? fixedB : bestT;

		const int32_t nodeA = allocateHpaNode(layer, ax, ay, clusterA, bestClr);
		const int32_t nodeB = allocateHpaNode(layer, bx, by, clusterB, bestClr);

		layer.nodes[nodeA].edges.push_back({ nodeB, kCardinalCost, bestClr, 1 });
		layer.nodes[nodeB].edges.push_back({ nodeA, kCardinalCost, bestClr, 1 });

		Border &b = horizontal
			? layer.hBorders[hBorderIndex(cx, cy)]
			: layer.vBorders[vBorderIndex(cx, cy)];
		b.portals.push_back({ nodeA, nodeB, static_cast<uint8_t>(segEnd - segStart + 1) });
	}
}

/* The cluster's border nodes lose their old edges to each other, and the new ones wait for layClusterWays: a
	 building going up is nine clusters in each of the four classes, and one after another they were a
	 twenty-seventh of a late 32 Insane match's tick. */
void FlowFieldEngine::queueClusterWays(uint8_t loco, int32_t cx, int32_t cy)
{
	if (clusterWays_.empty())
		clusterWays_.resize(kClusterWaysBatch);
	HpaLayer &layer = hpaLayers_[loco];
	ClusterWays &work = clusterWays_[clusterWaysCount_];
	work.loco = loco;
	work.cx = cx;
	work.cy = cy;
	work.nodeCount = 0;
	work.wayCount = 0;

	auto collectNode = [&](int32_t nodeId)
	{
		if (nodeId >= 0 && layer.nodes[nodeId].active && work.nodeCount < kMaxClusterNodes)
			work.nodes[work.nodeCount++] = nodeId;
	};

	if (cy > 0)
	{
		for (const auto &p : layer.hBorders[hBorderIndex(cx, cy - 1)].portals)
			collectNode(p.nodeB);
	}
	if (cy < clustersY_ - 1)
	{
		for (const auto &p : layer.hBorders[hBorderIndex(cx, cy)].portals)
			collectNode(p.nodeA);
	}
	if (cx > 0)
	{
		for (const auto &p : layer.vBorders[vBorderIndex(cx - 1, cy)].portals)
			collectNode(p.nodeB);
	}
	if (cx < clustersX_ - 1)
	{
		for (const auto &p : layer.vBorders[vBorderIndex(cx, cy)].portals)
			collectNode(p.nodeA);
	}

	for (int32_t i = 0; i < work.nodeCount; ++i)
	{
		auto &edges = layer.nodes[work.nodes[i]].edges;
		edges.erase(
			std::remove_if(
				edges.begin(),
				edges.end(),
				[&](const AbstractEdge &e)
				{
					return !e.isInterCluster || e.targetNode < 0 || !layer.nodes[e.targetNode].active;
				}
			),
			edges.end()
		);
	}

	if (work.nodeCount >= 2 && ++clusterWaysCount_ == kClusterWaysBatch)
		layClusterWays();
}

void FlowFieldEngine::findClusterWaysJob(Int index, void *engine)
{
	FlowFieldEngine *self = static_cast<FlowFieldEngine *>(engine);
	self->findClusterWays(self->clusterWays_[index]);
}

/// The queued clusters are searched side by side, then their edges go in one cluster after another.
void FlowFieldEngine::layClusterWays()
{
	JobSystem::parallel_for(clusterWaysCount_, 1, findClusterWaysJob, this);
	for (int32_t i = 0; i < clusterWaysCount_; ++i)
	{
		const ClusterWays &work = clusterWays_[i];
		std::vector<AbstractNode> &nodes = hpaLayers_[work.loco].nodes;
		for (int32_t w = 0; w < work.wayCount; ++w)
		{
			const ClusterWay &way = work.ways[w];
			const int32_t from = work.nodes[way.from];
			const int32_t to = work.nodes[way.to];
			nodes[from].edges.push_back({ to, way.cost, way.minClearance, 0 });
			nodes[to].edges.push_back({ from, way.cost, way.minClearance, 0 });
		}
	}
	clusterWaysCount_ = 0;
}

void FlowFieldEngine::findClusterWays(ClusterWays &work) const
{
	const HpaLayer &layer = hpaLayers_[work.loco];
	const uint8_t loco = work.loco;
	const int32_t nodeCount = work.nodeCount;
	const int32_t x0 = work.cx * kClusterSize;
	const int32_t y0 = work.cy * kClusterSize;
	const int32_t x1 = std::min<int32_t>(width_ - 1, x0 + kClusterSize - 1);
	const int32_t y1 = std::min<int32_t>(height_ - 1, y0 + kClusterSize - 1);

	std::array<uint16_t, kClusterCellCount> dist;
	std::array<uint8_t,  kClusterCellCount> minClr;
	std::array<uint8_t,  kClusterCellCount> closed;
	std::array<int32_t,  kClusterCellCount> targetSlot;
	std::array<uint8_t,  kClusterCellCount> heap;
	std::array<int16_t,  kClusterCellCount> heapPos;

	for (int32_t srcIdx = 0; srcIdx < nodeCount - 1; ++srcIdx)
	{
		dist.fill(kUnreachableCost);
		minClr.fill(0);
		closed.fill(0);
		targetSlot.fill(-1);
		heapPos.fill(-1);

		int32_t remainingTargets = 0;
		for (int32_t dstIdx = srcIdx + 1; dstIdx < nodeCount; ++dstIdx)
		{
			const AbstractNode &dstNode = layer.nodes[work.nodes[dstIdx]];
			const int32_t lIdx = (dstNode.y - y0) * kClusterSize + (dstNode.x - x0);
			if (targetSlot[lIdx] == -1)
			{
				targetSlot[lIdx] = dstIdx;
				++remainingTargets;
			}
		}

		const AbstractNode &srcNode = layer.nodes[work.nodes[srcIdx]];
		const uint8_t startLocal = static_cast<uint8_t>((srcNode.y - y0) * kClusterSize + (srcNode.x - x0));
		dist[startLocal] = 0;
		minClr[startLocal] = srcNode.clearance;

		int32_t heapSize = 0;
		auto lessCell = [&](uint8_t a, uint8_t b) -> Bool
		{
			if (dist[a] != dist[b])
				return dist[a] < dist[b];
			return a < b;
		};

		auto siftUp = [&](int32_t pos)
		{
			const uint8_t item = heap[pos];
			while (pos > 0)
			{
				const int32_t parent = (pos - 1) >> 1;
				if (!lessCell(item, heap[parent]))
					break;
				heap[pos] = heap[parent];
				heapPos[heap[pos]] = static_cast<int16_t>(pos);
				pos = parent;
			}
			heap[pos] = item;
			heapPos[item] = static_cast<int16_t>(pos);
		};

		auto pushOrDecrease = [&](uint8_t cell)
		{
			if (heapPos[cell] >= 0)
			{
				siftUp(heapPos[cell]);
			}
			else
			{
				const int32_t pos = heapSize++;
				heap[pos] = cell;
				heapPos[cell] = static_cast<int16_t>(pos);
				siftUp(pos);
			}
		};

		auto popHeap = [&]() -> uint8_t
		{
			const uint8_t top = heap[0];
			heapPos[top] = -1;
			const uint8_t last = heap[--heapSize];
			if (heapSize > 0)
			{
				int32_t pos = 0;
				while (true)
				{
					const int32_t left = (pos << 1) + 1;
					if (left >= heapSize)
						break;
					const int32_t right = left + 1;
					int32_t smallest = left;
					if (right < heapSize && lessCell(heap[right], heap[left]))
						smallest = right;
					if (!lessCell(heap[smallest], last))
						break;
					heap[pos] = heap[smallest];
					heapPos[heap[pos]] = static_cast<int16_t>(pos);
					pos = smallest;
				}
				heap[pos] = last;
				heapPos[last] = static_cast<int16_t>(pos);
			}
			return top;
		};

		pushOrDecrease(startLocal);

		while (heapSize > 0 && remainingTargets > 0)
		{
			const uint8_t currLocal = popHeap();
			if (closed[currLocal])
				continue;
			closed[currLocal] = 1;

			if (targetSlot[currLocal] != -1)
			{
				ClusterWay &way = work.ways[work.wayCount++];
				way.from = static_cast<uint8_t>(srcIdx);
				way.to = static_cast<uint8_t>(targetSlot[currLocal]);
				way.minClearance = minClr[currLocal];
				way.cost = dist[currLocal];
				--remainingTargets;
				if (remainingTargets == 0)
					break;
			}

			const int32_t lx = currLocal % kClusterSize;
			const int32_t ly = currLocal / kClusterSize;
			const int32_t gx = x0 + lx;
			const int32_t gy = y0 + ly;

			for (int32_t dir = 0; dir < kDirCount; ++dir)
			{
				const int32_t nx = gx + kDx[dir];
				const int32_t ny = gy + kDy[dir];
				if (nx < x0 || nx > x1 || ny < y0 || ny > y1)
					continue;

				const Bool isDiag = (dir >= kCardinalCount);
				if (isDiag)
				{
					if (!isGroundPassable(loco, gx + kDx[dir], gy) || !isGroundPassable(loco, gx, gy + kDy[dir]))
						continue;
				}

				// no congestion: it is not saved, and a loaded game rebuilds these edges at zero, so an
				// edge priced with it would route the corridor and the walk estimate differently after a load
				const uint16_t stepCost = computeStepCost(loco, nx, ny, isDiag, nullptr);
				if (stepCost == kUnreachableCost)
					continue;

				const uint8_t nLocal = static_cast<uint8_t>((ny - y0) * kClusterSize + (nx - x0));
				if (closed[nLocal])
					continue;

				const uint32_t candDist = static_cast<uint32_t>(dist[currLocal]) + static_cast<uint32_t>(stepCost);
				const uint16_t clampedDist = (candDist > kMaxValidCost) ? kMaxValidCost : static_cast<uint16_t>(candDist);
				if (clampedDist < dist[nLocal])
				{
					dist[nLocal] = clampedDist;
					minClr[nLocal] = std::min(minClr[currLocal], clearance_[loco][cellIndex(nx, ny)]);
					pushOrDecrease(nLocal);
				}
			}
		}
	}
}

Bool FlowFieldEngine::findClusterCorridor(
	uint8_t loco,
	int32_t startCx,
	int32_t startCy,
	int32_t goalCx,
	int32_t goalCy,
	std::vector<uint8_t> &outAllowedClusters,
	int32_t *outFirstNode,
	int32_t *outLastNode,
	Bool searchNearToo
)
{
	outAllowedClusters.assign(totalClusters_, 0);
	if (outFirstNode)
		*outFirstNode = -1;
	if (outLastNode)
		*outLastNode = -1;

	auto markPaddedCluster = [&](int32_t cx, int32_t cy)
	{
		for (int32_t dy = -2; dy <= 2; ++dy)
		{
			const int32_t ny = cy + dy;
			if (ny < 0 || ny >= clustersY_)
				continue;
			for (int32_t dx = -2; dx <= 2; ++dx)
			{
				const int32_t nx = cx + dx;
				if (nx < 0 || nx >= clustersX_)
					continue;
				outAllowedClusters[clusterIndex(nx, ny)] = 1;
			}
		}
	};

	if (!searchNearToo && std::abs(startCx - goalCx) <= kShortRangeClusterDist && std::abs(startCy - goalCy) <= kShortRangeClusterDist)
	{
		const int32_t loX = std::max<int32_t>(0, std::min(startCx, goalCx) - 2);
		const int32_t hiX = std::min<int32_t>(clustersX_ - 1, std::max(startCx, goalCx) + 2);
		const int32_t loY = std::max<int32_t>(0, std::min(startCy, goalCy) - 2);
		const int32_t hiY = std::min<int32_t>(clustersY_ - 1, std::max(startCy, goalCy) + 2);
		for (int32_t cy = loY; cy <= hiY; ++cy)
		{
			for (int32_t cx = loX; cx <= hiX; ++cx)
				outAllowedClusters[clusterIndex(cx, cy)] = 1;
		}
		return TRUE;
	}

	const HpaLayer &layer = hpaLayers_[loco];
	const int32_t nodeCount = static_cast<int32_t>(layer.nodes.size());
	if (nodeCount == 0)
		return FALSE;

	if (static_cast<int32_t>(scratchAstarG_.size()) < nodeCount)
	{
		scratchAstarG_.resize(nodeCount, 0);
		scratchAstarStamp_.resize(nodeCount, 0);
		scratchAstarParent_.resize(nodeCount, -1);
	}
	++astarStamp_;
	if (astarStamp_ == 0)
	{
		scratchAstarStamp_.assign(scratchAstarStamp_.size(), 0);
		astarStamp_ = 1;
	}

	const uint16_t startClusterId = static_cast<uint16_t>(clusterIndex(startCx, startCy));
	const uint16_t goalClusterId = static_cast<uint16_t>(clusterIndex(goalCx, goalCy));
	const int32_t goalCenterX = goalCx * kClusterSize + kClusterSize / 2;
	const int32_t goalCenterY = goalCy * kClusterSize + kClusterSize / 2;

	struct OpenItem
	{
		uint32_t f;
		int32_t  nodeId;
	};
	std::vector<OpenItem> open;
	open.reserve(128);

	auto cmpOpen = [](const OpenItem &a, const OpenItem &b) -> Bool
	{
		if (a.f != b.f)
			return a.f > b.f;
		return a.nodeId > b.nodeId;
	};

	for (int32_t i = 0; i < nodeCount; ++i)
	{
		const AbstractNode &n = layer.nodes[i];
		if (!n.active || n.clusterId != startClusterId)
			continue;
		scratchAstarStamp_[i] = astarStamp_;
		scratchAstarG_[i] = 0;
		scratchAstarParent_[i] = -1;
		const uint32_t h = static_cast<uint32_t>(octileHeuristic(n.x, n.y, goalCenterX, goalCenterY));
		open.push_back({ h, i });
		std::push_heap(open.begin(), open.end(), cmpOpen);
	}

	int32_t reachedGoalNode = -1;
	while (!open.empty())
	{
		std::pop_heap(open.begin(), open.end(), cmpOpen);
		const OpenItem curr = open.back();
		open.pop_back();

		const AbstractNode &currNode = layer.nodes[curr.nodeId];
		if (currNode.clusterId == goalClusterId)
		{
			reachedGoalNode = curr.nodeId;
			break;
		}

		const uint32_t currG = scratchAstarG_[curr.nodeId];
		for (const AbstractEdge &e : currNode.edges)
		{
			if (e.targetNode < 0 || !layer.nodes[e.targetNode].active)
				continue;
			const uint32_t nextG = currG + static_cast<uint32_t>(e.cost);
			if (scratchAstarStamp_[e.targetNode] != astarStamp_ || nextG < scratchAstarG_[e.targetNode])
			{
				scratchAstarStamp_[e.targetNode] = astarStamp_;
				scratchAstarG_[e.targetNode] = nextG;
				scratchAstarParent_[e.targetNode] = curr.nodeId;
				const AbstractNode &tn = layer.nodes[e.targetNode];
				const uint32_t f = nextG + static_cast<uint32_t>(octileHeuristic(tn.x, tn.y, goalCenterX, goalCenterY));
				open.push_back({ f, e.targetNode });
				std::push_heap(open.begin(), open.end(), cmpOpen);
			}
		}

		for (const BridgeData &b : bridges_)
		{
			if (b.destroyed)
				continue;
			const int32_t bStartCx = b.startCell.x / kClusterSize;
			const int32_t bStartCy = b.startCell.y / kClusterSize;
			const int32_t bEndCx = b.endCell.x / kClusterSize;
			const int32_t bEndCy = b.endCell.y / kClusterSize;
			const uint16_t cA = static_cast<uint16_t>(clusterIndex(bStartCx, bStartCy));
			const uint16_t cB = static_cast<uint16_t>(clusterIndex(bEndCx, bEndCy));
			if (currNode.clusterId != cA && currNode.clusterId != cB)
				continue;

			const uint16_t destCluster = (currNode.clusterId == cA) ? cB : cA;
			const uint32_t bridgeCost = static_cast<uint32_t>(
				octileHeuristic(b.startCell.x, b.startCell.y, b.endCell.x, b.endCell.y)
			) + kCardinalCost;
			for (int32_t i = 0; i < nodeCount; ++i)
			{
				const AbstractNode &tn = layer.nodes[i];
				if (!tn.active || tn.clusterId != destCluster)
					continue;
				const uint32_t nextG = currG + bridgeCost;
				if (scratchAstarStamp_[i] != astarStamp_ || nextG < scratchAstarG_[i])
				{
					scratchAstarStamp_[i] = astarStamp_;
					scratchAstarG_[i] = nextG;
					scratchAstarParent_[i] = curr.nodeId;
					const uint32_t f = nextG + static_cast<uint32_t>(octileHeuristic(tn.x, tn.y, goalCenterX, goalCenterY));
					open.push_back({ f, i });
					std::push_heap(open.begin(), open.end(), cmpOpen);
				}
			}
		}
	}

	if (reachedGoalNode < 0)
		return FALSE;

	markPaddedCluster(startCx, startCy);
	markPaddedCluster(goalCx, goalCy);
	int32_t trace = reachedGoalNode;
	if (outLastNode)
		*outLastNode = reachedGoalNode;
	while (trace >= 0)
	{
		const uint16_t cId = layer.nodes[trace].clusterId;
		markPaddedCluster(cId % clustersX_, cId / clustersX_);
		if (outFirstNode)
			*outFirstNode = trace;
		trace = scratchAstarParent_[trace];
	}

	return TRUE;
}

/* How far a walk from `from` to `to` is on the cluster graph, in world units: findClusterCorridor's
	 portal-to-portal cost plus straight legs from the two cells to the first and last portal, or the
	 straight line within two clusters.  Negative when it cannot say (off the map, no route on the
	 graph).  Integer costs and one scale at the end, so every machine reads the same number.
	 ponytail: the portal costs carry the vehicle wall band and congestion, so beside buildings it
	 reads a little long, and within two clusters a river or a block of buildings is not seen; exact
	 would be a field build per question. */
Real FlowFieldEngine::estimateWalkDistance(FlowLocoClass loco, const Coord3D &from, const Coord3D &to)
{
	if (!ready_)
		return -1.0f;
	const int32_t sx = REAL_TO_INT_FLOOR(from.x / PATHFIND_CELL_SIZE_F);
	const int32_t sy = REAL_TO_INT_FLOOR(from.y / PATHFIND_CELL_SIZE_F);
	const int32_t gx = REAL_TO_INT_FLOOR(to.x / PATHFIND_CELL_SIZE_F);
	const int32_t gy = REAL_TO_INT_FLOOR(to.y / PATHFIND_CELL_SIZE_F);
	if (!inBounds(sx, sy) || !inBounds(gx, gy))
		return -1.0f;

	const uint8_t l = static_cast<uint8_t>(loco);
	int32_t firstNode = -1;
	int32_t lastNode = -1;
	if (!findClusterCorridor(l, sx >> kClusterShift, sy >> kClusterShift, gx >> kClusterShift, gy >> kClusterShift,
			scratchAllowedClusters_, &firstNode, &lastNode))
		return -1.0f;

	uint32_t cost = static_cast<uint32_t>(octileHeuristic(sx, sy, gx, gy));
	if (firstNode >= 0 && lastNode >= 0)
	{
		const AbstractNode &a = hpaLayers_[l].nodes[firstNode];
		const AbstractNode &b = hpaLayers_[l].nodes[lastNode];
		cost = static_cast<uint32_t>(octileHeuristic(sx, sy, a.x, a.y)) + scratchAstarG_[lastNode] +
			static_cast<uint32_t>(octileHeuristic(b.x, b.y, gx, gy));
	}
	return static_cast<Real>(cost) * PATHFIND_CELL_SIZE_F / static_cast<Real>(kCardinalCost);
}

ICoord2D FlowFieldEngine::quantizeGoalCell(
	int32_t goalX,
	int32_t goalY,
	PathfindLayerEnum goalLayer,
	FlowLocoClass loco
) const
{
	ICoord2D out;
	out.x = goalX;
	out.y = goalY;
	if (goalLayer != LAYER_GROUND)
		return out;

	const int32_t ax = std::min<int32_t>(width_ - 1, (goalX & kSnapBlockMask) + kSnapBlockHalf);
	const int32_t ay = std::min<int32_t>(height_ - 1, (goalY & kSnapBlockMask) + kSnapBlockHalf);
	if (inBounds(ax, ay) && isGroundPassable(loco, ax, ay) && isGroundLineClear(static_cast<uint8_t>(loco), goalX, goalY, ax, ay))
	{
		out.x = ax;
		out.y = ay;
	}
	return out;
}

/* How far from its goal, in cells, a path may take another goal's field, by how many fields are in use:
	 none while there is plenty of room, so a match of ordinary size keeps a field per goal block. */
static int32_t sharedAnchorReach(int32_t fieldsInUse)
{
	if (fieldsInUse < FlowFieldEngine::kMaxCachedFields / 2)
		return 0;
	if (fieldsInUse < FlowFieldEngine::kMaxCachedFields * 3 / 4)
		return 16;
	return fieldsInUse < FlowFieldEngine::kMaxCachedFields ? 32 : 64;
}

/* A formation's goals fall in as many 8x8 blocks as it covers, and ten thousand units' in over a
	 thousand. Every field past the last slot was refused, and each refusal was two classic searches over
	 13000 cells: with 10000 units on an attack move, the whole of the queue's budget, every frame. A
	 field ending near the goal, in sight of it, takes the unit all but the last stretch, which
	 sampleDirection drives straight.
	 ponytail: a load starts with no field and no congestion, as it always has, so a loaded battle this
	 crowded picks other anchors than the one that was saved, and lays afresh a field the saved one still
	 steered by after a building went up on it; the cache would have to go in the save. */
ICoord2D FlowFieldEngine::chooseAnchor(
	int32_t goalX,
	int32_t goalY,
	PathfindLayerEnum goalLayer,
	FlowLocoClass loco,
	UnsignedInt currentFrame
) const
{
	ICoord2D anchor = quantizeGoalCell(goalX, goalY, goalLayer, loco);
	if (goalLayer != LAYER_GROUND)
		return anchor;

	int32_t fieldsInUse = 0;
	for (const CachedField &cf : cache_)
		fieldsInUse += (cf.inUse && currentFrame - cf.lastUsedFrame <= kStaleIdleFrames) ? 1 : 0;

	int32_t nearest = sharedAnchorReach(fieldsInUse) + 1;
	for (const CachedField &cf : cache_)
	{
		if (!cf.inUse || cf.goalLayer != goalLayer || cf.locoClass != loco || cf.topologyEpoch != topologyEpoch_)
			continue;
		const int32_t distance = std::max(std::abs(cf.goalX - goalX), std::abs(cf.goalY - goalY));
		if (distance < nearest && isGroundLineClear(static_cast<uint8_t>(loco), goalX, goalY, cf.goalX, cf.goalY))
		{
			nearest = distance;
			anchor.x = cf.goalX;
			anchor.y = cf.goalY;
		}
	}
	return anchor;
}

void FlowFieldEngine::clearComputedClusters(CachedField &field) const
{
	++field.revision;
	if (static_cast<int32_t>(field.integration.size()) != totalNodeCount_)
	{
		field.integration.assign(totalNodeCount_, kUnreachableCost);
		field.direction.assign(totalNodeCount_, kDirGoal);
		field.clusterComputed.assign(totalClusters_, 0);
		return;
	}

	if (field.fullMapComputed)
	{
		std::fill(field.integration.begin(), field.integration.end(), kUnreachableCost);
		std::fill(field.direction.begin(), field.direction.end(), kDirGoal);
		std::fill(field.clusterComputed.begin(), field.clusterComputed.end(), 0);
		return;
	}

	for (int32_t cy = 0; cy < clustersY_; ++cy)
	{
		for (int32_t cx = 0; cx < clustersX_; ++cx)
		{
			const int32_t cIdx = clusterIndex(cx, cy);
			if (!field.clusterComputed[cIdx])
				continue;
			field.clusterComputed[cIdx] = 0;
			const int32_t x0 = cx * kClusterSize;
			const int32_t y0 = cy * kClusterSize;
			const int32_t x1 = std::min<int32_t>(width_ - 1, x0 + kClusterSize - 1);
			const int32_t y1 = std::min<int32_t>(height_ - 1, y0 + kClusterSize - 1);
			for (int32_t y = y0; y <= y1; ++y)
			{
				const int32_t rowBase = y * width_ + x0;
				const int32_t rowLen = x1 - x0 + 1;
				std::fill_n(&field.integration[rowBase], rowLen, kUnreachableCost);
				std::fill_n(&field.direction[rowBase], rowLen, kDirGoal);
			}
		}
	}

	if (totalNodeCount_ > groundCellCount_)
	{
		const int32_t bridgeNodes = totalNodeCount_ - groundCellCount_;
		std::fill_n(&field.integration[groundCellCount_], bridgeNodes, kUnreachableCost);
		std::fill_n(&field.direction[groundCellCount_], bridgeNodes, kDirGoal);
	}
}

FlowFieldEngine::CachedField *FlowFieldEngine::findOrAllocateField(
	int32_t goalX,
	int32_t goalY,
	PathfindLayerEnum goalLayer,
	FlowLocoClass loco,
	UnsignedInt currentFrame,
	Bool &outCreated
)
{
	outCreated = FALSE;
	int32_t freeSlot = -1;
	int32_t lruSlot = 0;
	UnsignedInt oldestFrame = 0xFFFFFFFFu;

	for (int32_t i = 0; i < kMaxCachedFields; ++i)
	{
		CachedField &cf = cache_[i];
		if (cf.inUse &&
			cf.goalX == goalX &&
			cf.goalY == goalY &&
			cf.goalLayer == goalLayer &&
			cf.locoClass == loco &&
			cf.topologyEpoch == topologyEpoch_)
		{
			cf.lastUsedFrame = currentFrame;
			++cacheHits_;
			return &cf;
		}
		if (!cf.inUse && freeSlot < 0)
			freeSlot = i;
		if (cf.inUse && cf.lastUsedFrame < oldestFrame)
		{
			oldestFrame = cf.lastUsedFrame;
			lruSlot = i;
		}
	}

	/* Every slot steered by in the last two seconds: evicting one only moved the build to its units on
		 the next frame, which evicted another (874 of 2460 evictions in a 4-AI match took a field used
		 within the second). No field instead; the request takes the classic search. */
	if (freeSlot < 0 && currentFrame - oldestFrame <= kStaleIdleFrames)
		return NULL;
	const int32_t slot = (freeSlot >= 0) ? freeSlot : lruSlot;
	CachedField &cf = cache_[slot];
	clearComputedClusters(cf);
	cf.inUse = TRUE;
	cf.goalX = goalX;
	cf.goalY = goalY;
	cf.goalLayer = goalLayer;
	cf.locoClass = loco;
	cf.topologyEpoch = topologyEpoch_;
	cf.groundEpoch = topologyEpoch_;
	cf.layoutEpoch = topologyEpoch_;
	cf.lastUsedFrame = currentFrame;
	cf.activeBounds = { goalX, goalY, goalX, goalY };
	cf.fullMapComputed = FALSE;
	cf.stale = FALSE;
	cf.clusterCount = 0;

	outCreated = TRUE;
	++cacheMisses_;
	return &cf;
}

void FlowFieldEngine::invalidateIntersectingFields(const FlowGridRect &dirty)
{
	for (int32_t i = 0; i < kMaxCachedFields; ++i)
	{
		CachedField &cf = cache_[i];
		if (!cf.inUse)
			continue;
		if (fieldTouches(cf, dirty))
			cf.inUse = FALSE;
		else
			cf.topologyEpoch = topologyEpoch_;
	}
}

/* A building going up or coming down leaves the fields it touches to be steered by until each is laid out
	 again beside the tick. Dropped instead, as they were, they came back in the object walk, one whole layout
	 after another: with 32 Insane computers building all over the map, a twelfth of a late tick. A unit the
	 change shuts the way of does not wait (sampleField). */
void FlowFieldEngine::noteGroundMoved(const FlowGridRect &dirty)
{
	for (CachedField &cf : cache_)
	{
		if (!cf.inUse)
			continue;
		cf.topologyEpoch = topologyEpoch_;
		if (!fieldTouches(cf, dirty))
			continue;
		cf.groundEpoch = topologyEpoch_;
		// a whole-map field costs a whole map to lay out again, wanted or not
		cf.inUse = !cf.fullMapComputed;
	}
}

void FlowFieldEngine::markIntersectingFieldsStale(const FlowGridRect &dirty)
{
	for (int32_t i = 0; i < kMaxCachedFields; ++i)
	{
		CachedField &cf = cache_[i];
		if (cf.inUse && fieldTouches(cf, dirty))
			cf.stale = TRUE;
	}
}

/* Whether a change in the rect reaches anything the field laid out. The bounding box of a corridor
	 that runs diagonally across the map is most of the map, so every building placed anywhere dropped it;
	 the clusters it computed are the real test. */
Bool FlowFieldEngine::fieldTouches(const CachedField &cf, const FlowGridRect &dirty) const
{
	if (dirty.maxX < cf.activeBounds.minX || dirty.minX > cf.activeBounds.maxX ||
		dirty.maxY < cf.activeBounds.minY || dirty.minY > cf.activeBounds.maxY)
		return FALSE;
	if (cf.fullMapComputed)
		return TRUE;
	const FlowGridRect r = clampRect(dirty);
	if (r.minX > r.maxX || r.minY > r.maxY || cf.clusterComputed.empty())
		return FALSE;
	for (int32_t cy = r.minY >> kClusterShift; cy <= (r.maxY >> kClusterShift); ++cy)
	{
		for (int32_t cx = r.minX >> kClusterShift; cx <= (r.maxX >> kClusterShift); ++cx)
		{
			if (cf.clusterComputed[clusterIndex(cx, cy)])
				return TRUE;
		}
	}
	return FALSE;
}

void FlowFieldEngine::invalidateAllFields()
{
	for (int32_t i = 0; i < kMaxCachedFields; ++i)
		cache_[i].inUse = FALSE;
}

void FlowFieldEngine::runCorridorDijkstra(
	CachedField &field,
	const std::vector<uint8_t> &allowedClusters,
	Bool unrestrictedFallback,
	Bool growFromSeam
)
{
	// grown from the seam it still holds cells as old as they were
	if (!growFromSeam)
		field.layoutEpoch = topologyEpoch_;
	const uint32_t laidOut = layOutCorridor(field, allowedClusters, unrestrictedFallback, growFromSeam, congestion_, scratch_);
	fullMapBuilds_ += unrestrictedFallback ? 1u : 0u;
	frameWork_ += laidOut;
	totalWork_ += laidOut;
}

uint32_t FlowFieldEngine::layOutCorridor(
	CachedField &field,
	const std::vector<uint8_t> &allowedClusters,
	Bool unrestrictedFallback,
	Bool growFromSeam,
	const std::vector<uint8_t> &congestion,
	BuildScratch &scratch
) const
{
	++field.revision;
	const uint8_t loco = static_cast<uint8_t>(field.locoClass);
	for (auto &b : scratch.buckets)
		b.clear();

	const int32_t goalNode = toNodeIndex(field.goalX, field.goalY, field.goalLayer);
	if (goalNode < 0)
		return 0;

	/* Every queued cost has to sit within kBucketCount of the one being settled. An expansion once queued
		 the whole edge of the old field at its smoothed costs, spread over thousands, all at the start; the
		 Dial buckets then dropped every seed more than 256 above the lowest, the new start was never
		 reached, and the field fell back to the whole map (1245 whole-map builds
		 in one 180-unit order and its refreshes). */
	if (unrestrictedFallback)
	{
		std::fill(field.integration.begin(), field.integration.end(), kUnreachableCost);
		std::fill(field.direction.begin(), field.direction.end(), kDirGoal);
		std::fill(field.clusterComputed.begin(), field.clusterComputed.end(), 1);
		field.fullMapComputed = TRUE;
		field.activeBounds = { 0, 0, width_ - 1, height_ - 1 };
	}
	/* A seam expansion's sources are the old field's ground cells beside the new clusters, at their own costs.
		 They wait in cost order and each joins the buckets when the search reaches its cost, so the queue still
		 never holds anything kBucketCount past the cost being settled. */
	std::vector<uint64_t> &seamSeeds = scratch.seamSeeds;
	seamSeeds.clear();
	size_t seedAt = 0;
	int32_t queuedCount = 0;
	uint32_t curCost = 0;
	if (growFromSeam)
	{
		for (int32_t cy = 0; cy < clustersY_; ++cy)
		{
			for (int32_t cx = 0; cx < clustersX_; ++cx)
			{
				if (!allowedClusters[clusterIndex(cx, cy)])
					continue;
				const int32_t x0 = cx * kClusterSize;
				const int32_t y0 = cy * kClusterSize;
				const int32_t x1 = std::min<int32_t>(width_ - 1, x0 + kClusterSize - 1);
				const int32_t y1 = std::min<int32_t>(height_ - 1, y0 + kClusterSize - 1);
				for (int32_t y = y0; y <= y1; ++y)
				{
					for (int32_t x = x0; x <= x1; ++x)
					{
						// only the cells on the cluster's rim can touch another cluster
						if (x != x0 && x != x1 && y != y0 && y != y1)
							continue;
						for (int32_t dir = 0; dir < kDirCount; ++dir)
						{
							const int32_t nx = x + kDx[dir];
							const int32_t ny = y + kDy[dir];
							if (!inBounds(nx, ny))
								continue;
							const int32_t nCluster = clusterIndex(nx / kClusterSize, ny / kClusterSize);
							const int32_t nIdx = cellIndex(nx, ny);
							if (field.clusterComputed[nCluster] && !allowedClusters[nCluster] && field.integration[nIdx] < kUnreachableCost)
								seamSeeds.push_back((static_cast<uint64_t>(field.integration[nIdx]) << 32) | static_cast<uint32_t>(nIdx));
						}
					}
				}
			}
		}
		std::sort(seamSeeds.begin(), seamSeeds.end());
		seamSeeds.erase(std::unique(seamSeeds.begin(), seamSeeds.end()), seamSeeds.end());
		if (!seamSeeds.empty())
			curCost = static_cast<uint32_t>(seamSeeds[0] >> 32);
	}
	else
	{
		field.integration[goalNode] = 0;
		field.direction[goalNode] = kDirGoal;
		scratch.buckets[0].push_back(goalNode);
		queuedCount = 1;
	}

	uint32_t laidOut = 0;
	if (unrestrictedFallback)
	{
		laidOut = static_cast<uint32_t>(totalClusters_);
		field.clusterCount = laidOut;
	}
	else
	{
		if (!growFromSeam)
			field.clusterCount = 0;
		for (int32_t cy = 0; cy < clustersY_; ++cy)
		{
			for (int32_t cx = 0; cx < clustersX_; ++cx)
			{
				const int32_t cIdx = clusterIndex(cx, cy);
				if (allowedClusters[cIdx])
				{
					++laidOut;
					++field.clusterCount;
					field.clusterComputed[cIdx] = 1;
					const int32_t x0 = cx * kClusterSize;
					const int32_t y0 = cy * kClusterSize;
					const int32_t x1 = std::min<int32_t>(width_ - 1, x0 + kClusterSize - 1);
					const int32_t y1 = std::min<int32_t>(height_ - 1, y0 + kClusterSize - 1);
					if (x0 < field.activeBounds.minX) field.activeBounds.minX = x0;
					if (y0 < field.activeBounds.minY) field.activeBounds.minY = y0;
					if (x1 > field.activeBounds.maxX) field.activeBounds.maxX = x1;
					if (y1 > field.activeBounds.maxY) field.activeBounds.maxY = y1;
				}
			}
		}
	}

	auto relaxNode = [&](int32_t nextNode, uint32_t candCost)
	{
		const uint16_t clamped = (candCost > kMaxValidCost) ? kMaxValidCost : static_cast<uint16_t>(candCost);
		if (clamped < field.integration[nextNode])
		{
			field.integration[nextNode] = clamped;
			scratch.buckets[clamped % kBucketCount].push_back(nextNode);
			++queuedCount;
		}
	};

	const uint8_t *costRow = cost_[loco].data();
	const uint8_t *clearRow = clearance_[loco].data();
	const uint8_t *medialRow = medial_[loco].data();
	const uint8_t *roadRow = road_.data();
	const uint8_t *congestionRow = congestion.empty() ? NULL : congestion.data();
	// the clusters a step may enter: the field's own, or a seam expansion's new ones alone
	const uint8_t *computedRow = growFromSeam ? allowedClusters.data() : field.clusterComputed.data();
	const Bool clearPenalty = (loco != FLOW_LOCO_INFANTRY);
	uint32_t clearPenaltyOf[kClearanceWallMax];
	for (uint32_t clr = 0; clr < kClearanceWallMax; ++clr)
		clearPenaltyOf[clr] = (kClearancePenaltyPeak * (kClearanceWallMax - clr) * (kClearanceWallMax - clr)) / (kClearanceWallMax * kClearanceWallMax);

	while (queuedCount > 0 || seedAt < seamSeeds.size())
	{
		while (seedAt < seamSeeds.size() && static_cast<uint32_t>(seamSeeds[seedAt] >> 32) == curCost)
		{
			scratch.buckets[curCost % kBucketCount].push_back(static_cast<int32_t>(seamSeeds[seedAt] & 0xFFFFFFFFu));
			++queuedCount;
			++seedAt;
		}
		auto &bucket = scratch.buckets[curCost % kBucketCount];
		if (bucket.empty())
		{
			// nothing queued at all: straight on to the next seed's cost
			if (queuedCount == 0)
				curCost = static_cast<uint32_t>(seamSeeds[seedAt] >> 32);
			else
				++curCost;
			if (curCost > kMaxValidCost)
				break;
			continue;
		}

		const int32_t currNode = bucket.back();
		bucket.pop_back();
		--queuedCount;

		const uint16_t currDist = field.integration[currNode];
		if (currDist > curCost)
			continue;

		int32_t cx, cy, bridgeSlot;
		PathfindLayerEnum cLayer;
		fromNodeIndex(currNode, cx, cy, cLayer, bridgeSlot);

		if (cLayer == LAYER_GROUND)
		{
			// computeStepCost and isGroundPassable written out over raw rows: the same arithmetic, the
			// hottest loop of every field build
			for (int32_t dir = 0; dir < kDirCount; ++dir)
			{
				const int32_t nx = cx + kDx[dir];
				const int32_t ny = cy + kDy[dir];
				if (nx < 0 || nx >= width_ || ny < 0 || ny >= height_)
					continue;

				if (!unrestrictedFallback && !computedRow[(ny >> kClusterShift) * clustersX_ + (nx >> kClusterShift)])
					continue;

				const Bool isDiag = (dir >= kCardinalCount);
				if (isDiag)
				{
					// both side cells are in bounds whenever the diagonal one is
					if (costRow[currNode + kDx[dir]] == kBlockedCost || costRow[currNode + kDy[dir] * width_] == kBlockedCost)
						continue;
				}

				const int32_t nIdx = ny * width_ + nx;
				const uint8_t baseCost = costRow[nIdx];
				if (baseCost == kBlockedCost)
					continue;
				uint32_t step = static_cast<uint32_t>(isDiag ? kDiagonalCost : kCardinalCost) * static_cast<uint32_t>(baseCost);
				if (clearPenalty)
				{
					const uint32_t clr = clearRow[nIdx];
					if (clr < kClearanceWallMax)
						step += clearPenaltyOf[clr];
					if (roadRow[nIdx])
						step = std::max<uint32_t>(1, step * kRoadStepNum / kRoadStepDen);
					else if (medialRow[nIdx])
					{
						const int32_t pastNear = std::max(std::abs(nx - field.goalX), std::abs(ny - field.goalY)) - kMedialFadeNear;
						if (pastNear > 0)
							step += medialRow[nIdx] * static_cast<uint32_t>(std::min(pastNear, kMedialFadeFull - kMedialFadeNear)) / static_cast<uint32_t>(kMedialFadeFull - kMedialFadeNear);
					}
				}
				if (congestionRow)
					step += congestionRow[nIdx];

				relaxNode(nIdx, static_cast<uint32_t>(currDist) + step);
			}

			if (!growFromSeam && !bridges_.empty() && groundBridgePortal_[currNode] >= 0)
			{
				const int32_t bi = groundBridgePortal_[currNode];
				const BridgeData &b = bridges_[bi];
				if (!b.destroyed)
				{
					/* Straight up where the deck covers this cell, onto the deck beside it only where it does
						 not: the steps off a deck in buildDirectionsForClusters.  With both, the deck cell beside
						 cost what the deck here did, had no lower neighbour, read as the goal, and a soldier
						 reaching it turned on the spot there for good. */
					const int32_t sameNode = toNodeIndex(cx, cy, b.layer);
					if (sameNode >= 0)
					{
						relaxNode(sameNode, static_cast<uint32_t>(currDist) + kCardinalCost);
					}
					else
					{
						for (int32_t dir = 0; dir < kCardinalCount; ++dir)
						{
							const int32_t bNode = toNodeIndex(cx + kDx[dir], cy + kDy[dir], b.layer);
							if (bNode >= 0)
								relaxNode(bNode, static_cast<uint32_t>(currDist) + kCardinalCost);
						}
					}
				}
			}
		}
		else if (bridgeSlot >= 0)
		{
			const BridgeData &b = bridges_[bridgeSlot];
			for (int32_t dir = 0; dir < kDirCount; ++dir)
			{
				const int32_t nx = cx + kDx[dir];
				const int32_t ny = cy + kDy[dir];
				const Bool isDiag = (dir >= kCardinalCount);
				const int32_t bNode = toNodeIndex(nx, ny, b.layer);
				if (bNode >= 0)
				{
					if (isDiag)
					{
						if (toNodeIndex(cx + kDx[dir], cy, b.layer) < 0 || toNodeIndex(cx, cy + kDy[dir], b.layer) < 0)
							continue;
					}
					relaxNode(bNode, static_cast<uint32_t>(currDist) + (isDiag ? kDiagonalCost : kCardinalCost));
				}
				else if (!isDiag && isGroundPassable(loco, nx, ny) && groundBridgePortal_[cellIndex(nx, ny)] == bridgeSlot)
				{
					if (unrestrictedFallback || field.clusterComputed[clusterIndex(nx / kClusterSize, ny / kClusterSize)])
					{
						const uint16_t stepCost = computeStepCost(loco, nx, ny, FALSE, congestionRow);
						if (stepCost != kUnreachableCost)
							relaxNode(cellIndex(nx, ny), static_cast<uint32_t>(currDist) + stepCost);
					}
				}
			}

			if (isGroundPassable(loco, cx, cy) && groundBridgePortal_[cellIndex(cx, cy)] == bridgeSlot)
			{
				if (unrestrictedFallback || field.clusterComputed[clusterIndex(cx / kClusterSize, cy / kClusterSize)])
				{
					const uint16_t stepCost = computeStepCost(loco, cx, cy, FALSE, congestionRow);
					if (stepCost != kUnreachableCost)
						relaxNode(cellIndex(cx, cy), static_cast<uint32_t>(currDist) + stepCost);
				}
			}
		}
	}

	smoothPotentialField(field, allowedClusters, unrestrictedFallback, scratch);
	if (!growFromSeam)
	{
		liftBridgeHollows(field, scratch);
		buildDirectionsForClusters(field, allowedClusters, unrestrictedFallback);
		return laidOut;
	}
	// an old cell beside the seam may now have a lower neighbour in the new clusters: its cluster's directions too
	scratch.seamClusters.assign(totalClusters_, 0);
	for (int32_t cy = 0; cy < clustersY_; ++cy)
	{
		for (int32_t cx = 0; cx < clustersX_; ++cx)
		{
			if (!allowedClusters[clusterIndex(cx, cy)])
				continue;
			for (int32_t ny = std::max<int32_t>(0, cy - 1); ny <= std::min<int32_t>(clustersY_ - 1, cy + 1); ++ny)
				for (int32_t nx = std::max<int32_t>(0, cx - 1); nx <= std::min<int32_t>(clustersX_ - 1, cx + 1); ++nx)
					scratch.seamClusters[clusterIndex(nx, ny)] = field.clusterComputed[clusterIndex(nx, ny)];
		}
	}
	buildDirectionsForClusters(field, scratch.seamClusters, FALSE);
	return laidOut;
}

Bool FlowFieldEngine::clusterHasBridgePortal(int32_t cx, int32_t cy) const
{
	const int32_t x0 = cx * kClusterSize;
	const int32_t y0 = cy * kClusterSize;
	const int32_t x1 = std::min<int32_t>(width_ - 1, x0 + kClusterSize - 1);
	const int32_t y1 = std::min<int32_t>(height_ - 1, y0 + kClusterSize - 1);
	for (int32_t y = y0; y <= y1; ++y)
		for (int32_t x = x0; x <= x1; ++x)
			if (groundBridgePortal_[cellIndex(x, y)] >= 0)
				return TRUE;
	return FALSE;
}

void FlowFieldEngine::smoothPotentialField(
	CachedField &field,
	const std::vector<uint8_t> &clustersToUpdate,
	Bool allClusters,
	BuildScratch &scratch
) const
{
	const uint8_t loco = static_cast<uint8_t>(field.locoClass);
	const int32_t goalNode = toNodeIndex(field.goalX, field.goalY, field.goalLayer);
	static constexpr int32_t kFluidPasses = 16;
	static constexpr uint32_t kWallReflectPush = 28;
	static constexpr size_t kLiftWorkPerCell = 32;	// queue entries a smoothed cell may cost the lift, at most
	const uint8_t *costRow = cost_[loco].data();

	/* Which cells a pass averages, and which of their four sides lead to a reachable passable cell,
		 cannot change between passes (an average stays under kUnreachableCost), so they are found once
		 and the sixteen passes walk the list in the order the cluster loop visits them: the same
		 Gauss-Seidel sweep, the same integers, a third of the time. */
	std::vector<uint32_t> &smoothCells = scratch.smoothCells;
	smoothCells.clear();
	for (int32_t cy = 0; cy < clustersY_; ++cy)
	{
		for (int32_t cx = 0; cx < clustersX_; ++cx)
		{
			const int32_t cIdx = clusterIndex(cx, cy);
			if (!allClusters && !clustersToUpdate[cIdx])
				continue;

			const int32_t x0 = cx * kClusterSize;
			const int32_t y0 = cy * kClusterSize;
			const int32_t x1 = std::min<int32_t>(width_ - 1, x0 + kClusterSize - 1);
			const int32_t y1 = std::min<int32_t>(height_ - 1, y0 + kClusterSize - 1);

			for (int32_t y = y0; y <= y1; ++y)
			{
				for (int32_t x = x0; x <= x1; ++x)
				{
					const int32_t idx = cellIndex(x, y);
					if (idx == goalNode || field.integration[idx] == kUnreachableCost)
						continue;
					if (!bridges_.empty() && groundBridgePortal_[idx] >= 0)
						continue;

					uint32_t open = 0;
					for (int32_t dir = 0; dir < kCardinalCount; ++dir)
					{
						const int32_t nx = x + kDx[dir];
						const int32_t ny = y + kDy[dir];
						if (inBounds(nx, ny) && isGroundPassable(loco, nx, ny) && field.integration[cellIndex(nx, ny)] < kUnreachableCost)
							open |= 1u << dir;
					}
					// the cell index in the low 28 bits, its open sides above (maps stay far under 2^28 cells)
					smoothCells.push_back(static_cast<uint32_t>(idx) | (open << 28));
				}
			}
		}
	}

	const int32_t sideStep[kCardinalCount] = { -width_, 1, width_, -1 };	// kDx/kDy order
	uint16_t *integ = field.integration.data();
	const size_t count = smoothCells.size();
	for (int32_t pass = 0; pass < kFluidPasses; ++pass)
	{
		for (size_t i = 0; i < count; ++i)
		{
			const uint32_t packed = smoothCells[i];
			const int32_t idx = static_cast<int32_t>(packed & 0x0FFFFFFFu);
			const uint32_t open = packed >> 28;
			const uint32_t wall = static_cast<uint32_t>(integ[idx]) + kWallReflectPush;
			uint32_t sum = 0;
			for (int32_t dir = 0; dir < kCardinalCount; ++dir)
				sum += (open & (1u << dir)) ? static_cast<uint32_t>(integ[idx + sideStep[dir]]) : wall;

			uint32_t avg = (sum + 2u) >> 2;
			if (avg < 1u)
				avg = 1u;
			if (avg > kMaxValidCost)
				avg = kMaxValidCost;
			integ[idx] = static_cast<uint16_t>(avg);
		}
	}

	/* The average can dig a hollow: a cell at or under every open side has no direction and reads as
		 a second goal, and a unit reaching it circles there for good. Tournament Urban's field had 11
		 of them before roads and 20 with the road discount (PathLab flowfield.py, FLOW_SMOOTH_FLOOR).
		 Every such cell is lifted to one over its lowest neighbour, first in first out from the sweep's
		 order; a lift can sink a neighbour under its own lowest, so its neighbours are queued too.
		 "Neighbour" is what buildDirectionsForClusters steps to, the eight with its corner rule: the
		 four sides alone missed a pocket whose way down was a diagonal past cells the corridor never
		 reached, and lifting that pocket one step at a time toward kMaxValidCost ran a replay-check
		 match out of memory. With the same eight every lift is bounded by the Dijkstra chain down to
		 the goal or a bridge portal, neither of which is smoothed. */
	const int32_t neighbourStep[kDirCount] = {
		kDx[0] + kDy[0] * width_, kDx[1] + kDy[1] * width_, kDx[2] + kDy[2] * width_, kDx[3] + kDy[3] * width_,
		kDx[4] + kDy[4] * width_, kDx[5] + kDy[5] * width_, kDx[6] + kDy[6] * width_, kDx[7] + kDy[7] * width_ };
	// all zero between builds: wiping the whole map's worth here was a memset of every ground cell per build
	std::vector<uint8_t> &smoothOpen = scratch.smoothOpen;
	std::vector<int32_t> &liftQueue = scratch.liftQueue;
	if (static_cast<int32_t>(smoothOpen.size()) != groundCellCount_)
		smoothOpen.assign(groundCellCount_, 0);
	liftQueue.clear();
	for (size_t i = 0; i < count; ++i)
	{
		const int32_t idx = static_cast<int32_t>(smoothCells[i] & 0x0FFFFFFFu);
		smoothOpen[idx] = 1;
		liftQueue.push_back(idx);
	}
	// ponytail: a hard cap on the work in case some other link down is missed; a field past it keeps
	// its hollows (units circle there) instead of the process running out of memory.
	const size_t liftBudget = count * kLiftWorkPerCell;
	for (size_t head = 0; head < liftQueue.size(); ++head)
	{
		const int32_t idx = liftQueue[head];
		const int32_t x = idx % width_;
		const int32_t y = idx / width_;
		uint8_t reachable = 0;
		uint32_t lowest = kMaxValidCost;
		for (int32_t dir = 0; dir < kDirCount; ++dir)
		{
			const int32_t nx = x + kDx[dir];
			const int32_t ny = y + kDy[dir];
			if (nx < 0 || nx >= width_ || ny < 0 || ny >= height_)
				continue;
			if (dir >= kCardinalCount
				&& (costRow[idx + kDx[dir]] == kBlockedCost || costRow[idx + kDy[dir] * width_] == kBlockedCost))
				continue;
			reachable |= static_cast<uint8_t>(1u << dir);
			lowest = std::min<uint32_t>(lowest, integ[idx + neighbourStep[dir]]);
		}
		if (integ[idx] > lowest || lowest >= kMaxValidCost)
			continue;
		integ[idx] = static_cast<uint16_t>(lowest + 1u);
		for (int32_t dir = 0; dir < kDirCount; ++dir)
		{
			const int32_t next = idx + neighbourStep[dir];
			if ((reachable & (1u << dir)) && smoothOpen[next] && liftQueue.size() < liftBudget)
				liftQueue.push_back(next);
		}
	}
	for (size_t i = 0; i < count; ++i)
		smoothOpen[smoothCells[i] & 0x0FFFFFFFu] = 0;
}

/* The smoothing leaves a bridge's portals at their search cost while the ground round them rises, so the
	 portal a deck comes down on could be left under everything beside it: no way on, read as the goal, and
	 whoever stepped off the deck there stayed.  Lifted like any hollow, one over the lowest cell
	 buildDirectionsForClusters steps to from it, and so on over the deck and out the other end. */
void FlowFieldEngine::liftBridgeHollows(CachedField &field, BuildScratch &scratch) const
{
	static constexpr size_t kLiftWorkPerNode = 32;	// queue entries a node may cost, at most
	const uint8_t loco = static_cast<uint8_t>(field.locoClass);
	const int32_t goalNode = toNodeIndex(field.goalX, field.goalY, field.goalLayer);
	std::vector<uint16_t> &integ = field.integration;
	std::vector<int32_t> &queue = scratch.liftQueue;
	queue.clear();
	size_t nodes = scratch.smoothCells.size();
	for (const BridgeData &b : bridges_)
	{
		// a fallen bridge's portals as well: the smoothing passes them by all the same
		queue.insert(queue.end(), b.groundPortals.begin(), b.groundPortals.end());
		nodes += b.groundPortals.size() + static_cast<size_t>(b.width) * b.height;
	}
	const size_t budget = nodes * kLiftWorkPerNode;

	for (size_t head = 0; head < queue.size(); ++head)
	{
		const int32_t node = queue[head];
		if (node == goalNode || integ[node] == kUnreachableCost)
			continue;
		int32_t x, y, slot;
		PathfindLayerEnum layer;
		fromNodeIndex(node, x, y, layer, slot);
		const Bool onDeck = layer != LAYER_GROUND;
		if (!onDeck)
			slot = groundBridgePortal_[node];
		const Bool hasDeck = slot >= 0 && !bridges_[slot].destroyed;
		const PathfindLayerEnum deckLayer = hasDeck ? bridges_[slot].layer : LAYER_GROUND;
		auto isOpen = [&](int32_t atX, int32_t atY)
		{
			return onDeck ? toNodeIndex(atX, atY, deckLayer) >= 0 : isGroundPassable(loco, atX, atY);
		};

		uint32_t lowest = kMaxValidCost;
		for (int32_t dir = 0; dir < kDirCount; ++dir)
		{
			const int32_t nx = x + kDx[dir];
			const int32_t ny = y + kDy[dir];
			if (isOpen(nx, ny) && (dir < kCardinalCount || (isOpen(nx, y) && isOpen(x, ny))))
				lowest = std::min<uint32_t>(lowest, integ[toNodeIndex(nx, ny, layer)]);
		}
		// the other layer: this cell, then the four beside it
		int32_t across[1 + kCardinalCount];
		for (int32_t each = 0; each <= kCardinalCount; ++each)
		{
			const int32_t nx = each ? x + kDx[each - 1] : x;
			const int32_t ny = each ? y + kDy[each - 1] : y;
			across[each] = -1;
			if (!hasDeck)
				continue;
			if (!onDeck)
				across[each] = toNodeIndex(nx, ny, deckLayer);
			else if (isGroundPassable(loco, nx, ny) && groundBridgePortal_[cellIndex(nx, ny)] == slot)
				across[each] = cellIndex(nx, ny);
			const Bool isStep = across[each] >= 0 && (!onDeck || each == 0 || toNodeIndex(nx, ny, deckLayer) < 0);
			if (isStep)
				lowest = std::min<uint32_t>(lowest, integ[across[each]]);
		}

		if (integ[node] > lowest || lowest >= kMaxValidCost)
			continue;
		integ[node] = static_cast<uint16_t>(lowest + 1u);
		if (queue.size() >= budget)
			continue;
		for (int32_t dir = 0; dir < kDirCount; ++dir)
		{
			if (isOpen(x + kDx[dir], y + kDy[dir]))
				queue.push_back(toNodeIndex(x + kDx[dir], y + kDy[dir], layer));
		}
		for (int32_t other : across)
		{
			if (other >= 0)
				queue.push_back(other);
		}
	}
}

void FlowFieldEngine::buildDirectionsForClusters(
	CachedField &field,
	const std::vector<uint8_t> &clustersToUpdate,
	Bool allClusters
) const
{
	const uint8_t loco = static_cast<uint8_t>(field.locoClass);
	const int32_t goalNode = toNodeIndex(field.goalX, field.goalY, field.goalLayer);
	const uint8_t *costRow = cost_[loco].data();

	for (int32_t cy = 0; cy < clustersY_; ++cy)
	{
		for (int32_t cx = 0; cx < clustersX_; ++cx)
		{
			const int32_t cIdx = clusterIndex(cx, cy);
			if (!allClusters && !clustersToUpdate[cIdx])
				continue;

			const int32_t x0 = cx * kClusterSize;
			const int32_t y0 = cy * kClusterSize;
			const int32_t x1 = std::min<int32_t>(width_ - 1, x0 + kClusterSize - 1);
			const int32_t y1 = std::min<int32_t>(height_ - 1, y0 + kClusterSize - 1);

			for (int32_t y = y0; y <= y1; ++y)
			{
				for (int32_t x = x0; x <= x1; ++x)
				{
					const int32_t idx = cellIndex(x, y);
					if (idx == goalNode)
					{
						field.direction[idx] = kDirGoal;
						continue;
					}
					if (field.integration[idx] == kUnreachableCost)
					{
						field.direction[idx] = kDirGoal;
						continue;
					}

					uint16_t bestCost = field.integration[idx];
					uint8_t bestDir = kDirGoal;

					for (int32_t dir = 0; dir < kDirCount; ++dir)
					{
						const int32_t nx = x + kDx[dir];
						const int32_t ny = y + kDy[dir];
						if (nx < 0 || nx >= width_ || ny < 0 || ny >= height_)
							continue;
						const Bool isDiag = (dir >= kCardinalCount);
						if (isDiag)
						{
							// both side cells are in bounds whenever the diagonal one is
							if (costRow[idx + kDx[dir]] == kBlockedCost || costRow[idx + kDy[dir] * width_] == kBlockedCost)
								continue;
						}
						const uint16_t nCost = field.integration[ny * width_ + nx];
						if (nCost < bestCost)
						{
							bestCost = nCost;
							bestDir = static_cast<uint8_t>(dir);
						}
					}

					if (!bridges_.empty() && groundBridgePortal_[idx] >= 0)
					{
						const int32_t bi = groundBridgePortal_[idx];
						const BridgeData &b = bridges_[bi];
						if (!b.destroyed)
						{
							const int32_t sameNode = toNodeIndex(x, y, b.layer);
							if (sameNode >= 0 && field.integration[sameNode] < bestCost)
							{
								bestCost = field.integration[sameNode];
								bestDir = kDirLayerSwapOnly;
							}
							for (int32_t dir = 0; dir < kCardinalCount; ++dir)
							{
								const int32_t bNode = toNodeIndex(x + kDx[dir], y + kDy[dir], b.layer);
								if (bNode >= 0 && field.integration[bNode] < bestCost)
								{
									bestCost = field.integration[bNode];
									bestDir = static_cast<uint8_t>(dir + kDirCount);
								}
							}
						}
					}

					field.direction[idx] = bestDir;
				}
			}
		}
	}

	for (size_t bi = 0; bi < bridges_.size(); ++bi)
	{
		const BridgeData &b = bridges_[bi];
		if (b.destroyed)
			continue;
		for (int32_t ly = 0; ly < b.height; ++ly)
		{
			for (int32_t lx = 0; lx < b.width; ++lx)
			{
				if (!b.passable[ly * b.width + lx])
					continue;
				const int32_t gx = b.x0 + lx;
				const int32_t gy = b.y0 + ly;
				const int32_t bNode = b.nodeBase + ly * b.width + lx;
				if (bNode == goalNode)
				{
					field.direction[bNode] = kDirGoal;
					continue;
				}
				if (field.integration[bNode] == kUnreachableCost)
				{
					field.direction[bNode] = kDirGoal;
					continue;
				}

				uint16_t bestCost = field.integration[bNode];
				uint8_t bestDir = kDirGoal;

				for (int32_t dir = 0; dir < kDirCount; ++dir)
				{
					const int32_t nx = gx + kDx[dir];
					const int32_t ny = gy + kDy[dir];
					const Bool isDiag = (dir >= kCardinalCount);
					const int32_t nbNode = toNodeIndex(nx, ny, b.layer);
					if (nbNode >= 0)
					{
						if (isDiag && (toNodeIndex(gx + kDx[dir], gy, b.layer) < 0 || toNodeIndex(gx, gy + kDy[dir], b.layer) < 0))
							continue;
						if (field.integration[nbNode] < bestCost)
						{
							bestCost = field.integration[nbNode];
							bestDir = static_cast<uint8_t>(dir);
						}
					}
					else if (!isDiag && isGroundPassable(loco, nx, ny) && groundBridgePortal_[cellIndex(nx, ny)] == static_cast<int32_t>(bi))
					{
						const int32_t gNode = cellIndex(nx, ny);
						if (field.integration[gNode] < bestCost)
						{
							bestCost = field.integration[gNode];
							bestDir = static_cast<uint8_t>(dir + kDirCount);
						}
					}
				}

				if (isGroundPassable(loco, gx, gy) && groundBridgePortal_[cellIndex(gx, gy)] == static_cast<int32_t>(bi))
				{
					const int32_t gNode = cellIndex(gx, gy);
					if (field.integration[gNode] < bestCost)
					{
						bestCost = field.integration[gNode];
						bestDir = kDirLayerSwapOnly;
					}
				}

				field.direction[bNode] = bestDir;
			}
		}
	}
}

void FlowFieldEngine::ensureStartCoveredInField(
	CachedField &field,
	int32_t startX,
	int32_t startY,
	PathfindLayerEnum startLayer,
	Bool searchNearToo
)
{
	const int32_t startNode = toNodeIndex(startX, startY, startLayer);
	if (startNode < 0)
		return;
	if (field.integration[startNode] != kUnreachableCost)
		return;
	if (field.fullMapComputed)
		return;
	/* A unit standing on a cell its locomotor cannot enter (pushed onto a cliff edge or into a
		 footprint) is never reached from the goal, so neither search below can answer it: it used to
		 cost a whole-map build every time it asked. sampleDirection moves it to the nearest open cell. */
	if (startLayer == LAYER_GROUND && !isGroundPassable(static_cast<uint8_t>(field.locoClass), startX, startY))
		return;

	const int32_t startCx = startX / kClusterSize;
	const int32_t startCy = startY / kClusterSize;
	const int32_t goalCx = field.goalX / kClusterSize;
	const int32_t goalCy = field.goalY / kClusterSize;

	/* A corridor the cluster graph finds but the cells do not connect means the start is walled off from
		 the goal (a pocket between buildings, a goal ringed by them). The whole-map search that used to
		 follow never reached such a start: 452 of 452 in a 16v16 match, each one the whole map, and the
		 field it left was dropped by the next building placed anywhere, so the same stuck unit paid for
		 it again a few frames later. Such a unit follows its waypoint path instead, as it did after the
		 whole-map search failed. */
	if (findClusterCorridor(static_cast<uint8_t>(field.locoClass), startCx, startCy, goalCx, goalCy, scratchAllowedClusters_, nullptr, nullptr, searchNearToo))
	{
		// nothing new to lay out: the field's own clusters already said the start is cut off, unless a building
		// has come down on them since
		Bool corridorAddsClusters = FALSE;
		for (int32_t c = 0; c < totalClusters_ && !corridorAddsClusters; ++c)
			corridorAddsClusters = scratchAllowedClusters_[c] && !field.clusterComputed[c];
		if (!corridorAddsClusters && !field.groundMoved())
			return;

		++fieldExpansions_;
		/* Only the corridor's new clusters are laid out, from the edge of what the field already holds at its
			 costs as they stand. Laying the whole field out again from the goal for every new cluster, its sixteen
			 smoothing passes included, was a tenth of a 32 Insane match's tick. A bridge crossing into the new
			 clusters still takes the whole field again: the seam search walks the ground alone. */
		/* A new field has nothing laid out yet to grow from, and a start in a cluster the field already holds lies in
			 a pocket of it the old search never reached, reachable only through the new clusters and back: both are
			 laid out from the goal. */
		Bool seamCrossesBridge = !field.clusterComputed[clusterIndex(goalCx, goalCy)] || field.clusterComputed[clusterIndex(startCx, startCy)];
		for (int32_t c = 0; c < totalClusters_; ++c)
		{
			scratchAllowedClusters_[c] = scratchAllowedClusters_[c] && !field.clusterComputed[c];
			if (scratchAllowedClusters_[c] && !bridges_.empty() && clusterHasBridgePortal(c % clustersX_, c / clustersX_))
				seamCrossesBridge = TRUE;
		}
		if (!seamCrossesBridge)
		{
			runCorridorDijkstra(field, scratchAllowedClusters_, FALSE, TRUE);
			return;
		}
		// what the field already covers is laid out again with the new corridor, from the goal
		for (int32_t c = 0; c < totalClusters_; ++c)
			scratchAllowedClusters_[c] |= field.clusterComputed[c];
		clearComputedClusters(field);
		runCorridorDijkstra(field, scratchAllowedClusters_, FALSE);
		return;
	}

	/* No corridor from one stretch of ground to another: the graph holds every crossing of a cluster's edge, so
		 the start stands in a pocket. Two such units on a 672x672 map cost ten whole-map builds of 40 to 50 ms,
		 the first and then each refresh, and neither was ever reached. A bridge deck has no portals of its own. */
	if (startLayer == LAYER_GROUND && field.goalLayer == LAYER_GROUND)
		return;

	++fieldExpansions_;
	runCorridorDijkstra(field, scratchAllowedClusters_, TRUE);
}

Bool FlowFieldEngine::ensureReachable(
	int32_t startX,
	int32_t startY,
	PathfindLayerEnum startLayer,
	int32_t goalX,
	int32_t goalY,
	PathfindLayerEnum goalLayer,
	FlowLocoClass locoClass,
	UnsignedInt currentFrame,
	ICoord2D *outAnchorGoal
)
{
	if (!ready_ || !inBounds(startX, startY) || !inBounds(goalX, goalY))
		return FALSE;

	const ICoord2D anchor = chooseAnchor(goalX, goalY, goalLayer, locoClass, currentFrame);
	if (outAnchorGoal)
		*outAnchorGoal = anchor;

	if (toNodeIndex(anchor.x, anchor.y, goalLayer) < 0)
		return FALSE;

	const int32_t startNode = toNodeIndex(startX, startY, startLayer);
	if (startNode < 0)
		return FALSE;

	Bool created = FALSE;
	CachedField *field = findOrAllocateField(anchor.x, anchor.y, goalLayer, locoClass, currentFrame, created);
	if (!field)
		return FALSE;

	ensureStartCoveredInField(*field, startX, startY, startLayer);
	return (field->integration[startNode] != kUnreachableCost) ? TRUE : FALSE;
}

Bool FlowFieldEngine::findNearestPassableCell(
	int32_t targetX,
	int32_t targetY,
	PathfindLayerEnum targetLayer,
	FlowLocoClass locoClass,
	int32_t maxRadius,
	ICoord2D &outCell,
	const ICoord2D *toward
) const
{
	if (!ready_)
		return FALSE;

	/* `toward` (the walker's own cell) picks, on the first ring with an open cell, the one nearest the
		 walker: a goal inside a footprint used to come out on whichever side the scan met first, low y
		 then low x, and the unit walked round the building to reach it. */
	const int32_t cx = std::max<int32_t>(0, std::min<int32_t>(width_ - 1, targetX));
	const int32_t cy = std::max<int32_t>(0, std::min<int32_t>(height_ - 1, targetY));
	if (toNodeIndex(cx, cy, targetLayer) >= 0 && (targetLayer != LAYER_GROUND || isGroundPassable(locoClass, cx, cy)))
	{
		outCell.x = cx;
		outCell.y = cy;
		return TRUE;
	}

	for (int32_t r = 1; r <= maxRadius; ++r)
	{
		int32_t bestTowardSq = 0x7FFFFFFF;
		int32_t bestDistSq = 0x7FFFFFFF;
		Bool found = FALSE;
		for (int32_t dy = -r; dy <= r; ++dy)
		{
			for (int32_t dx = -r; dx <= r; ++dx)
			{
				if (std::abs(dx) != r && std::abs(dy) != r)
					continue;
				const int32_t nx = cx + dx;
				const int32_t ny = cy + dy;
				if (!inBounds(nx, ny))
					continue;
				// a bridge's own deck cells, never the ground under it
				if (targetLayer == LAYER_GROUND ? isGroundPassable(locoClass, nx, ny) : toNodeIndex(nx, ny, targetLayer) >= 0)
				{
					const int32_t dSq = dx * dx + dy * dy;
					const int32_t tSq = toward ? (nx - toward->x) * (nx - toward->x) + (ny - toward->y) * (ny - toward->y) : 0;
					if (tSq < bestTowardSq || (tSq == bestTowardSq && dSq < bestDistSq))
					{
						bestTowardSq = tSq;
						bestDistSq = dSq;
						outCell.x = nx;
						outCell.y = ny;
						found = TRUE;
					}
				}
			}
		}
		if (found)
			return TRUE;
	}

	return FALSE;
}

Bool FlowFieldEngine::sampleWithoutField(
	const Coord3D &unitPos,
	PathfindLayerEnum unitLayer,
	const Coord3D &exactGoalPos,
	int32_t anchorGoalX,
	int32_t anchorGoalY,
	PathfindLayerEnum goalLayer,
	FlowLocoClass locoClass,
	FlowSampleResult &res,
	ICoord2D &outStart,
	PathfindLayerEnum &outStartLayer
) const
{
	res.valid = FALSE;
	res.deferred = FALSE;
	res.atGoal = FALSE;
	res.steerPos = exactGoalPos;
	res.distRemaining = 0.0f;
	res.bendDist = 0.0f;
	res.bendCos = 1.0f;
	res.layer = unitLayer;

	if (!ready_)
		return TRUE;

	const Real dxGoal = exactGoalPos.x - unitPos.x;
	const Real dyGoal = exactGoalPos.y - unitPos.y;
	const Real distGoalSq = dxGoal * dxGoal + dyGoal * dyGoal;
	if (unitLayer == goalLayer && distGoalSq <= kDirectGoalSnapDist * kDirectGoalSnapDist)
	{
		res.valid = TRUE;
		res.atGoal = (distGoalSq <= (PATHFIND_CELL_SIZE_F * 0.5f) * (PATHFIND_CELL_SIZE_F * 0.5f));
		res.steerPos = exactGoalPos;
		res.distRemaining = sqrtf(distGoalSq);
		res.layer = goalLayer;
		return TRUE;
	}

	int32_t ux = REAL_TO_INT_FLOOR(unitPos.x / PATHFIND_CELL_SIZE_F);
	int32_t uy = REAL_TO_INT_FLOOR(unitPos.y / PATHFIND_CELL_SIZE_F);
	ux = std::max<int32_t>(0, std::min<int32_t>(width_ - 1, ux));
	uy = std::max<int32_t>(0, std::min<int32_t>(height_ - 1, uy));

	const int32_t egx = std::max<int32_t>(0, std::min<int32_t>(width_ - 1, REAL_TO_INT_FLOOR(exactGoalPos.x / PATHFIND_CELL_SIZE_F)));
	const int32_t egy = std::max<int32_t>(0, std::min<int32_t>(height_ - 1, REAL_TO_INT_FLOOR(exactGoalPos.y / PATHFIND_CELL_SIZE_F)));
	// a shared field ends short of the goal (chooseAnchor): from there on, and a little before, the unit
	// drives straight at the goal, or the field would turn it back to where it ends
	int32_t directApproachCells = 4;
	const int32_t anchorToGoal = std::max(std::abs(anchorGoalX - egx), std::abs(anchorGoalY - egy));
	if (anchorToGoal > kSnapBlockHalf)
		directApproachCells += anchorToGoal * 3 / 2;	// a diagonal is 1.42 times its longer side
	const Real directApproachDist = PATHFIND_CELL_SIZE_F * static_cast<Real>(directApproachCells);
	if (unitLayer == LAYER_GROUND && goalLayer == LAYER_GROUND && distGoalSq <= directApproachDist * directApproachDist)
	{
		if (isGroundLineClear(static_cast<uint8_t>(locoClass), ux, uy, egx, egy))
		{
			res.valid = TRUE;
			res.steerPos = exactGoalPos;
			res.distRemaining = sqrtf(distGoalSq);
			res.layer = LAYER_GROUND;
			return TRUE;
		}
	}

	PathfindLayerEnum effLayer = unitLayer;
	int32_t startNode = toNodeIndex(ux, uy, effLayer);
	if (startNode < 0 && effLayer != LAYER_GROUND)
	{
		/* On a cell of the deck's rail the way on is the deck beside it.  Read from the ground under the
			 deck, shut or water, it steered for whatever bank lay nearest and pressed the unit into the rail. */
		ICoord2D deckCell;
		if (findNearestPassableCell(ux, uy, effLayer, locoClass, 2, deckCell))
		{
			ux = deckCell.x;
			uy = deckCell.y;
		}
		else
		{
			effLayer = LAYER_GROUND;
		}
		startNode = toNodeIndex(ux, uy, effLayer);
	}
	outStart.x = ux;
	outStart.y = uy;
	outStartLayer = effLayer;
	return startNode < 0;
}

int32_t FlowFieldEngine::findField(int32_t goalX, int32_t goalY, PathfindLayerEnum goalLayer, FlowLocoClass loco) const
{
	for (int32_t i = 0; i < kMaxCachedFields; ++i)
	{
		const CachedField &cf = cache_[i];
		if (cf.inUse &&
			cf.goalX == goalX &&
			cf.goalY == goalY &&
			cf.goalLayer == goalLayer &&
			cf.locoClass == loco &&
			cf.topologyEpoch == topologyEpoch_)
			return i;
	}
	return -1;
}

void FlowFieldEngine::sampleAhead(
	const Coord3D &unitPos,
	PathfindLayerEnum unitLayer,
	const Coord3D &exactGoalPos,
	int32_t anchorGoalX,
	int32_t anchorGoalY,
	PathfindLayerEnum goalLayer,
	FlowLocoClass locoClass,
	FlowSampleAhead &ahead
) const
{
	ahead.ready = FALSE;
	ahead.fieldSlot = -1;
	ahead.fieldRevision = 0;

	ICoord2D start;
	PathfindLayerEnum startLayer;
	if (!sampleWithoutField(unitPos, unitLayer, exactGoalPos, anchorGoalX, anchorGoalY, goalLayer, locoClass, ahead.result, start, startLayer))
	{
		ahead.fieldSlot = findField(anchorGoalX, anchorGoalY, goalLayer, locoClass);
		if (ahead.fieldSlot < 0)
			return;
		const CachedField &field = cache_[ahead.fieldSlot];
		if (field.integration[toNodeIndex(start.x, start.y, startLayer)] == kUnreachableCost)
			return;
		ahead.fieldRevision = field.revision;
		if (!sampleField(&field, unitPos, exactGoalPos, start, startLayer, ahead.result))
			return;
	}
	ahead.unitPos = unitPos;
	ahead.unitLayer = unitLayer;
	ahead.exactGoalPos = exactGoalPos;
	ahead.topologyEpoch = topologyEpoch_;
	ahead.ready = TRUE;
}

Bool FlowFieldEngine::sampleStands(const FlowSampleAhead &ahead) const
{
	if (!ahead.ready || ahead.topologyEpoch != topologyEpoch_)
		return FALSE;
	return ahead.fieldSlot < 0
		|| (cache_[ahead.fieldSlot].inUse && cache_[ahead.fieldSlot].revision == ahead.fieldRevision);
}

Bool FlowFieldEngine::takeSampleAhead(
	FlowSampleAhead &ahead,
	const Coord3D &unitPos,
	PathfindLayerEnum unitLayer,
	const Coord3D &exactGoalPos,
	UnsignedInt currentFrame,
	FlowSampleResult &out
)
{
	const Bool stands = sampleStands(ahead);
	ahead.ready = FALSE;
	if (!stands || ahead.unitLayer != unitLayer
		|| !ahead.unitPos.equals(unitPos) || !ahead.exactGoalPos.equals(exactGoalPos))
		return FALSE;
	if (ahead.fieldSlot >= 0)
	{
		CachedField &field = cache_[ahead.fieldSlot];
		// from many jobs at once, all with the same frame: written by the first, only read by the rest
		if (field.lastUsedFrame.load(std::memory_order_relaxed) != currentFrame)
			field.lastUsedFrame.store(currentFrame, std::memory_order_relaxed);
	}
	out = ahead.result;
	return TRUE;
}

FlowSampleResult FlowFieldEngine::sampleDirection(
	const Coord3D &unitPos,
	PathfindLayerEnum unitLayer,
	const Coord3D &exactGoalPos,
	int32_t anchorGoalX,
	int32_t anchorGoalY,
	PathfindLayerEnum goalLayer,
	FlowLocoClass locoClass,
	UnsignedInt currentFrame
)
{
	FlowSampleResult res;
	ICoord2D start;
	PathfindLayerEnum startLayer;
	if (sampleWithoutField(unitPos, unitLayer, exactGoalPos, anchorGoalX, anchorGoalY, goalLayer, locoClass, res, start, startLayer))
		return res;

	int32_t startNode = toNodeIndex(start.x, start.y, startLayer);
	Bool created = FALSE;
	/* A field this unit steers by that is gone (dropped by a building, or never built) is laid out here,
		 in the object walk, so the frame's walk shares kSampleWorkPerFrame clusters: the first build
		 always runs, and the units after it keep their last steering point until a later frame. */
	CachedField *field = findOrAllocateField(anchorGoalX, anchorGoalY, goalLayer, locoClass, currentFrame, created);
	if (!field)
		return res;
	if (field->integration[startNode] == kUnreachableCost && !field->fullMapComputed && frameWork_ >= kSampleWorkPerFrame)
	{
		res.deferred = TRUE;
		return res;
	}

	ensureStartCoveredInField(*field, start.x, start.y, startLayer);
	if (field->integration[startNode] == kUnreachableCost)
	{
		ICoord2D nearCell;
		if (findNearestPassableCell(start.x, start.y, LAYER_GROUND, locoClass, 2, nearCell))
		{
			start = nearCell;
			startLayer = LAYER_GROUND;
			startNode = cellIndex(start.x, start.y);
			if (field->integration[startNode] == kUnreachableCost && !field->fullMapComputed && frameWork_ >= kSampleWorkPerFrame)
			{
				res.deferred = TRUE;
				return res;
			}
			ensureStartCoveredInField(*field, start.x, start.y, startLayer);
		}
		if (field->integration[startNode] == kUnreachableCost)
			return res;
	}

	if (sampleField(field, unitPos, exactGoalPos, start, startLayer, res))
		return res;
	// a building shut the way just ahead: the whole field is laid out again now, and grown where the way round leaves it
	if (frameWork_ >= kSampleWorkPerFrame)
	{
		res.deferred = TRUE;
		return res;
	}
	scratchAllowedClusters_ = field->clusterComputed;
	clearComputedClusters(*field);
	runCorridorDijkstra(*field, scratchAllowedClusters_, FALSE);
	ensureStartCoveredInField(*field, start.x, start.y, startLayer, TRUE);
	if (field->integration[startNode] != kUnreachableCost)
		sampleField(field, unitPos, exactGoalPos, start, startLayer, res);
	return res;
}

Bool FlowFieldEngine::sampleField(
	const CachedField *field,
	const Coord3D &unitPos,
	const Coord3D &exactGoalPos,
	const ICoord2D &start,
	PathfindLayerEnum effLayer,
	FlowSampleResult &res
) const
{
	const int32_t anchorGoalX = field->goalX;
	const int32_t anchorGoalY = field->goalY;
	const PathfindLayerEnum goalLayer = field->goalLayer;
	const FlowLocoClass locoClass = field->locoClass;
	const int32_t ux = start.x;
	const int32_t uy = start.y;
	const int32_t startNode = toNodeIndex(ux, uy, effLayer);
	const Real dxGoal = exactGoalPos.x - unitPos.x;
	const Real dyGoal = exactGoalPos.y - unitPos.y;
	const Real distGoalSq = dxGoal * dxGoal + dyGoal * dyGoal;

	int32_t curX = ux;
	int32_t curY = uy;
	PathfindLayerEnum curLayer = effLayer;
	int32_t curNode = startNode;
	int32_t chainX[kLookaheadSteps];
	int32_t chainY[kLookaheadSteps];
	PathfindLayerEnum chainLayer[kLookaheadSteps];
	int32_t chainLen = 0;
	Bool hitGoal = FALSE;
	Bool endedOnLayerSwap = FALSE;
	const Bool groundMoved = field->groundMoved();

	for (int32_t s = 0; s < kLookaheadSteps; ++s)
	{
		const uint8_t d = field->direction[curNode];
		if (d == kDirGoal)
		{
			hitGoal = TRUE;
			break;
		}

		int32_t nx = curX;
		int32_t ny = curY;
		PathfindLayerEnum nLayer = curLayer;
		Bool swappedLayer = FALSE;

		if (d < kDirCount)
		{
			nx = curX + kDx[d];
			ny = curY + kDy[d];
		}
		else if (d >= kDirCount && d < kDirCount * 2)
		{
			const int32_t baseDir = d - kDirCount;
			nx = curX + kDx[baseDir];
			ny = curY + kDy[baseDir];
			if (curLayer == LAYER_GROUND)
			{
				const int8_t bSlot = inBounds(nx, ny) ? groundBridgeIndex_[cellIndex(nx, ny)] : -1;
				if (bSlot >= 0 && !bridges_[bSlot].destroyed)
					nLayer = bridges_[bSlot].layer;
			}
			else
			{
				nLayer = LAYER_GROUND;
			}
			swappedLayer = TRUE;
		}
		else if (d == kDirLayerSwapOnly)
		{
			if (curLayer == LAYER_GROUND)
			{
				const int8_t bSlot = groundBridgeIndex_[cellIndex(curX, curY)];
				if (bSlot >= 0 && !bridges_[bSlot].destroyed)
					nLayer = bridges_[bSlot].layer;
			}
			else
			{
				nLayer = LAYER_GROUND;
			}
			swappedLayer = TRUE;
		}

		const int32_t nextNode = toNodeIndex(nx, ny, nLayer);
		if (nextNode < 0)
			break;
		if (groundMoved && nLayer == LAYER_GROUND && !isGroundPassable(static_cast<uint8_t>(locoClass), nx, ny))
			return FALSE;

		curX = nx;
		curY = ny;
		curLayer = nLayer;
		curNode = nextNode;

		chainX[chainLen] = curX;
		chainY[chainLen] = curY;
		chainLayer[chainLen] = curLayer;
		++chainLen;

		/* Onto a deck the chain stops at its first cell.  Off one it goes on over the ground: the unit stays
			 on the deck until it has left it (Pathfinder::sampleFlowField), so a point at the deck's end
			 would hold it there for good. */
		if (swappedLayer && nLayer != LAYER_GROUND)
		{
			endedOnLayerSwap = TRUE;
			break;
		}
	}

	int32_t bestX = ux;
	int32_t bestY = uy;
	PathfindLayerEnum bestLayer = effLayer;
	if (chainLen > 0)
	{
		if (endedOnLayerSwap || effLayer != LAYER_GROUND)
		{
			bestX = chainX[chainLen - 1];
			bestY = chainY[chainLen - 1];
			bestLayer = chainLayer[chainLen - 1];
		}
		else
		{
			bestX = chainX[0];
			bestY = chainY[0];
			bestLayer = chainLayer[0];
			for (int32_t k = chainLen - 1; k >= 1; --k)
			{
				if (isGroundLineClear(static_cast<uint8_t>(locoClass), ux, uy, chainX[k], chainY[k]))
				{
					bestX = chainX[k];
					bestY = chainY[k];
					bestLayer = chainLayer[k];
					break;
				}
			}
		}
	}

	res.valid = TRUE;
	/* Onto a deck the layer is the steered-for cell's, so the unit climbs at the mouth.  Off one it is
		 the deck until the unit stands on the deck's last cell, where deck and ground meet: the
		 steered-for cell lies up to six on, and a unit put on the ground that early dropped under the
		 bridge over the river, or onto the shut ground under the deck short of the bank and rocked there
		 for good (todo 1144).  Kept past the last cell it cannot leave the deck at all. */
	const Bool offDeckFirstStep = chainLen == 0 || chainLayer[0] == LAYER_GROUND;
	res.layer = (effLayer != LAYER_GROUND && bestLayer == LAYER_GROUND && !offDeckFirstStep) ? effLayer : bestLayer;
	res.bendDist = 0.0f;
	res.bendCos = 1.0f;

	if (hitGoal && effLayer == goalLayer &&
		(effLayer != LAYER_GROUND || isGroundLineClear(static_cast<uint8_t>(locoClass), ux, uy, anchorGoalX, anchorGoalY)))
	{
		res.steerPos = exactGoalPos;
		res.distRemaining = sqrtf(distGoalSq);
		return TRUE;
	}

	if (effLayer == LAYER_GROUND && !endedOnLayerSwap)
	{
		Real dirX = 0.0f;
		Real dirY = 0.0f;
		const Real chX = static_cast<Real>(bestX - ux);
		const Real chY = static_cast<Real>(bestY - uy);
		const Real chLen = sqrtf(chX * chX + chY * chY);
		if (chLen > 0.01f)
		{
			dirX = chX / chLen;
			dirY = chY / chLen;
		}

		if (clearance_[locoClass][startNode] >= 10)
		{
			// the integration's central difference at a ground cell, a shut or unreached side reading as the cell
			auto slopeAt = [&](int32_t gx0, int32_t gy0, Real &outX, Real &outY)
			{
				const int32_t node = cellIndex(gx0, gy0);
				const int32_t cC = field->integration[node];
				const int32_t cL = (gx0 > 0 && isGroundPassable(static_cast<uint8_t>(locoClass), gx0 - 1, gy0) && field->integration[node - 1] < kUnreachableCost) ? field->integration[node - 1] : cC;
				const int32_t cR = (gx0 + 1 < width_ && isGroundPassable(static_cast<uint8_t>(locoClass), gx0 + 1, gy0) && field->integration[node + 1] < kUnreachableCost) ? field->integration[node + 1] : cC;
				const int32_t cU = (gy0 > 0 && isGroundPassable(static_cast<uint8_t>(locoClass), gx0, gy0 - 1) && field->integration[node - width_] < kUnreachableCost) ? field->integration[node - width_] : cC;
				const int32_t cD = (gy0 + 1 < height_ && isGroundPassable(static_cast<uint8_t>(locoClass), gx0, gy0 + 1) && field->integration[node + width_] < kUnreachableCost) ? field->integration[node + width_] : cC;
				outX = static_cast<Real>(cL - cR);
				outY = static_cast<Real>(cU - cD);
			};
			auto gradientAt = [&](int32_t gx0, int32_t gy0, Real &outX, Real &outY) -> Bool
			{
				Real gx, gy;
				slopeAt(gx0, gy0, gx, gy);
				const Real gLen = sqrtf(gx * gx + gy * gy);
				if (gLen <= 0.01f)
					return FALSE;
				outX = gx / gLen;
				outY = gy / gLen;
				return TRUE;
			};

			Real gdx = 0.0f;
			Real gdy = 0.0f;
			if (gradientAt(ux, uy, gdx, gdy))
			{
				Real aheadX = 0.0f;
				Real aheadY = 0.0f;
				if (chainLen >= kGradientAheadSteps
					&& field->integration[startNode] > static_cast<uint16_t>(kMedialFadeFull * kCardinalCost)
					&& gradientAt(chainX[kGradientAheadSteps - 1], chainY[kGradientAheadSteps - 1], aheadX, aheadY))
				{
					const Real sumX = gdx + aheadX;
					const Real sumY = gdy + aheadY;
					const Real sumLen = sqrtf(sumX * sumX + sumY * sumY);
					if (sumLen > 0.01f)
					{
						gdx = sumX / sumLen;
						gdy = sumY / sumLen;
					}
				}

				// the slope at a world point: the four cell centres round it weighted by nearness, a cell
				// that is shut or unreached left out
				auto blendedAt = [&](Real px, Real py, Real &outX, Real &outY) -> Bool
				{
					const Real fx = px / PATHFIND_CELL_SIZE_F - kCellHalfOffset;
					const Real fy = py / PATHFIND_CELL_SIZE_F - kCellHalfOffset;
					const int32_t x0 = REAL_TO_INT_FLOOR(fx);
					const int32_t y0 = REAL_TO_INT_FLOOR(fy);
					const Real tx = fx - static_cast<Real>(x0);
					const Real ty = fy - static_cast<Real>(y0);
					const int32_t cxs[4] = { x0, x0 + 1, x0, x0 + 1 };
					const int32_t cys[4] = { y0, y0, y0 + 1, y0 + 1 };
					const Real wts[4] = { (1.0f - tx) * (1.0f - ty), tx * (1.0f - ty), (1.0f - tx) * ty, tx * ty };
					Real sx = 0.0f;
					Real sy = 0.0f;
					for (int32_t k = 0; k < 4; ++k)
					{
						if (wts[k] <= 0.0f || !isGroundPassable(static_cast<uint8_t>(locoClass), cxs[k], cys[k])
							|| field->integration[cellIndex(cxs[k], cys[k])] >= kUnreachableCost)
							continue;
						Real kx, ky;
						slopeAt(cxs[k], cys[k], kx, ky);
						sx += wts[k] * kx;
						sy += wts[k] * ky;
					}
					const Real sLen = sqrtf(sx * sx + sy * sy);
					if (sLen <= 0.01f)
						return FALSE;
					outX = sx / sLen;
					outY = sy / sLen;
					return TRUE;
				};

				// follow that slope kStreamSteps cells and aim where it ends
				Real px = unitPos.x;
				Real py = unitPos.y;
				for (int32_t s = 0; s < kStreamSteps; ++s)
				{
					Real ax, ay;
					if (!blendedAt(px, py, ax, ay))
						break;
					const Real nx = px + ax * PATHFIND_CELL_SIZE_F;
					const Real ny = py + ay * PATHFIND_CELL_SIZE_F;
					if (!isGroundPassable(static_cast<uint8_t>(locoClass), REAL_TO_INT_FLOOR(nx / PATHFIND_CELL_SIZE_F), REAL_TO_INT_FLOOR(ny / PATHFIND_CELL_SIZE_F)))
						break;
					px = nx;
					py = ny;
				}
				const Real streamX = px - unitPos.x;
				const Real streamY = py - unitPos.y;
				const Real streamLen = sqrtf(streamX * streamX + streamY * streamY);
				if (streamLen > 0.01f && isGroundLineClear(static_cast<uint8_t>(locoClass), ux, uy,
						REAL_TO_INT_FLOOR(px / PATHFIND_CELL_SIZE_F), REAL_TO_INT_FLOOR(py / PATHFIND_CELL_SIZE_F)))
				{
					gdx = streamX / streamLen;
					gdy = streamY / streamLen;
				}

				if (chLen < 0.01f || (gdx * dirX + gdy * dirY) >= 0.5f)
				{
					dirX = gdx;
					dirY = gdy;
				}
			}
		}

		if (dirX != 0.0f || dirY != 0.0f)
		{
			const Real distRem = static_cast<Real>(field->integration[startNode]) * (PATHFIND_CELL_SIZE_F / static_cast<Real>(kCardinalCost));
			const Real kLookahead = PATHFIND_CELL_SIZE_F * 5.0f;
			Real baseX = unitPos.x + dirX * kLookahead;
			Real baseY = unitPos.y + dirY * kLookahead;
			int32_t bx = std::max<int32_t>(0, std::min<int32_t>(width_ - 1, REAL_TO_INT_FLOOR(baseX / PATHFIND_CELL_SIZE_F)));
			int32_t by = std::max<int32_t>(0, std::min<int32_t>(height_ - 1, REAL_TO_INT_FLOOR(baseY / PATHFIND_CELL_SIZE_F)));
			if (!isGroundPassable(static_cast<uint8_t>(locoClass), bx, by))
			{
				baseX = (static_cast<Real>(bestX) + kCellHalfOffset) * PATHFIND_CELL_SIZE_F;
				baseY = (static_cast<Real>(bestY) + kCellHalfOffset) * PATHFIND_CELL_SIZE_F;
			}

			Real candX = baseX;
			Real candY = baseY;

			if (distRem > PATHFIND_CELL_SIZE_F * 5.0f)
			{
				const Real perpX = -dirY;
				const Real perpY = dirX;
				static constexpr int32_t kWallProbe = 3;
				const Real kWallMargin = PATHFIND_CELL_SIZE_F * 2.5f;

				Real leftSpan = static_cast<Real>(kWallProbe + 1) * PATHFIND_CELL_SIZE_F;
				for (int32_t s = 1; s <= kWallProbe; ++s)
				{
					const int32_t cx = REAL_TO_INT_FLOOR((baseX + perpX * (static_cast<Real>(s) * PATHFIND_CELL_SIZE_F)) / PATHFIND_CELL_SIZE_F);
					const int32_t cy = REAL_TO_INT_FLOOR((baseY + perpY * (static_cast<Real>(s) * PATHFIND_CELL_SIZE_F)) / PATHFIND_CELL_SIZE_F);
					if (!isGroundPassable(static_cast<uint8_t>(locoClass), cx, cy))
					{
						leftSpan = static_cast<Real>(s - 1) * PATHFIND_CELL_SIZE_F;
						break;
					}
				}

				Real rightSpan = static_cast<Real>(kWallProbe + 1) * PATHFIND_CELL_SIZE_F;
				for (int32_t s = 1; s <= kWallProbe; ++s)
				{
					const int32_t cx = REAL_TO_INT_FLOOR((baseX - perpX * (static_cast<Real>(s) * PATHFIND_CELL_SIZE_F)) / PATHFIND_CELL_SIZE_F);
					const int32_t cy = REAL_TO_INT_FLOOR((baseY - perpY * (static_cast<Real>(s) * PATHFIND_CELL_SIZE_F)) / PATHFIND_CELL_SIZE_F);
					if (!isGroundPassable(static_cast<uint8_t>(locoClass), cx, cy))
					{
						rightSpan = static_cast<Real>(s - 1) * PATHFIND_CELL_SIZE_F;
						break;
					}
				}

				Real wallPush = 0.0f;
				if (leftSpan < kWallMargin && rightSpan >= kWallMargin)
					wallPush = -(kWallMargin - leftSpan);
				else if (rightSpan < kWallMargin && leftSpan >= kWallMargin)
					wallPush = (kWallMargin - rightSpan);

				if (wallPush != 0.0f)
				{
					const Real sx = baseX + perpX * wallPush;
					const Real sy = baseY + perpY * wallPush;
					const int32_t sgx = std::max<int32_t>(0, std::min<int32_t>(width_ - 1, REAL_TO_INT_FLOOR(sx / PATHFIND_CELL_SIZE_F)));
					const int32_t sgy = std::max<int32_t>(0, std::min<int32_t>(height_ - 1, REAL_TO_INT_FLOOR(sy / PATHFIND_CELL_SIZE_F)));
					if (isGroundLineClear(static_cast<uint8_t>(locoClass), ux, uy, sgx, sgy))
					{
						candX = sx;
						candY = sy;
					}
				}
			}

			const int32_t cgx = std::max<int32_t>(0, std::min<int32_t>(width_ - 1, REAL_TO_INT_FLOOR(candX / PATHFIND_CELL_SIZE_F)));
			const int32_t cgy = std::max<int32_t>(0, std::min<int32_t>(height_ - 1, REAL_TO_INT_FLOOR(candY / PATHFIND_CELL_SIZE_F)));
			if (isGroundLineClear(static_cast<uint8_t>(locoClass), ux, uy, cgx, cgy))
			{
				res.steerPos.x = candX;
				res.steerPos.y = candY;
				res.steerPos.z = TheTerrainLogic ? TheTerrainLogic->getLayerHeight(candX, candY, LAYER_GROUND) : 0.0f;
				res.distRemaining = distRem;
				return TRUE;
			}
		}
	}

	res.steerPos.x = (static_cast<Real>(bestX) + kCellHalfOffset) * PATHFIND_CELL_SIZE_F;
	res.steerPos.y = (static_cast<Real>(bestY) + kCellHalfOffset) * PATHFIND_CELL_SIZE_F;
	res.steerPos.z = TheTerrainLogic ? TheTerrainLogic->getLayerHeight(res.steerPos.x, res.steerPos.y, bestLayer) : 0.0f;
	res.distRemaining = static_cast<Real>(field->integration[startNode]) * (PATHFIND_CELL_SIZE_F / static_cast<Real>(kCardinalCost));
	return TRUE;
}

Bool FlowFieldEngine::collectDebugArrows(
	int32_t minX,
	int32_t minY,
	int32_t maxX,
	int32_t maxY,
	int32_t stride,
	std::vector<FlowDebugArrow> &outArrows,
	Real &outGoalX,
	Real &outGoalY
) const
{
	outArrows.clear();
	if (!ready_ || stride < 1)
		return FALSE;

	const CachedField *bestField = nullptr;
	UnsignedInt bestFrame = 0;
	for (int32_t i = 0; i < kMaxCachedFields; ++i)
	{
		const CachedField &cf = cache_[i];
		if (!cf.inUse)
			continue;
		if (!bestField || cf.lastUsedFrame >= bestFrame)
		{
			bestField = &cf;
			bestFrame = cf.lastUsedFrame;
		}
	}
	if (!bestField)
		return FALSE;

	outGoalX = (static_cast<Real>(bestField->goalX) + kCellHalfOffset) * PATHFIND_CELL_SIZE_F;
	outGoalY = (static_cast<Real>(bestField->goalY) + kCellHalfOffset) * PATHFIND_CELL_SIZE_F;

	const uint8_t loco = static_cast<uint8_t>(bestField->locoClass);
	const int32_t x0 = std::max<int32_t>(0, minX);
	const int32_t y0 = std::max<int32_t>(0, minY);
	const int32_t x1 = std::min<int32_t>(width_ - 1, maxX);
	const int32_t y1 = std::min<int32_t>(height_ - 1, maxY);

	for (int32_t y = y0; y <= y1; y += stride)
	{
		for (int32_t x = x0; x <= x1; x += stride)
		{
			if (!isGroundPassable(loco, x, y))
				continue;
			const int32_t idx = cellIndex(x, y);
			const uint16_t cC = bestField->integration[idx];
			if (cC == kUnreachableCost)
				continue;

			Real dirX = 0.0f;
			Real dirY = 0.0f;
			const uint8_t d = bestField->direction[idx];
			if (d < kDirCount)
			{
				dirX = static_cast<Real>(kDx[d]);
				dirY = static_cast<Real>(kDy[d]);
				const Real dLen = sqrtf(dirX * dirX + dirY * dirY);
				if (dLen > 0.01f)
				{
					dirX /= dLen;
					dirY /= dLen;
				}
			}

			if (clearance_[loco][idx] >= 10)
			{
				const int32_t cL = (x > 0 && isGroundPassable(loco, x - 1, y) && bestField->integration[idx - 1] < kUnreachableCost) ? bestField->integration[idx - 1] : cC;
				const int32_t cR = (x + 1 < width_ && isGroundPassable(loco, x + 1, y) && bestField->integration[idx + 1] < kUnreachableCost) ? bestField->integration[idx + 1] : cC;
				const int32_t cU = (y > 0 && isGroundPassable(loco, x, y - 1) && bestField->integration[idx - width_] < kUnreachableCost) ? bestField->integration[idx - width_] : cC;
				const int32_t cD = (y + 1 < height_ && isGroundPassable(loco, x, y + 1) && bestField->integration[idx + width_] < kUnreachableCost) ? bestField->integration[idx + width_] : cC;
				const Real gx = static_cast<Real>(cL - cR);
				const Real gy = static_cast<Real>(cU - cD);
				const Real gLen = sqrtf(gx * gx + gy * gy);
				if (gLen > 0.01f)
				{
					const Real gdx = gx / gLen;
					const Real gdy = gy / gLen;
					if ((dirX == 0.0f && dirY == 0.0f) || (gdx * dirX + gdy * dirY) >= 0.5f)
					{
						dirX = gdx;
						dirY = gdy;
					}
				}
			}

			if (dirX == 0.0f && dirY == 0.0f)
				continue;

			FlowDebugArrow arrow;
			arrow.worldX = (static_cast<Real>(x) + kCellHalfOffset) * PATHFIND_CELL_SIZE_F;
			arrow.worldY = (static_cast<Real>(y) + kCellHalfOffset) * PATHFIND_CELL_SIZE_F;
			arrow.dirX = dirX;
			arrow.dirY = dirY;
			arrow.density = congestion_.empty() ? 0 : congestion_[idx];
			outArrows.push_back(arrow);
		}
	}

	return TRUE;
}
