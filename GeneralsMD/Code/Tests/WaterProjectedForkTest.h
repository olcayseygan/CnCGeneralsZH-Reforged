#pragma once

// Included at the end of test_water_grid.cpp.

#include "Common/JobSystem.h"
#include "Platform/WaterTerrainCulling.h"
#include "Platform/WaterWaveCage.h"
#include "Platform/WaterWaveCageMesh.h"
#include "WaterTerrainCullingReference.h"
#include "WaterWaveCageMeshReference.h"
#include <atomic>

namespace WaterProjectedForkTest
{
struct Fork
{
    std::atomic<size_t> *items;
    template<class Body> void operator()(size_t count, size_t grain, const Body &body) const
    {
        *items += count;
        auto run = [&](Int i) { body(size_t(i)); };
        JobSystem::parallel_for(Int(count), Int(grain),
            [](Int i, void *context) { (*static_cast<decltype(run) *>(context))(i); }, &run);
    }
};

struct Scene
{
    static const int Side = 120;
    std::vector<uint8_t> heights, support;
    Scene() : heights(Side * Side, 8), support(Side * Side, 0)
    {
        for (int y = 0; y < Side; ++y)
            for (int x = 0; x < Side; ++x)
            {
                if (x > 70 + (y / 9) % 3)
                    heights[y * Side + x] = uint8_t(std::min(120, 20 + (x - 70) * 2));
                if (x > 62)
                    support[y * Side + x] = 255;
            }
    }
};

const float Level = 12;

inline WaterProjectedMesh::Projection View(double cx, double cy, double zoom)
{
    WaterProjectedMesh::Projection p = testWaterProjection();
    const double m[9] = {zoom / 400, 0, -zoom * cx / 400, 0, zoom * .8 / 400, -zoom * .8 * cy / 400,
        0, .5 / 400, 1 - .5 * cy / 400};
    for (int i = 0; i < 9; ++i) p.matrix[i] = m[i];
    p.depth = {0, 1, 500 - cy};
    p.nearDistance = 1;
    p.farDistance = 5000;
    p.Prepare();
    return p;
}

template<class Run> inline void Pipeline(const Scene &scene, WaterProjectedMesh::Mesh &mesh,
    WaterTerrainCulling::WetNodeCache &terrain, const Run &run)
{
    const auto depth = [&](const WaterProjectedMesh::Point &p) {
        return Level - WaterWaveCage::Height(scene.heights.data(), Scene::Side, Scene::Side, 10, 10, .625f, float(p.x), float(p.y));
    };
    const auto supported = [&](const WaterProjectedMesh::Point &p) {
        return WaterSurfaceModel::SampleOffshore(scene.support.data(), Scene::Side, Scene::Side,
            float(p.x) / 10 + 10, float(p.y) / 10 + 10, 10).height > 0.0f;
    };
    CHECK(WaterTerrainCulling::CullDryTriangles(mesh, scene.heights.data(), Scene::Side, Scene::Side, 10, 10, .625,
        Level, 3, 8, &terrain, run));
    CHECK(WaterWaveCageMesh::ClipRestWaterline(mesh, depth, supported, 65535, run));
    CHECK(WaterTerrainCulling::CompactVertices(mesh));
}

inline void Frozen(const Scene &scene, WaterProjectedMesh::Mesh &mesh)
{
    const auto depth = [&](const WaterProjectedMesh::Point &p) {
        return Level - WaterWaveCage::Height(scene.heights.data(), Scene::Side, Scene::Side, 10, 10, .625f, float(p.x), float(p.y));
    };
    const auto supported = [&](const WaterProjectedMesh::Point &p) {
        return WaterSurfaceModel::SampleOffshore(scene.support.data(), Scene::Side, Scene::Side,
            float(p.x) / 10 + 10, float(p.y) / 10 + 10, 10).height > 0.0f;
    };
    CHECK(WaterTerrainCullingFrozenReference::CullDryTriangles(mesh, scene.heights.data(), Scene::Side, Scene::Side,
        10, 10, .625, Level, 3, 8));
    CHECK(WaterWaveCageMeshFrozenReference::ClipRestWaterline(mesh, depth, supported));
    CHECK(WaterTerrainCullingFrozenReference::CompactVertices(mesh));
}
}

TEST(water_projected_forked_mesh_matches_the_serial_path_still_moved_and_zoomed)
{
    using namespace WaterProjectedForkTest;
    using namespace WaterProjectedMesh;
    const Scene scene;
    const Point corners[4] = {{-50, -50}, {950, -50}, {950, 950}, {-50, 950}};
    std::vector<BoundaryKnot> knots;
    for (int edge = 0; edge < 4; ++edge)
    {
        Point a = corners[edge], b = corners[(edge + 1) % 4];
        if (a.x > b.x || (a.x == b.x && a.y > b.y)) std::swap(a, b);
        for (int i = 0; i <= 32; ++i)
            knots.push_back({{a.x + (b.x - a.x) * i / 32, a.y + (b.y - a.y) * i / 32}, edge, i, i / 32.0});
    }
    const double cameras[][3] = {{450, 300, 1}, {450, 300, 1}, {450.75, 300.5, 1}, {620, 520, 1}, {620, 520, 2.3}, {100, 80, .8}};
    JobSystem::init(7);
    WaterProjectedMeshCache::Cache topology;
    WaterTerrainCulling::WetNodeCache terrain, serialTerrain;
    std::atomic<size_t> items{0};
    const Fork fork = {&items};
    for (const auto &camera : cameras)
    {
        const Projection projection = View(camera[0], camera[1], camera[2]);
        Mesh expected, actual, serial;
        CHECK(Build(corners, projection, {96, 64}, expected, 60000, knots, false));
        CHECK(topology.Build(corners, projection, {96, 64}, actual, 60000, knots, nullptr, fork));
        CHECK(projectedCacheSameMesh(actual, expected));
        serial = actual;
        Frozen(scene, expected);
        Pipeline(scene, actual, terrain, fork);
        Pipeline(scene, serial, serialTerrain, WaterParallel::Serial());
        CHECK(!expected.indices.empty());
        CHECK(projectedCacheSameMesh(actual, expected));
        CHECK(projectedCacheSameMesh(serial, expected));
        CHECK_EQ(terrain.BuildCount(), serialTerrain.BuildCount());
        CHECK_EQ(terrain.QueryHits(), serialTerrain.QueryHits());
    }
    CHECK(items.load() > 0);
    JobSystem::shutdown();
}

TEST(water_projected_forked_cull_spends_the_sample_budget_in_triangle_order)
{
    using namespace WaterProjectedForkTest;
    std::vector<uint8_t> heights(65 * 65, 30);
    WaterProjectedMesh::Mesh mesh;
    for (WaterProjectedMesh::Point point : {WaterProjectedMesh::Point{1, 1}, {30, 1}, {1, 30}})
    {
        WaterProjectedMesh::Vertex vertex;
        vertex.world = point;
        mesh.vertices.push_back(vertex);
    }
    mesh.indices = {0, 1, 2};
    for (int i = 0; i < 6000; ++i)
        mesh.indices.insert(mesh.indices.end(), {0, 1, 2});
    auto expected = mesh;
    CHECK(WaterTerrainCullingFrozenReference::CullDryTriangles(expected, heights.data(), 65, 65, 0, 1, 1, 10, 0, 0));
    CHECK(!expected.indices.empty() && expected.indices.size() < mesh.indices.size());
    JobSystem::init(7);
    std::atomic<size_t> items{0};
    CHECK(WaterTerrainCulling::CullDryTriangles(mesh, heights.data(), 65, 65, 0, 1, 1, 10, 0, 0, nullptr, Fork{&items}));
    JobSystem::shutdown();
    CHECK(items.load() > 0 && projectedCacheSameMesh(mesh, expected));
}
