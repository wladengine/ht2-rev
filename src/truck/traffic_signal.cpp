#include "traffic_signal.h"
#include "vecmath.h"

#include <algorithm>
#include <cmath>
#include <d3d.h>
#include <map>

extern "C" void __fastcall Material_Select(BYTE* view, void*, BYTE* material, int lit, int colour, int level);
KING_VAR(IDirect3DDevice7*, signalDevice, 720908)
KING_VAR(char, signalModelLamps, 697f9c)

namespace traffic_signal {
namespace {

struct Change {
    int from, to;
    double start, last, firstFlash;
};

std::map<void*, Change> changes;
std::map<void*, double> lateralRates;
// Let a newly loaded neighbour report its velocity before showing a flash.
constexpr double confirmation = .12;
constexpr double notice = .70;
constexpr double stale = .50;

} // namespace

void Cancel(void* player)
{
    changes.erase(player);
    lateralRates.erase(player);
}

int Request(void* player, int occupied, int desired, double now)
{
    auto it = changes.find(player);
    if (it != changes.end()) {
        Change& change = it->second;
        if (now >= change.last && now - change.last <= stale) {
            change.last = now;
            if (occupied == change.to)
                return change.to;
            if (occupied == change.from && desired == change.to) {
                if (change.firstFlash < 0 && now - change.start >= confirmation)
                    change.firstFlash = now;
                return change.firstFlash >= 0 && now - change.firstFlash >= notice ? change.to : change.from;
            }
        } else {
            lateralRates.erase(player);
        }
        changes.erase(it);
    }
    if (occupied < 0 || std::abs(desired - occupied) != 1)
        return desired;
    changes.emplace(player, Change{occupied, desired, now, now, -1});
    return occupied;
}

double LateralStep(void* player, int lane, double offset, double width,
                   double remaining, double step, double limit, double dt)
{
    auto previous = lateralRates.find(player);
    if (dt <= 0 || limit <= 0 || width <= 0) {
        if (previous != lateralRates.end())
            lateralRates.erase(previous);
        return 0;
    }
    if (previous == lateralRates.end() && changes.find(player) == changes.end())
        return step;

    const double speed = previous == lateralRates.end() ? 0 : previous->second;
    constexpr double normalAcceleration = 3.0; // m/s² across the carriageway
    const double changePerTick = normalAcceleration * dt;
    // Reserve room to stop after this update, even near the lane centre.
    const double stopRate = std::sqrt(changePerTick * changePerTick +
                                      2.0 * normalAcceleration * std::abs(remaining)) - changePerTick;
    const double target = std::copysign((std::min)(std::abs(step / dt), stopRate), step);
    double acceleration = normalAcceleration;
    if (speed * target < 0) {
        // If a gap closes late, brake inside the lane still occupied.
        const double edge = (speed > 0 ? lane + 1 : lane) * width;
        const double room = (std::max)(.001, std::abs(edge - offset) - .01);
        acceleration = (std::max)(acceleration, speed * speed / (2 * room));
    }
    const double change = acceleration * dt;
    const double rate = (std::max)(speed - change, (std::min)(speed + change, target));
    const double movement = (std::max)(-limit, (std::min)(limit, rate * dt));
    if (std::abs(movement) < dt * .01 && std::abs(target) < .01)
        lateralRates.erase(player);
    else
        lateralRates[player] = movement / dt;
    return movement;
}

void Position(void* player, double laneCoordinate)
{
    auto it = changes.find(player);
    if (it != changes.end() && std::abs(laneCoordinate - (it->second.to + .5)) < .10)
        changes.erase(it);
}

int Direction(void* player, double now, bool flash)
{
    auto it = changes.find(player);
    if (it == changes.end())
        return 0;
    const Change& change = it->second;
    const double elapsed = now - change.firstFlash;
    if (change.firstFlash < 0 || elapsed < 0 || now < change.last || now - change.last > stale)
        return 0;
    if (flash && std::fmod(elapsed, .80) >= .40)
        return 0;
    return change.to > change.from ? 1 : -1;
}

namespace {

struct Vertex {
    float x, y, z, rhw;
    DWORD colour;
};

template<typename T> const T& Field(const void* record, size_t offset)
{
    return *reinterpret_cast<const T*>(static_cast<const BYTE*>(record) + offset);
}

Vec3 Transform(const Matrix& matrix, Vec3 p)
{
    const float* m = matrix.m;
    return {p.x*m[0] + p.y*m[3] + p.z*m[6] + m[9],
            p.x*m[1] + p.y*m[4] + p.z*m[7] + m[10],
            p.x*m[2] + p.y*m[5] + p.z*m[8] + m[11]};
}

bool ProjectLens(Vertex* vertices, Vec3 lamp, BYTE* car, BYTE* view, bool front, int side)
{
    const double nearPlane = Field<double>(view, 8464), farPlane = Field<double>(view, 8472);
    if (nearPlane <= 0 || farPlane <= nearPlane)
        return false;
    const Matrix& cab = Field<Matrix>(car, 708);
    const Matrix& body = Field<Matrix>(car, 516);
    const Matrix& camera = Field<Matrix>(view, 2288);
    // Place the lens just outside the model's headlamp or brake glass.
    lamp.x += side * .075f;
    lamp.y += front ? .08f : -.08f;
    for (int i = 0; i < 4; ++i) {
        Vec3 corner = {lamp.x + (i & 1 ? .10f : -.10f), lamp.y, lamp.z + (i & 2 ? .055f : -.055f)};
        Vec3 p = Transform(camera, Transform(body, Transform(cab, corner)));
        if (!(p.y > nearPlane && p.y < farPlane))
            return false;
        const double inv = 1.0 / p.y;
        const double z = Field<int>(view, 8620) == 2 ? (p.y - nearPlane) / (farPlane - nearPlane)
                          : farPlane / (farPlane - nearPlane) * (1.0 - nearPlane * inv);
        vertices[i] = {float(Field<int>(view, 8548) + (1 + p.x*inv) * Field<int>(view, 8556)),
                       float(Field<int>(view, 8552) + (1 - p.z*inv) * Field<int>(view, 8560)),
                       float(z), float(inv), 0xffffa21c};
    }
    return true;
}

// Material_Select expects a stable 124-byte game material. The two -1
// indices terminate its additional texture stage and detail-level chains.
struct LampMaterial {
    DWORD fields[31] = {};
    LampMaterial() { fields[44/4] = fields[52/4] = 0xffffffff; }
};

} // namespace

void Draw(void* player, BYTE* car, BYTE* view, double now)
{
    if (!signalDevice || !view)
        return;
    const int mode = Field<int>(view, 8620);
    if ((mode != 1 && mode != 2) || Field<int>(view, 8664) || Field<int>(view, 8668))
        return;
    const int side = Direction(player, now, true);
    if (!side)
        return;

    const char* lamps = &signalModelLamps + 2416 * Field<int>(car, 10420);
    Vertex triangles[24];
    int count = 0;
    for (int offset : {72, 120}) {
        const Vec3& a = Field<Vec3>(lamps, offset);
        const Vec3& b = Field<Vec3>(lamps, offset + sizeof(Vec3));
        if (std::abs(a.x - b.x) < .4f)
            continue;
        const Vec3& point = ((a.x > b.x) == (side > 0)) ? a : b;
        Vertex quad[4];
        if (ProjectLens(quad, point, car, view, offset == 72, side)) {
            // Both windings respect the current main or mirror camera culling.
            for (int index : {0, 1, 2, 2, 1, 3, 0, 2, 1, 2, 3, 1})
                triangles[count++] = quad[index];
        }
    }
    if (!count)
        return;
    static LampMaterial material;
    Material_Select(view, nullptr, reinterpret_cast<BYTE*>(&material), 0, 0, 0);
    signalDevice->DrawPrimitive(D3DPT_TRIANGLELIST, D3DFVF_XYZRHW | D3DFVF_DIFFUSE, triangles, count, 0);
}

} // namespace traffic_signal
