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

// Lays an image on the plane a triangle mostly faces, in repeats. The normal is the triangle's own,
// in object space. Linear in p, so it also maps the screen derivatives of p.
fn lay(kind: u32, p: vec3f, facing: vec3f) -> vec2f {
    let side = select(vec2f(p.x, -p.y), vec2f(p.z, -p.y), facing.x > facing.z);
    let any = select(side, p.xz, facing.y > max(facing.x, facing.z) * 1.1);
    switch kind {
        case WOOD: { return any * 0.5; }
        case SHINGLE: { return p.zx * 0.45; }
        case BARK: { return side * 0.8; }
        default: { return any * 0.4; }
    }
}

fn tiled_layer(kind: u32) -> u32 {
    switch kind {
        case WOOD: { return SCAN_WOOD; }
        case SHINGLE: { return SCAN_ROOF; }
        case BARK: { return SCAN_BARK; }
        default: { return SCAN_ROCK; }
    }
}

fn surface(in: MeshOutput) -> vec4f {
    let detail = detail_at(in.world);
    let world_x = dpdx(in.world);
    let world_y = dpdy(in.world);
    let local_x = dpdx(in.local);
    let local_y = dpdy(in.local);
    let own_x = dpdx(in.uv);
    let own_y = dpdy(in.uv);

    let own_image = in.kind >= FIRST_SCANNED;
    let tiled = in.kind == WOOD || in.kind == SHINGLE || in.kind == STONE || in.kind == BARK;
    let scanned = frame.surfaces.x > 0.0 && (own_image || (tiled && detail > 0.0));

    var look = vec3f(1.0, 0.0, 0.8);
    if (!scanned && !own_image && (in.kind == LEAF || (detail > 0.0 && in.kind != 0u))) {
        look = pattern(in.kind, in.local, in.normal);
    }
    let flat_normal = normalize(in.normal);
    let bumped = relief(flat_normal, in.world, look.y * detail);
    if (in.color.a < -0.5) {
        return vec4f(apply_fog(in.color.rgb * 2.2, in.world), 1.0);
    }
    var s: Surface;
    s.albedo = in.color.rgb * mix(1.0, look.x, select(detail, 1.0, in.kind == LEAF));
    s.normal = bumped;
    s.roughness = look.z;
    s.reflectance = 0.04;
    s.translucency = select(0.0, 0.35, in.color.a > 0.0);
    if (in.kind == TREE_IMAGE) {
        // The picture holds the finished colour, and normals as seen by its camera. The card stands
        // in the middle of its own shadow, so shadows are looked up a crown's width nearer the sun.
        let layer = TREE_IMAGE - 1u;
        let tilt = textureSampleGrad(scan_details, scan_sampler, in.uv, layer, own_x, own_y).xy * 2.0 - 1.0;
        let right = vec3f(flat_normal.z, 0.0, -flat_normal.x);
        s.albedo = in.color.rgb * textureSampleGrad(scan_colors, scan_sampler, in.uv, layer, own_x, own_y).rgb;
        s.normal = normalize(right * tilt.x + vec3f(0.0, tilt.y, 0.0)
            + flat_normal * sqrt(max(1.0 - dot(tilt, tilt), 0.0)));
        s.roughness = 0.95;
        return vec4f(apply_fog(shade(s, in.world + frame.sun_direction.xyz * 8.0), in.world), 1.0);
    }
    if (scanned) {
        let facing = abs(cross(local_x, local_y));
        let layer = select(tiled_layer(in.kind), in.kind - 1u, own_image);
        let uv = select(lay(in.kind, in.local, facing), in.uv, own_image);
        let dx = select(lay(in.kind, local_x, facing), own_x, own_image);
        let dy = select(lay(in.kind, local_y, facing), own_y, own_image);
        // World directions of the image's axes, from how both change across the screen.
        let across = cross(world_y, flat_normal);
        let along = cross(flat_normal, world_x);
        let u_axis = across * dx.x + along * dy.x;
        let v_axis = across * dx.y + along * dy.y;
        // Both axes flip together with the triangle's facing on screen.
        let mirrored = sign(dot(world_x, across));
        let size = mirrored * inverseSqrt(max(max(dot(u_axis, u_axis), dot(v_axis, v_axis)), 1e-24));
        if (in.kind >= PERSON) {
            let own = read_portrait(layer, uv, dx, dy, u_axis * size, v_axis * size);
            s.albedo = in.color.rgb * own.tone;
            s.roughness = own.roughness;
            s.normal = normalize(flat_normal + own.slope);
            s.flesh = in.local.x;
            return vec4f(apply_fog(shade(s, in.world), in.world), 1.0);
        }
        let scan = read_scan(layer, uv, dx, dy, u_axis * size, v_axis * size);
        let amount = select(detail, 1.0, own_image);
        s.albedo = in.color.rgb * mix(vec3f(1.0), scan.tone, amount);
        s.roughness = select(mix(0.8, scan.roughness, amount), 0.95, in.kind >= FIRST_CARD);
        if (in.kind < FIRST_CARD) {
            s.normal = normalize(flat_normal + scan.slope * amount);
        }
    }
    if (in.kind == GLASS) {
        s.albedo *= 0.35;
        s.roughness = 0.07;
        s.reflectance = 0.10;
    }
    return vec4f(apply_fog(shade(s, in.world), in.world), 1.0);
}

@fragment
fn fs_main(in: MeshOutput) -> @location(0) vec4f {
    return surface(in);
}

@fragment
fn fs_foliage(in: MeshOutput) -> @location(0) vec4f {
    let layer = max(in.kind, FIRST_SCANNED) - 1u;
    let alpha = textureSample(scan_colors, scan_sampler, in.uv, layer).a;
    if (in.kind >= FIRST_CARD && alpha < 0.5) {
        discard; // Before the lighting, which costs far more.
    }
    return surface(in);
}
