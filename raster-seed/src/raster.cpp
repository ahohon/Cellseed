#include "raster_seed/raster.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace raster_seed {
namespace {

using I = std::int64_t;
constexpr I extent = 4096;
constexpr I ndc_one = 256;
constexpr I unit = 512, half = unit / 2;

struct Point { I x, y; };
struct Box { I left, top, right, bottom; };

Box clip(Box a, Box b) noexcept {
    return {std::max(a.left,b.left), std::max(a.top,b.top),
            std::min(a.right,b.right), std::min(a.bottom,b.bottom)};
}

bool empty(Box b) noexcept { return b.left >= b.right || b.top >= b.bottom; }

Box endpoints(Rect r) noexcept {
    return {r.x, r.y, I{r.x} + r.width, I{r.y} + r.height};
}

void validate(Target t) {
    if (!t.width || !t.height || t.width > extent || t.height > extent ||
        t.stride < t.width || t.pixels.size() < t.width ||
        (t.height > 1 && t.stride > (t.pixels.size() - t.width) / (t.height - 1)))
        throw std::invalid_argument("invalid target extent, row stride or span");
}

void validate(Rect r) {
    if (r.x < -extent || r.x > extent || r.y < -extent || r.y > extent ||
        r.width > extent || r.height > extent)
        throw std::invalid_argument("viewport/scissor bounds exceed supported range");
}

void validate(Vertex v) {
    if (v.x < -extent || v.x > extent || v.y < -extent || v.y > extent)
        throw std::invalid_argument("vertex outside supported Q8 input range");
}

Point transform(Rect v, Vertex a) noexcept {
    return {I{v.x} * unit + (I{a.x} + ndc_one) * v.width,
            I{v.y} * unit + (ndc_one - I{a.y}) * v.height};
}

I floor_div(I n, I d) noexcept { return n / d - (n % d < 0); }
I ceil_div(I n, I d) noexcept { return n / d + (n % d > 0); }

struct Edge {
    Point origin;
    I dx, dy;
    bool owns_boundary;

    Edge(Point a, Point b) noexcept
        : origin(a), dx(b.x - a.x), dy(b.y - a.y),
          owns_boundary(dy < 0 || (dy == 0 && dx > 0)) {}
    I value(Point sample) const noexcept {
        return dx * (sample.y - origin.y) - dy * (sample.x - origin.x);
    }
    bool inside(I weight) const noexcept { return weight > 0 || (weight == 0 && owns_boundary); }
    I across() const noexcept { return -dy * unit; }
    I down() const noexcept { return dx * unit; }
};

Box sample_bounds(Point a, Point b, Point c) noexcept {
    return {ceil_div(std::min({a.x,b.x,c.x}) - half, unit),
            ceil_div(std::min({a.y,b.y,c.y}) - half, unit),
            floor_div(std::max({a.x,b.x,c.x}) - half, unit) + 1,
            floor_div(std::max({a.y,b.y,c.y}) - half, unit) + 1};
}

struct Interpolate {
    Rgba8 a, b, c;
    I area;
    std::uint8_t channel(std::uint8_t r, std::uint8_t s, std::uint8_t t,
                         I wa, I wb, I wc) const noexcept {
        return static_cast<std::uint8_t>((r*wa + s*wb + t*wc + area/2) / area);
    }
    Rgba8 pixel(I wa, I wb, I wc) const noexcept {
        return {channel(a.r,b.r,c.r,wa,wb,wc), channel(a.g,b.g,c.g,wa,wb,wc),
                channel(a.b,b.b,c.b,wa,wb,wc), channel(a.a,b.a,c.a,wa,wb,wc)};
    }
};
}

Draw triangle(Target t, Vertex a, Vertex b, Vertex c, RasterOptions o) {
    validate(t);
    validate(o.viewport); validate(o.scissor);
    validate(a); validate(b); validate(c);
    // Orthographic x/y clip maps to the viewport itself. Intersecting the sample
    // domain with that rectangle clips coverage without re-tessellating edges.
    // No claim of equivalence for homogeneous, depth or multisample clipping.
    auto region = clip(clip(Box{0,0,t.width,t.height}, endpoints(o.viewport)), endpoints(o.scissor));
    if (empty(region)) return {};

    Point pa = transform(o.viewport, a), pb = transform(o.viewport, b), pc = transform(o.viewport, c);
    I area = Edge(pa, pb).value(pc);
    if (!area) return {};
    if (area < 0) {
        area = -area;
        std::swap(b, c);
        std::swap(pb, pc);
    }
    region = clip(region, sample_bounds(pa, pb, pc));
    if (empty(region)) return {};
    const auto to_test = static_cast<std::uint64_t>((region.right-region.left)*(region.bottom-region.top));
    if (to_test > o.candidate_budget) throw std::invalid_argument("raster candidate budget exhausted");

    std::uint64_t hits = 0;
    const Edge ea(pb, pc), eb(pc, pa), ec(pa, pb);
    const Point start{unit*region.left + half, unit*region.top + half};
    I line_a = ea.value(start), line_b = eb.value(start), line_c = ec.value(start);
    const Interpolate color{a.color,b.color,c.color,area};
    for (I y = region.top; y < region.bottom; ++y) {
        const auto row = static_cast<std::size_t>(y) * t.stride;
        I wa = line_a, wb = line_b, wc = line_c;
        for (I x = region.left; x < region.right; ++x) {
            if (ea.inside(wa) && eb.inside(wb) && ec.inside(wc)) {
                t.pixels[row + static_cast<std::size_t>(x)] = color.pixel(wa, wb, wc);
                ++hits;
            }
            wa += ea.across(); wb += eb.across(); wc += ec.across();
        }
        line_a += ea.down(); line_b += eb.down(); line_c += ec.down();
    }
    return {to_test, hits};
}
} // namespace raster_seed
