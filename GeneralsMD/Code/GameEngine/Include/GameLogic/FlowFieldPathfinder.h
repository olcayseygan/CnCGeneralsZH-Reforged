#pragma once

#ifndef _FLOW_FIELD_PATHFINDER_H_
#define _FLOW_FIELD_PATHFINDER_H_

#include "Common/GameType.h"
#include "GameLogic/LocomotorSet.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <vector>

class PathfindCell;
class PathfindLayer;
class Object;

enum FlowLocoClass : uint8_t
{
	FLOW_LOCO_INFANTRY      = 0,
	FLOW_LOCO_VEHICLE       = 1,
	FLOW_LOCO_HEAVY_CRUSHER = 2,
	FLOW_LOCO_AMPHIBIOUS    = 3,
	FLOW_LOCO_CLASS_COUNT   = 4
};

struct FlowGridRect
{
	int32_t minX;
	int32_t minY;
	int32_t maxX;
	int32_t maxY;
};

struct FlowSampleResult
{
	Bool              valid;
	Bool              deferred;	///< its field waits for a later frame's build budget
	Bool              atGoal;
	Coord3D           steerPos;
	Real              distRemaining;
	Real              bendDist;
	Real              bendCos;
	PathfindLayerEnum layer;
};

/** A sample worked out before it is asked for, with all it was worked out from but the goal's field, whose
	anchor and locomotor class are its path's own. */
struct FlowSampleAhead
{
	Bool              ready = FALSE;
	Coord3D           unitPos;
	PathfindLayerEnum unitLayer;
	Coord3D           exactGoalPos;
	uint32_t          topologyEpoch;
	int32_t           fieldSlot;	///< -1 when the unit never got as far as asking a field
	uint32_t          fieldRevision;
	FlowSampleResult  result;
};

struct FlowBridgeDesc
{
	PathfindLayerEnum layer;
	int32_t           x0;
	int32_t           y0;
	int32_t           width;
	int32_t           height;
	Bool              destroyed;
	ICoord2D          startCell;
	ICoord2D          endCell;
	std::vector<uint8_t> passable;
};

class FlowFieldEngine
{
public:
	static void dropPortalsOutOfReach(std::vector<int32_t> &portals, int32_t mapWidth,
		const ICoord2D &startCell, const ICoord2D &endCell, const std::function<Bool(int32_t)> &isInReach);

	static constexpr int32_t  kClusterSize       = 16;
	static constexpr int32_t  kMaxPortalSpan     = 6;
	static constexpr int32_t  kMaxClusterNodes   = 64;
	static constexpr int32_t  kClusterWaysBatch  = 64;	///< clusters searched in one fork (layClusterWays)
	static constexpr uint16_t kUnreachableCost   = 0xFFFF;
	static constexpr uint16_t kMaxValidCost      = 0xFFFE;
	static constexpr uint16_t kCardinalCost      = 10;
	static constexpr uint16_t kDiagonalCost      = 14;
	static constexpr uint8_t  kBlockedCost       = 255;
	static constexpr uint8_t  kDirGoal           = 255;
	static constexpr uint8_t  kDirLayerSwapOnly  = 16;
	static constexpr int32_t  kMaxCachedFields   = 128;
	static constexpr int32_t  kBucketCount       = 256;
	static constexpr int32_t  kSnapBlockMask     = ~7;
	static constexpr int32_t  kSnapBlockHalf     = 4;
	static constexpr int32_t  kLookaheadSteps    = 6;
	static constexpr uint8_t  kMaxCongestion     = 140;
	static constexpr uint8_t  kCongestionAdd     = 35;
	static constexpr uint8_t  kCongestionDecay   = 12;
	static constexpr UnsignedInt kCongestionDecayInterval   = 15;
	static constexpr UnsignedInt kCongestionRefreshInterval = 15;
	/* Field work is counted in clusters a build lays out (Dijkstra, the smoothing passes and the
		 directions over 256 cells each), never in time, so every machine stops on the same field. */
	static constexpr uint32_t kQueueWorkPerFrame   = 64;
	static constexpr uint32_t kRefreshWorkPerFrame = 64;
	static constexpr uint32_t kSampleWorkPerFrame  = 64;
	/// clusters a worker lays out in a tick with room to spare: a background refresh is due once for each this many
	static constexpr uint32_t kBackgroundWorkPerFrame = 256;

	FlowFieldEngine();
	~FlowFieldEngine();

	void reset();
	void initFromMap(
		PathfindCell **map,
		PathfindLayer layers[],
		const IRegion2D &extent,
		const UnsignedByte *clearance
	);
	void initBlankForTest(int32_t width, int32_t height);
	void setTestCellCost(uint8_t locoClass, int32_t x, int32_t y, uint8_t cost, uint8_t clearance);
	void setTestRoad(int32_t x, int32_t y, Bool road);
	void addTestBridge(const FlowBridgeDesc &bridge);
	uint32_t countStrandedCellsForTest(int32_t anchorX, int32_t anchorY, FlowLocoClass locoClass) const;	///< reached ground and deck cells with no way down but the goal
	void finalizeTestMap();

	void onDirtyRegion(
		PathfindCell **map,
		PathfindLayer layers[],
		const IRegion2D &dirtyBounds,
		const UnsignedByte *clearance
	);
	/// between the two, onDirtyRegion only gathers its bounds, and the end applies them once: a footprint taken out
	/// and put back (a structure finished, a building turned to rubble) rebuilt the ground's graph twice
	void beginDirtyBatch();
	void endDirtyBatch();
	void onBridgeStateChanged(PathfindLayerEnum layer, Bool repaired, PathfindLayer layers[]);
	void onTestDirtyRegion(const FlowGridRect &dirty);
	void noteCongestion(const Coord3D &worldPos);
	void updateCongestion(UnsignedInt currentFrame);
	void refreshStaleFields(UnsignedInt currentFrame);
	uint32_t getFrameWork() const { return frameWork_; }
	uint32_t getFieldRefreshes() const { return fieldRefreshes_; }
	uint32_t getFullMapBuilds() const { return fullMapBuilds_; }
	uint32_t getTotalWork() const { return totalWork_; }

	static FlowLocoClass classifyUnit(const Object *obj, const LocomotorSet &locomotorSet);

	Bool ensureReachable(
		int32_t startX,
		int32_t startY,
		PathfindLayerEnum startLayer,
		int32_t goalX,
		int32_t goalY,
		PathfindLayerEnum goalLayer,
		FlowLocoClass locoClass,
		UnsignedInt currentFrame,
		ICoord2D *outAnchorGoal
	);

	Bool findNearestPassableCell(
		int32_t targetX,
		int32_t targetY,
		PathfindLayerEnum targetLayer,
		FlowLocoClass locoClass,
		int32_t maxRadius,
		ICoord2D &outCell,
		const ICoord2D *toward = nullptr
	) const;

	Real estimateWalkDistance(FlowLocoClass loco, const Coord3D &from, const Coord3D &to);

	FlowSampleResult sampleDirection(
		const Coord3D &unitPos,
		PathfindLayerEnum unitLayer,
		const Coord3D &exactGoalPos,
		int32_t anchorGoalX,
		int32_t anchorGoalY,
		PathfindLayerEnum goalLayer,
		FlowLocoClass locoClass,
		UnsignedInt currentFrame
	);

	/// sampleDirection for a job, writing ahead alone: not ready when the field would have to be built or grown
	void sampleAhead(
		const Coord3D &unitPos,
		PathfindLayerEnum unitLayer,
		const Coord3D &exactGoalPos,
		int32_t anchorGoalX,
		int32_t anchorGoalY,
		PathfindLayerEnum goalLayer,
		FlowLocoClass locoClass,
		FlowSampleAhead &ahead
	) const;
	/// the ground and the field ahead was worked out from are as they were
	Bool sampleStands(const FlowSampleAhead &ahead) const;
	/// TRUE with what sampleDirection would answer now, when nothing ahead was worked out from has changed; ahead is spent
	Bool takeSampleAhead(
		FlowSampleAhead &ahead,
		const Coord3D &unitPos,
		PathfindLayerEnum unitLayer,
		const Coord3D &exactGoalPos,
		UnsignedInt currentFrame,
		FlowSampleResult &out
	);

	Bool isReady() const { return ready_; }
	int32_t getWidth() const { return width_; }
	int32_t getHeight() const { return height_; }
	uint32_t getTopologyEpoch() const { return topologyEpoch_; }
	uint32_t getCacheHits() const { return cacheHits_; }
	uint32_t getCacheMisses() const { return cacheMisses_; }
	uint32_t getFieldExpansions() const { return fieldExpansions_; }

	struct FlowDebugArrow
	{
		Real worldX;
		Real worldY;
		Real dirX;
		Real dirY;
		uint8_t density;
	};

	static const FlowFieldEngine *getActiveDebugInstance();
	Bool collectDebugArrows(
		int32_t minX,
		int32_t minY,
		int32_t maxX,
		int32_t maxY,
		int32_t stride,
		std::vector<FlowDebugArrow> &outArrows,
		Real &outGoalX,
		Real &outGoalY
	) const;

private:
	struct AbstractEdge
	{
		int32_t  targetNode;
		uint16_t cost;
		uint8_t  minClearance;
		uint8_t  isInterCluster;
	};

	struct AbstractNode
	{
		int32_t  x;
		int32_t  y;
		uint16_t clusterId;
		uint8_t  clearance;
		uint8_t  active;
		std::vector<AbstractEdge> edges;
	};

	struct PortalSpan
	{
		int32_t nodeA;
		int32_t nodeB;
		uint8_t width;
	};

	struct Border
	{
		std::vector<PortalSpan> portals;
		uint8_t dirty;
	};

	struct HpaLayer
	{
		std::vector<AbstractNode> nodes;
		std::vector<int32_t>      freeNodeIds;
		std::vector<Border>       hBorders;
		std::vector<Border>       vBorders;
		std::vector<uint8_t>      clusterDirty;
	};

	/// the cheapest way between two border nodes of one cluster, which from and to index in ClusterWays::nodes
	struct ClusterWay
	{
		uint8_t  from;
		uint8_t  to;
		uint8_t  minClearance;
		uint16_t cost;
	};

	/// one cluster whose nodes are joined up again, searched beside the others of its batch
	struct ClusterWays
	{
		uint8_t loco;
		int32_t cx;
		int32_t cy;
		int32_t nodeCount;
		int32_t wayCount;
		std::array<int32_t, kMaxClusterNodes> nodes;
		std::array<ClusterWay, kMaxClusterNodes * (kMaxClusterNodes - 1) / 2> ways;
	};

	struct BridgeData
	{
		PathfindLayerEnum layer;
		int32_t           x0;
		int32_t           y0;
		int32_t           width;
		int32_t           height;
		int32_t           nodeBase;
		Bool              destroyed;
		ICoord2D          startCell;
		ICoord2D          endCell;
		std::vector<uint8_t> passable;
		std::vector<int32_t> groundPortals;
	};

	struct CachedField
	{
		Bool              inUse;
		int32_t           goalX;
		int32_t           goalY;
		PathfindLayerEnum goalLayer;
		FlowLocoClass     locoClass;
		uint32_t          topologyEpoch;
		std::atomic<UnsignedInt> lastUsedFrame;	///< takeSampleAhead stamps it from jobs
		FlowGridRect      activeBounds;
		Bool              fullMapComputed;
		Bool              stale;	///< density changed under it: still steered by, rebuilt in turn
		uint32_t          groundEpoch;	///< topologyEpoch_ when the ground it covers last changed
		uint32_t          layoutEpoch;	///< topologyEpoch_ its cells were laid out at
		uint32_t          clusterCount;	///< clusters its last build laid out, what rebuilding it costs
		uint32_t          revision = 0;	///< counts every time its cells were written, over all the goals the slot has held
		std::vector<uint8_t>  clusterComputed;
		std::vector<uint16_t> integration;
		std::vector<uint8_t>  direction;

		/// a building went up or came down on it since: steered by until it is laid out again, before any stale one
		Bool groundMoved() const { return groundEpoch > layoutEpoch; }
	};

	/// what laying a field out works in, apart from the field
	struct BuildScratch
	{
		std::array<std::vector<int32_t>, kBucketCount> buckets;
		std::vector<uint64_t> seamSeeds;	///< a seam expansion's old edge cells, cost in the high half, node in the low
		std::vector<uint8_t>  seamClusters;	///< per cluster: its directions are laid out again after a seam expansion
		std::vector<uint32_t> smoothCells;
		std::vector<uint8_t>  smoothOpen;	///< per ground cell: 1 while it is in this smoothing, else 0
		std::vector<int32_t>  liftQueue;

		void clear();
		void reserve(int32_t groundCells);	///< room for a field of ordinary size, for a job, which may not allocate
	};

	/** The stale field being laid out again beside the tick (JobSystem::runInBackground), from the ground and
		 the density as they were when it began. The old layout is steered by until dueFrame, which is settled at
		 the start, so every machine changes over on the same tick however long the work took. */
	struct BackgroundRefresh
	{
		Bool                 running = FALSE;
		int32_t              slot = -1;
		uint32_t             revision = 0;	///< the field's at the start: written since, the new layout is thrown away
		UnsignedInt          dueFrame = 0;
		CachedField          layout;
		Bool                 wholeMap = FALSE;
		std::vector<uint8_t> clusters;
		std::vector<uint8_t> congestion;
		BuildScratch         scratch;
	};

	int32_t  width_;
	int32_t  height_;
	int32_t  groundCellCount_;
	int32_t  totalNodeCount_;
	int32_t  clustersX_;
	int32_t  clustersY_;
	int32_t  totalClusters_;
	Bool     ready_;
	int32_t  dirtyBatchDepth_;
	Bool     dirtyBatchPending_;
	IRegion2D dirtyBatchBounds_;
	PathfindCell **dirtyBatchMap_;
	const UnsignedByte *dirtyBatchClearance_;
	uint32_t topologyEpoch_;
	uint32_t cacheHits_;	///< asks answered by a kept field, the samples taken ahead (takeSampleAhead) left out
	uint32_t cacheMisses_;
	uint32_t fieldExpansions_;
	uint32_t fieldRefreshes_;
	uint32_t fullMapBuilds_;
	uint32_t totalWork_;
	uint32_t frameWork_;		///< clusters built since updateCongestion opened the frame's queue
	uint32_t refreshCredit_;	///< clusters refreshStaleFields may still spend
	int32_t  refreshCursor_;
	int32_t  groundCursor_;	///< the slot beginGroundRefresh looks at first

	std::array<std::vector<uint8_t>, FLOW_LOCO_CLASS_COUNT> cost_;
	std::array<std::vector<uint8_t>, FLOW_LOCO_CLASS_COUNT> clearance_;
	std::array<std::vector<uint8_t>, FLOW_LOCO_CLASS_COUNT> medial_;	///< rebuildMedial: the charge off the middle of open ground
	std::vector<uint8_t>    road_;	///< per ground cell: 1 where PathfindCell::isRoad, a cheaper step for every class but infantry
	std::vector<BridgeData> bridges_;
	std::vector<int8_t>     groundBridgeIndex_;
	std::vector<uint8_t>    groundNearBridge_;
	std::vector<int8_t>     groundBridgePortal_;
	std::vector<uint8_t>    congestion_;
	std::vector<int32_t>    activeCongestionCells_;
	Bool                    congestionDirty_;
	FlowGridRect            congestionDirtyBounds_;
	UnsignedInt             lastCongestionDecayFrame_;
	UnsignedInt             lastCongestionRefreshFrame_;
	std::array<HpaLayer, FLOW_LOCO_CLASS_COUNT> hpaLayers_;
	std::vector<ClusterWays> clusterWays_;	///< the clusters queued for the next fork, the first clusterWaysCount_ of them
	int32_t                  clusterWaysCount_ = 0;
	std::array<CachedField, kMaxCachedFields>   cache_;

	BackgroundRefresh     refresh_;
	BuildScratch          scratch_;
	std::vector<uint8_t>  scratchAllowedClusters_;
	std::vector<uint32_t> scratchAstarG_;
	std::vector<uint32_t> scratchAstarStamp_;
	std::vector<int32_t>  scratchAstarParent_;
	uint32_t              astarStamp_;

	inline int32_t cellIndex(int32_t x, int32_t y) const { return y * width_ + x; }
	inline int32_t clusterIndex(int32_t cx, int32_t cy) const { return cy * clustersX_ + cx; }
	inline int32_t hBorderIndex(int32_t cx, int32_t cy) const { return cy * clustersX_ + cx; }
	inline int32_t vBorderIndex(int32_t cx, int32_t cy) const { return cy * (clustersX_ - 1) + cx; }

	Bool inBounds(int32_t x, int32_t y) const
	{
		return x >= 0 && x < width_ && y >= 0 && y < height_;
	}

	FlowGridRect clampRect(const FlowGridRect &r) const;
	static uint8_t requiredClearance(uint8_t loco);
	uint16_t computeStepCost(uint8_t loco, int32_t x, int32_t y, Bool diagonal, const uint8_t *congestionRow) const;	///< congestionRow NULL: the ground alone
	Bool isGroundPassable(uint8_t loco, int32_t x, int32_t y) const;
	Bool isGroundLineClear(uint8_t loco, int32_t x0, int32_t y0, int32_t x1, int32_t y1) const;
	int32_t toNodeIndex(int32_t x, int32_t y, PathfindLayerEnum layer) const;
	void fromNodeIndex(int32_t nodeIdx, int32_t &outX, int32_t &outY, PathfindLayerEnum &outLayer, int32_t &outBridgeSlot) const;
	int32_t findBridgeSlot(PathfindLayerEnum layer) const;

	Bool syncCellsFromMap(	///< TRUE when a cell's cost, clearance or road changed
		PathfindCell **map,
		const FlowGridRect &rect,
		const UnsignedByte *clearance
	);
	void applyDirtyRegion(PathfindCell **map, const IRegion2D &dirtyBounds, const UnsignedByte *clearance);
	void rebuildBridgeLookup();
	void rebuildMedial(const FlowGridRect &rect);
	void buildFullHpaGraph();
	void updateHpaInDirtyRect(const FlowGridRect &dirty);
	void updateHpaLayerInRegion(uint8_t loco, int32_t minCx, int32_t minCy, int32_t maxCx, int32_t maxCy);
	int32_t allocateHpaNode(HpaLayer &layer, int32_t x, int32_t y, uint16_t clusterId, uint8_t clr);
	void releaseHpaNode(HpaLayer &layer, int32_t nodeId);
	void rebuildBorderPortals(HpaLayer &layer, uint8_t loco, int32_t cx, int32_t cy, Bool horizontal);
	void emitPortalsForSpan(
		HpaLayer &layer,
		int32_t cx,
		int32_t cy,
		Bool horizontal,
		int32_t fixedA,
		int32_t fixedB,
		int32_t spanStart,
		int32_t spanEnd,
		uint8_t loco
	);
	void queueClusterWays(uint8_t loco, int32_t cx, int32_t cy);
	void layClusterWays();
	void findClusterWays(ClusterWays &work) const;	///< a job: reads the ground and the nodes, writes work alone
	static void findClusterWaysJob(Int index, void *engine);

	Bool findClusterCorridor(
		uint8_t loco,
		int32_t startCx,
		int32_t startCy,
		int32_t goalCx,
		int32_t goalCy,
		std::vector<uint8_t> &outAllowedClusters,
		int32_t *outFirstNode = nullptr,
		int32_t *outLastNode = nullptr,
		Bool searchNearToo = FALSE	///< search the graph for a start by the goal as well, not only take the clusters about the two
	);

	/// sampleDirection up to the field: TRUE when res needs none, else the cell the unit enters it by
	Bool sampleWithoutField(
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
	) const;
	/// and from there on, for a start the field has reached.  FALSE when the ground just ahead has shut since the
	/// field was laid out: it needs a new layout before this unit can go by it
	Bool sampleField(
		const CachedField *field,
		const Coord3D &unitPos,
		const Coord3D &exactGoalPos,
		const ICoord2D &start,
		PathfindLayerEnum effLayer,
		FlowSampleResult &res
	) const;
	int32_t findField(int32_t goalX, int32_t goalY, PathfindLayerEnum goalLayer, FlowLocoClass loco) const;	///< its slot, or -1

	ICoord2D quantizeGoalCell(int32_t goalX, int32_t goalY, PathfindLayerEnum goalLayer, FlowLocoClass loco) const;
	CachedField *findOrAllocateField(
		int32_t goalX,
		int32_t goalY,
		PathfindLayerEnum goalLayer,
		FlowLocoClass loco,
		UnsignedInt currentFrame,
		Bool &outCreated
	);
	void invalidateIntersectingFields(const FlowGridRect &dirty);
	void noteGroundMoved(const FlowGridRect &dirty);
	void markIntersectingFieldsStale(const FlowGridRect &dirty);
	Bool beginGroundRefresh(UnsignedInt currentFrame);	///< TRUE when a field in use whose ground moved is being laid out again
	Bool fieldTouches(const CachedField &cf, const FlowGridRect &dirty) const;
	void beginRefresh(int32_t slot, UnsignedInt currentFrame);
	void takeRefresh();	///< the new layout into its field, unless that was written or given away meanwhile
	static void refreshJob(Int index, void *context);	///< JobFunc over the engine
	void invalidateAllFields();
	/// the anchor a goal's path takes: its own, or that of a field already in use beside it once those run short
	ICoord2D chooseAnchor(int32_t goalX, int32_t goalY, PathfindLayerEnum goalLayer, FlowLocoClass loco, UnsignedInt currentFrame) const;
	void clearComputedClusters(CachedField &field) const;

	void ensureStartCoveredInField(
		CachedField &field,
		int32_t startX,
		int32_t startY,
		PathfindLayerEnum startLayer,
		Bool searchNearToo = FALSE	///< findClusterCorridor's
	);
	/** growFromSeam: allowedClusters are new to a laid out field, and only they are searched, from the old
		 field's edge at its costs as they stand; nothing the field already holds is written. */
	void runCorridorDijkstra(
		CachedField &field,
		const std::vector<uint8_t> &allowedClusters,
		Bool unrestrictedFallback,
		Bool growFromSeam = FALSE
	);
	/// runCorridorDijkstra's work, writing field and scratch alone; the clusters it laid out
	uint32_t layOutCorridor(
		CachedField &field,
		const std::vector<uint8_t> &allowedClusters,
		Bool unrestrictedFallback,
		Bool growFromSeam,
		const std::vector<uint8_t> &congestion,
		BuildScratch &scratch
	) const;
	Bool clusterHasBridgePortal(int32_t cx, int32_t cy) const;
	void buildDirectionsForClusters(
		CachedField &field,
		const std::vector<uint8_t> &clustersToUpdate,
		Bool allClusters
	) const;
	void smoothPotentialField(
		CachedField &field,
		const std::vector<uint8_t> &clustersToUpdate,
		Bool allClusters,
		BuildScratch &scratch
	) const;
	void liftBridgeHollows(CachedField &field, BuildScratch &scratch) const;	///< no portal or deck cell under all it steps to
};

#endif
