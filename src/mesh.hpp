// MeshBuilder kit (pure, no GL): the shapes buildings are made of. Everything emits plain
// triangles (6 vertices per quad) into a Vertex vector, counter-clockwise seen from the side
// the normal points to. UVs are in metres; pieces of one wall built in the same Frame use the
// frame's (x, y) as uv, so brick or clapboard runs on seamlessly around windows.
#pragma once

#include "scene.hpp"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

// A plane with axes: p = origin + x·right + y·up + z·out (right × up = out, all unit).
struct Frame {
    glm::vec3 origin{0.0f}, right{1, 0, 0}, up{0, 1, 0}, out{0, 0, 1};
    glm::vec3 at(float x, float y, float z = 0.0f) const {
        return origin + x * right + y * up + z * out;
    }
    glm::vec3 at(glm::vec3 p) const { return at(p.x, p.y, p.z); }
};

// Axis-aligned rectangle in a frame's xy.
struct Rect {
    glm::vec2 min{0.0f}, max{0.0f};
    float w() const { return max.x - min.x; }
    float h() const { return max.y - min.y; }
    glm::vec2 centre() const { return (min + max) * 0.5f; }
    Rect inset(float d) const { return {min + d, max - d}; }
};

// The four outside walls of an axis-aligned xz footprint, base at height y. x runs 0..width
// along each wall (left to right seen from outside), y up from the base, out = away from the
// building. Order: +z, +x, -z, -x; each wall's right end is the next wall's left end.
struct Wall {
    Frame frame;
    float width;
};
std::array<Wall, 4> footprintWalls(glm::vec2 min, glm::vec2 max, float y);

// Evenly spaced slots along a length: count = max(1, round(length / pitch)), centred.
struct Repeat {
    int count;
    float step;  // slot width
    float centre(int i) const { return step * (float(i) + 0.5f); }
};
Repeat repeatAlong(float length, float pitch);

// Face masks for box / block (frame axes for block: +x = Right, +y = Top, +z = Front).
enum Faces : unsigned {
    kRight = 1, kLeft = 2, kTop = 4, kBottom = 8, kFront = 16, kBack = 32,
    kAllFaces = 63, kNoBottom = kAllFaces & ~kBottom, kNoBack = kAllFaces & ~kBack,
};

class MeshBuilder {
public:
    explicit MeshBuilder(std::vector<Vertex>& out) : out_(out) {}

    Surface surface{Material::Concrete};  // applied to everything emitted after it is set
    std::uint32_t windowId = 0;           // 0 = not a window (see shaders/pbr.frag)
    // Set before gableRoof / hipRoof: painted boards along the eaves (fascia) and up the gable
    // edges (rakes) in this surface, so a house's roof edges read as trim, not a knife edge.
    std::optional<Surface> roofTrim;

    std::size_t size() const { return out_.size(); }
    std::vector<Vertex>& vertices() { return out_; }

    // Raw pieces; the normal comes from the winding (counter-clockwise = front).
    void tri(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec2 ta, glm::vec2 tb, glm::vec2 tc);
    void quad(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec2 ta, glm::vec2 tb,
              glm::vec2 tc, glm::vec2 td);
    // Quad centred at c spanning ±u, ±v; uv from (0, 0) at c - u - v (like addQuad).
    void quad(glm::vec3 c, glm::vec3 u, glm::vec3 v);
    // Axis-aligned box from centre and half extents (faces: Right = +x, Top = +y, Front = +z).
    void box(glm::vec3 c, glm::vec3 h, unsigned faces = kAllFaces);
    // A closed beam along a -> b, its section the parallelogram a + {0, u, u + v, v}.
    void beam(glm::vec3 a, glm::vec3 b, glm::vec3 u, glm::vec3 v);

    // ---- In a frame (uv = frame xy, sides use their depth as the other uv axis) ----
    // Flat rectangle at depth z facing out.
    void face(const Frame& f, Rect r, float z = 0.0f);
    // Convex polygon (counter-clockwise in frame xy) at depth z facing out.
    void polygon(const Frame& f, const std::vector<glm::vec2>& pts, float z = 0.0f);
    // Rectangular block from depth z0 to z1 (z1 > z0) over r: a sill, a pilaster, a mullion.
    void block(const Frame& f, Rect r, float z0, float z1, unsigned faces = kNoBack);
    // Wall at z = 0 covering `outer` minus `hole`, plus the reveal: the hole's four sides
    // running back to z = -depth, facing into the hole. The hole must lie inside outer.
    void insetFrame(const Frame& f, Rect outer, Rect hole, float depth);
    // As insetFrame, but the hole's top is a half circle of radius hole.w()/2 whose centre is at
    // hole.max.y - radius (so hole.max.y is the crown). Needs outer.max.y >= hole.max.y.
    void archedInset(const Frame& f, Rect outer, Rect hole, float depth, int segments = 8);
    // Arched opening's outline (counter-clockwise), for its glass and frame.
    static std::vector<glm::vec2> archOutline(Rect hole, int segments = 8);

    // ---- Roofs on an xz footprint, eaves at height y, `overhang` past each wall ----
    // Closed solid: two slopes, two gable-end triangles, flat soffit underneath. The overhang
    // is on the eaves only: the gable ends sit on the end walls and use `gable` (e.g. the
    // siding) if given, else the roof surface.
    void gableRoof(glm::vec2 min, glm::vec2 max, float y, float rise, bool ridgeAlongX,
                   float overhang = 0.0f, const Surface* gable = nullptr);
    // Closed solid: four slopes meeting at a ridge (a point when square), soffit underneath.
    void hipRoof(glm::vec2 min, glm::vec2 max, float y, float rise, float overhang = 0.0f);

    // ---- Round things, axis vertical, base centre given ----
    void cylinder(glm::vec3 base, float r, float h, int segments, bool caps = true);
    void cone(glm::vec3 base, float r, float h, int segments, bool cap = true);

    // A band round a footprint between y0 and y1 standing `depth` proud of the walls
    // (cornice, belt course, parapet cap). Top and bottom included.
    void trimBand(glm::vec2 min, glm::vec2 max, float y0, float y1, float depth);

private:
    void push(glm::vec3 p, glm::vec3 n, glm::vec2 uv);
    std::vector<Vertex>& out_;
};
