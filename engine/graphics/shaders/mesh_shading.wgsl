// Kinds of surface. Mirrors SurfaceKind in mesh.h.
const WOOD = 1u;
const SHINGLE = 2u;
const STONE = 3u;
const LEAF = 4u;
const CLOTH = 5u;
const HIDE = 6u;
const GLASS = 7u;
const BARK = 8u;

// Brightness, height in metres and roughness of the pattern on a surface.
fn pattern(kind: u32, p: vec3f, normal: vec3f) -> vec3f {
    // Lay the pattern on the plane the surface mostly faces.
    var uv = vec2f(p.x + p.z, p.y);
    if (abs(normal.y) > 0.75) {
        uv = p.xz;
    }
    switch kind {
        case WOOD: {
            let board = uv.x / 0.24;
            let seam = smoothstep(0.44, 0.5, abs(fract(board) - 0.5));
            let own = hash21(vec2f(floor(board), 3.0));
            let grain = value_noise(vec2f(uv.x * 34.0, uv.y * 1.7 + own * 40.0));
            let fibre = value_noise(vec2f(uv.x * 110.0, uv.y * 6.0));
            let worn = value_noise(uv * 0.9 + own * 7.0);
            return vec3f((0.66 + 0.30 * grain + 0.14 * fibre + 0.22 * worn + 0.16 * (own - 0.5)) * (1.0 - 0.55 * seam),
                         0.0030 * grain + 0.0010 * fibre - 0.007 * seam, 0.82 - 0.12 * grain);
        }
        case SHINGLE: {
            let row = abs(p.x) / 0.30;
            let tab = p.z / 0.21 + 0.5 * floor(row) + 0.37 * hash21(vec2f(floor(row), 1.0));
            let own = hash21(vec2f(floor(tab), floor(row)));
            let lap = fract(row);
            let seam = smoothstep(0.42, 0.5, abs(fract(tab) - 0.5));
            let fibre = value_noise(vec2f(p.z * 60.0, p.x * 4.0));
            return vec3f((0.62 + 0.55 * own + 0.18 * fibre) * (1.0 - 0.5 * seam) * (0.55 + 0.45 * smoothstep(1.0, 0.86, lap)),
                         0.016 * lap + 0.006 * own - 0.008 * seam, 0.86);
        }
        case STONE: {
            let broad = value_noise(uv * 2.6 + p.y * 1.3);
            let grit = value_noise(uv * 13.0 + p.z * 5.0);
            let fine = value_noise(uv * 47.0);
            return vec3f(0.62 + 0.42 * broad + 0.22 * grit + 0.12 * fine, 0.05 * broad + 0.012 * grit + 0.002 * fine, 0.88);
        }
        case LEAF: {
            let clump = value_noise(uv * 1.9 + p.z);
            let leaf = value_noise(uv * 9.0 + p.z * 3.0);
            return vec3f(0.55 + 0.55 * clump + 0.50 * leaf, 0.0, 0.97);
        }
        case CLOTH: {
            let fold = value_noise(vec2f(uv.x * 13.0, uv.y * 3.5));
            let weave = value_noise(uv * 150.0);
            return vec3f(0.80 + 0.24 * fold + 0.14 * weave, 0.010 * fold + 0.0004 * weave, 0.92);
        }
        case HIDE: {
            let coat = value_noise(uv * vec2f(7.0, 4.0));
            let hair = value_noise(vec2f(uv.x * 160.0, uv.y * 26.0));
            return vec3f(0.84 + 0.20 * coat + 0.12 * hair, 0.0008 * hair, 0.55);
        }
        case BARK: {
            let wander = value_noise(p.xz * 3.0 + p.y * 0.8);
            let plates = value_noise(vec2f(uv.x * 11.0 + wander * 2.0, p.y * 1.9));
            let cracks = value_noise(vec2f(uv.x * 34.0 + wander * 5.0, p.y * 5.5));
            return vec3f(0.42 + 0.75 * plates + 0.45 * cracks, 0.030 * plates + 0.010 * cracks, 0.95);
        }
        default: {
            return vec3f(1.0, 0.0, 0.8);
        }
    }
}

@fragment
fn fs_main(in: MeshOutput) -> @location(0) vec4f {
    let detail = detail_at(in.world);
    var look = vec3f(1.0, 0.0, 0.8);
    if (in.kind == LEAF || (detail > 0.0 && in.kind != 0u)) {
        look = pattern(in.kind, in.local, in.normal);
    }
    let flat_normal = normalize(in.normal);
    let normal = relief(flat_normal, in.world, look.y * detail);
    if (in.color.a < -0.5) {
        return vec4f(apply_fog(in.color.rgb * 2.2, in.world), 1.0);
    }
    var s: Surface;
    s.albedo = in.color.rgb * mix(1.0, look.x, select(detail, 1.0, in.kind == LEAF));
    s.normal = normal;
    s.roughness = look.z;
    s.reflectance = 0.04;
    s.translucency = select(0.0, 0.35, in.color.a > 0.0);
    if (in.kind == GLASS) {
        s.albedo *= 0.35;
        s.roughness = 0.07;
        s.reflectance = 0.10;
    }
    return vec4f(apply_fog(shade(s, in.world), in.world), 1.0);
}
