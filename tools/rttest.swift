// Metal ray tracing check: the GPU's hits against a brute-force CPU answer.
//   swiftc -O tools/rttest.swift -o build/out/rttest && build/out/rttest
// Runs on the live GPU, smallest first; stops at the first step that is wrong.
import Metal

let shader = """
#include <metal_stdlib>
using namespace metal;
using namespace metal::raytracing;
struct Ray { packed_float3 o; float tmin; packed_float3 d; float tmax; };
struct Hit { uint prim; float t; };
kernel void trace(device const Ray *rays [[buffer(0)]],
                  device Hit *hits [[buffer(1)]],
                  primitive_acceleration_structure as [[buffer(2)]],
                  uint i [[thread_position_in_grid]]) {
    intersector<triangle_data> it;
    it.assume_geometry_type(geometry_type::triangle);
    it.force_opacity(forced_opacity::opaque);
    ray r(float3(rays[i].o), float3(rays[i].d), rays[i].tmin, rays[i].tmax);
    auto h = it.intersect(r, as);
    bool miss = h.type == intersection_type::none;
    hits[i].prim = miss ? 0xffffffffu : h.primitive_id;
    hits[i].t = miss ? 0.0 : h.distance;
}
"""

struct Ray { var ox, oy, oz, tmin, dx, dy, dz, tmax: Float }
struct Hit { var prim: UInt32; var t: Float }

var seed: UInt64 = 0x9e3779b97f4a7c15
func rnd() -> Float {                       // xorshift, same scene every run
    seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17
    return Float(seed >> 40) / Float(1 << 24)
}

func cpu(_ r: Ray, _ v: [SIMD3<Float>]) -> Hit {
    let o = SIMD3(r.ox, r.oy, r.oz), d = SIMD3(r.dx, r.dy, r.dz)
    var best = Hit(prim: 0xffffffff, t: r.tmax)
    func cross(_ a: SIMD3<Float>, _ b: SIMD3<Float>) -> SIMD3<Float> {
        SIMD3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x)
    }
    func dot(_ a: SIMD3<Float>, _ b: SIMD3<Float>) -> Float { (a * b).sum() }
    var i = 0
    while i < v.count {
        let e1 = v[i + 1] - v[i], e2 = v[i + 2] - v[i]
        let p = cross(d, e2), det = dot(e1, p)
        if abs(det) > 1e-12 {
            let s = o - v[i], u = dot(s, p) / det, q = cross(s, e1)
            let w = dot(d, q) / det, t = dot(e2, q) / det
            if u >= 0 && w >= 0 && u + w <= 1 && t > r.tmin && t < best.t {
                best = Hit(prim: UInt32(i / 3), t: t)
            }
        }
        i += 3
    }
    if best.prim == 0xffffffff { best.t = 0 }
    return best
}

func die(_ s: String) -> Never { print("FAIL: \(s)"); exit(1) }

guard let dev = MTLCreateSystemDefaultDevice(), let q = dev.makeCommandQueue() else { die("no device") }
if !dev.supportsRaytracing { die("\(dev.name) reports no ray tracing") }
let lib = try dev.makeLibrary(source: shader, options: nil)
let pso = try dev.makeComputePipelineState(function: lib.makeFunction(name: "trace")!)
print("\(dev.name): shader compiled")

func finish(_ cb: MTLCommandBuffer, _ what: String) -> Double {
    cb.commit(); cb.waitUntilCompleted()
    if cb.status != .completed { die("\(what): \(cb.error?.localizedDescription ?? "status \(cb.status.rawValue)")") }
    return cb.gpuEndTime - cb.gpuStartTime
}

func run(tris: Int, side: Int, size: Float, check: Bool) {
    var v: [SIMD3<Float>] = []
    v.reserveCapacity(tris * 3)
    for _ in 0..<tris {
        let c = SIMD3(rnd(), rnd(), rnd())
        for _ in 0..<3 { v.append(c + (SIMD3(rnd(), rnd(), rnd()) - 0.5) * size) }
    }
    var rays: [Ray] = []
    rays.reserveCapacity(side * side)
    for y in 0..<side {                     // a camera looking down +z
        for x in 0..<side {
            rays.append(Ray(ox: (Float(x) + 0.5) / Float(side), oy: (Float(y) + 0.5) / Float(side), oz: -1,
                            tmin: 0.001, dx: (rnd() - 0.5) * 0.2, dy: (rnd() - 0.5) * 0.2, dz: 1, tmax: 100))
        }
    }
    let vb = dev.makeBuffer(bytes: v, length: v.count * 16, options: .storageModeShared)!
    let g = MTLAccelerationStructureTriangleGeometryDescriptor()
    g.vertexBuffer = vb; g.vertexStride = 16; g.triangleCount = tris
    let desc = MTLPrimitiveAccelerationStructureDescriptor()
    desc.geometryDescriptors = [g]
    let sz = dev.accelerationStructureSizes(descriptor: desc)
    let accel = dev.makeAccelerationStructure(size: sz.accelerationStructureSize)!
    let scratch = dev.makeBuffer(length: max(sz.buildScratchBufferSize, 16), options: .storageModePrivate)!
    let cb = q.makeCommandBuffer()!
    let be = cb.makeAccelerationStructureCommandEncoder()!
    be.build(accelerationStructure: accel, descriptor: desc, scratchBuffer: scratch, scratchBufferOffset: 0)
    be.endEncoding()
    let build = finish(cb, "build")

    let rb = dev.makeBuffer(bytes: rays, length: rays.count * 32, options: .storageModeShared)!
    let hb = dev.makeBuffer(length: rays.count * 8, options: .storageModeShared)!
    memset(hb.contents(), 0xa5, hb.length)  // an unwritten hit never looks like a miss
    let cb2 = q.makeCommandBuffer()!
    let e = cb2.makeComputeCommandEncoder()!
    e.setComputePipelineState(pso)
    e.setBuffer(rb, offset: 0, index: 0)
    e.setBuffer(hb, offset: 0, index: 1)
    e.setAccelerationStructure(accel, bufferIndex: 2)
    e.dispatchThreads(MTLSize(width: rays.count, height: 1, depth: 1),
                      threadsPerThreadgroup: MTLSize(width: 64, height: 1, depth: 1))
    e.endEncoding()
    let t = finish(cb2, "trace")

    let h = hb.contents().bindMemory(to: Hit.self, capacity: rays.count)
    var hit = 0
    for i in 0..<rays.count where h[i].prim != 0xffffffff { hit += 1 }
    print(String(format: "%7d tris %8d rays: build %.1f ms, trace %.1f ms (%.0f Mrays/s), %d%% hit",
                 tris, rays.count, build * 1000, t * 1000, Double(rays.count) / t / 1e6, hit * 100 / rays.count),
          terminator: "")
    if !check { print(""); return }
    var bad = 0
    for i in 0..<rays.count {
        let want = cpu(rays[i], v)
        if h[i].prim != want.prim || abs(h[i].t - want.t) > 1e-3 { bad += 1 }
    }
    print(", \(bad) wrong vs CPU")
    if hit == 0 || hit == rays.count { die("the scene must have both hits and misses") }
    if bad > rays.count / 1000 { die("GPU disagrees with the CPU") }   // edge grazes allowed
}

run(tris: 8, side: 8, size: 0.5, check: true)
run(tris: 1000, side: 128, size: 0.1, check: true)
run(tris: 5000, side: 256, size: 0.05, check: true)
run(tris: 100_000, side: 1024, size: 0.02, check: false)
print("OK")
