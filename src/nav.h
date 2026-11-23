#pragma once
// Multi-level grid navigation for enemy AI.
//
// The world is sampled on a 0.5 m XZ grid. Every cell can own several walkable "layers" (ground, stair
// treads, ramp surfaces, roofs, mezzanines, catwalks...), each a surface height with enough body clearance
// above it. Graph nodes are (cell, layer); edges connect 8-neighbours when the walker can step up
// (<= ~0.5 m, or two stair risers via a mid-point physics check) or drop a short way. A* runs on that
// graph, paths are string-pulled with a height-aware sweep. Path waypoints carry their surface height in y.
//
// Legacy 2D queries (blockedAt(x,z), nearestFree(p), ...) keep working: they use the height of the
// point's y (0 for the ground) to pick the layer.
#include "math.h"
#include <vector>
#include <functional>

struct NavRamp {            // walkable wedge: low edge at lowY, rising `rise` along dir (0 +X, 1 -X, 2 +Z, 3 -Z)
    AABB bounds;
    float lowY = 0, rise = 1;
    int dir = 0;
};

// Playfield extents: the centre line of the perimeter walls (default = the five shipped maps, +-36 m).
// Everything world-sized derives from it: nav grid origin/dim (1 m margin), player/enemy clamp (bound - 1.1),
// minimap, shadow ortho fit, maptest spawn bounds (bound - 1).
struct WorldBounds {
    float minX = -36.0f, maxX = 36.0f, minZ = -36.0f, maxZ = 36.0f;
    float width() const { return maxX - minX; }
    float depth() const { return maxZ - minZ; }
    float cx() const { return 0.5f * (minX + maxX); }
    float cz() const { return 0.5f * (minZ + maxZ); }
    bool isDefault() const { return minX == -36.0f && maxX == 36.0f && minZ == -36.0f && maxZ == 36.0f; }
};

class NavGrid {
public:
    static constexpr float CELL = 0.5f;
    // grid size is per map (configure()): origin = bounds min - 1 m, dims cover bounds max + 1 m. Default = -37 / 148x148.
    float originX = -37.0f, originZ = -37.0f;   // world coordinate of the grid's min corner
    int   dimX = 148, dimZ = 148;
    WorldBounds ext;
    void configure(const WorldBounds& b);         // called by build() with `ext`; set ext first (Game::buildNavGrid does)
    static constexpr int   MAXL = 5;          // walkable layers per cell
    static constexpr float MAX_DROP = 1.2f;   // longest step down the pathfinder will plan

    // groundFn(x, z, feetY) -> the physics ground height a walker standing at feetY would settle on
    // (Game::groundHeightAt with the enemy radius). Only used to validate two-riser stair steps.
    typedef std::function<float(float, float, float)> GroundFn;
    // blockFn(x, z, feetY) -> would a walker standing at feetY be stopped by the world there (Game::circleBlocked).
    typedef std::function<bool(float, float, float)> BlockFn;
    // Optional terrain floor, independent of elevated collider/ramp layers.
    typedef std::function<float(float,float)> BaseGroundFn;

    void build(const std::vector<AABB>& boxes, const std::vector<NavRamp>& ramps = {}, float inflate = 0.42f,
               float stepHeight = 0.5f, float bodyHeight = 1.8f, GroundFn groundFn = nullptr, BlockFn blockFn = nullptr, BaseGroundFn baseGroundFn = nullptr);

    bool ready() const { return !blk.empty(); }
    int  blockedCount() const;          // cells with no ground-level surface (legacy meaning)
    int  nodeCount() const { return totalNodes; }
    size_t memoryBytes() const;         // heap held by the grid (diagnostics)
    int  upperNodeCount() const;        // nodes above 1 m
    // number of nodes above 1 m reachable (via real edges) from the node under `from`
    int  reachableUpper(const Vec3& from) const;
    // debug: clusters (4 m tiles) of upper-level nodes reachable from `from`: centroid (x, surface y, z) + node count
    struct Spot { Vec3 p; int n; };
    std::vector<Spot> reachableSpots(const Vec3& from) const;

    bool cellOf(float x, float z, int& cx, int& cz) const;
    Vec3 cellCenter(int cx, int cz) const;
    bool blockedCell(int cx, int cz) const;             // ground-level blocked
    float heightAt(float x, float z) const;             // walkable ground-level surface height at (x,z)
    bool blockedAt(float x, float z) const { return blockedAt(x, z, heightAt(x,z)); }
    bool blockedAt(float x, float z, float y) const;    // no walkable surface within ~1.3 m of height y
    bool walkable(const Vec3& p) const { return !blockedAt(p.x, p.z, p.y); }

    // Nearest free cell centre to p (ring search, at p.y's level); false if none within maxRing cells.
    // out.y is the surface height of the chosen cell.
    bool nearestFree(const Vec3& p, Vec3& out, int maxRing = 10) const;
    // Random free point within radius of c (at c.y's level, tries a few samples). out.y = surface height.
    bool randomFreeNear(const Vec3& c, float radius, Vec3& out) const;

    // Swept (width ~0.45m) walkability test along a segment, in the XZ plane. a.y is the surface the
    // walk starts on; steps up/down along the way must be walkable (no cliffs).
    bool los(const Vec3& a, const Vec3& b) const;

    // A* from -> to. Output waypoints exclude the start and end at `to` (snapped if it was blocked);
    // each waypoint's y is the surface height there. Returns false if no route.
    using SweepFn=std::function<bool(const Vec3&,const Vec3&)>;
    bool findPath(const Vec3& from, const Vec3& to, std::vector<Vec3>& out, int* outExpanded = nullptr, const SweepFn& fits = {}) const;

    float pathLength(const Vec3& from, const std::vector<Vec3>& path, int fromIdx = 0) const;

private:
    std::vector<float> baseGround;
    std::vector<unsigned char> blk;      // 1 = no ground-level surface (legacy)
    std::vector<unsigned char> nLay;     // layers per cell
    std::vector<float> lay;              // [cell*MAXL + layer] surface height, ascending
    std::vector<unsigned char> eDest;    // [(cell*MAXL + layer)*8 + dir] destination layer in the neighbour cell, 255 = no edge
    std::vector<unsigned char> nearWall; // [node] 1 = an orthogonal move is impossible (small extra cost)
    mutable std::vector<float> gScore;
    mutable std::vector<int> parent;
    mutable std::vector<unsigned> stamp;
    mutable std::vector<unsigned char> closedV;
    mutable unsigned curStamp = 0;
    mutable bool partialPath = false;       // last findPath ended at the closest reachable point (goal unreachable)
    int totalNodes = 0;

    int idx(int cx, int cz) const { return cz * dimX + cx; }
    int nodeOf(int cell, int l) const { return cell * MAXL + l; }
    // highest layer of cell with height <= y + 0.65 (or -1)
    int layerFor(int cell, float y) const;
    // closest layer to y within tol (or -1)
    int layerNear(int cell, float y, float tol) const;
    bool resolve(const Vec3& p, int maxRing, int& node, Vec3& pt, int wantComp = -1) const;
    std::vector<int> comp;               // [node] connected-component id over the edge graph (-1 = no node)
public:
    // debug: where findPath would snap p (node surface point)
    bool probe(const Vec3& p, Vec3& pt) const { int n; return resolve(p, 12, n, pt); }
    bool lastPathPartial() const { return partialPath; }
    void dumpRect(float x0, float z0, float x1, float z1) const;      // debug: log layers / edge dests of cells (dirs: +x -x +z -z ++ +- -+ --)
private:
    bool losRaw(const Vec3& a, const Vec3& b, bool* heightChanged = nullptr) const;
    GroundFn gfn;                        // physics callbacks kept from build() to re-check straight walks over stairs / ramps
    BlockFn bfn;
};
