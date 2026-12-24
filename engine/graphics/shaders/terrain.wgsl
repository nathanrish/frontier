struct TerrainVertex {
    @builtin(position) clip: vec4f,
    @location(0) world: vec3f,
    @location(1) normal: vec3f,
    @location(2) color: vec4f,
}

fn transform(position: vec3f, normal: vec4f, color: vec4f) -> TerrainVertex {
    var out: TerrainVertex;
    out.clip = frame.view_projection * vec4f(position, 1.0);
    out.world = position;
    out.normal = normal.xyz;
    out.color = color;
    return out;
}

@vertex
fn vs_main(@location(0) position: vec3f, @location(1) normal: vec4f,
           @location(2) color: vec4f) -> TerrainVertex {
    return transform(position, normal, color);
}

// The far mesh covers the whole map coarsely. It is lowered a little and skipped near the camera,
// where streamed chunks take over.
@vertex
fn vs_far(@location(0) position: vec3f, @location(1) normal: vec4f,
          @location(2) color: vec4f) -> TerrainVertex {
    let drop = min(9.0, max(position.y, 0.0) * 0.4); // Low ground must stay above the water.
    return transform(position - vec3f(0.0, drop, 0.0), normal, color);
}

// Scattered small stones: brightness in x, height in metres in y.
fn pebbles(p: vec2f) -> vec2f {
    let cell = floor(p);
    let pick = hash21(cell);
    let center = vec2f(0.3) + 0.4 * vec2f(hash21(cell + 17.0), hash21(cell + 41.0));
    let radius = 0.10 + 0.18 * pick;
    let dome = max(1.0 - length(fract(p) - center) / radius, 0.0) * step(0.62, pick);
    return vec2f(dome, dome);
}

struct Ground {
    tone: vec3f,
    color: vec3f,
    slope: vec3f,
    roughness: f32,
}

fn add_scan(sum: ptr<function, Ground>, layer: u32, weight: f32, uv: vec2f, dx: vec2f, dy: vec2f,
            u_axis: vec3f, v_axis: vec3f) {
    if (weight < 0.02) {
        return;
    }
    let scan = read_scan(layer, uv, dx, dy, u_axis, v_axis);
    // The same image again, much larger and turned, hides the repeats.
    let turn = mat2x2f(0.17, 0.11, -0.11, 0.17);
    let wide = scan_tone(layer, turn * uv, turn * dx, turn * dy);
    (*sum).tone += scan.tone * mix(vec3f(1.0), wide, 0.5) * weight;
    (*sum).color += scan_mean(layer) * weight;
    (*sum).slope += scan.slope * weight;
    (*sum).roughness += scan.roughness * weight;
}

// Turf, rock and lushness are fractions. Patches is noise that decides between dirt and sand.
fn scan_ground(p: vec3f, normal: vec3f, px: vec3f, py: vec3f, turf: f32, rock: f32, lush: f32,
               patches: f32) -> Ground {
    var sum: Ground;
    let bare = (1.0 - turf) * (1.0 - rock);
    let sandy = 0.25 + 0.75 * smoothstep(0.15, 0.80, patches);
    let x = vec3f(1.0, 0.0, 0.0);
    let y = vec3f(0.0, 1.0, 0.0);
    let z = vec3f(0.0, 0.0, 1.0);
    let uv = p.xz * 0.42;
    let dx = px.xz * 0.42;
    let dy = py.xz * 0.42;
    add_scan(&sum, SCAN_GRASSLAND, turf * (1.0 - lush), uv, dx, dy, x, z);
    add_scan(&sum, SCAN_WOODLAND, turf * lush, uv, dx, dy, x, z);
    add_scan(&sum, SCAN_DIRT, bare * (1.0 - sandy), uv, dx, dy, x, z);
    add_scan(&sum, SCAN_SAND, bare * sandy, uv, dx, dy, x, z);
    // Rock is laid on from three sides, or it would smear down cliffs.
    if (rock > 0.02) {
        var side = pow(abs(normal), vec3f(6.0));
        side *= rock / (side.x + side.y + side.z);
        let scale = 0.24;
        add_scan(&sum, SCAN_ROCK, side.y, p.xz * scale, px.xz * scale, py.xz * scale, x, z);
        add_scan(&sum, SCAN_ROCK, side.x, -p.zy * scale, -px.zy * scale, -py.zy * scale, -z, -y);
        add_scan(&sum, SCAN_ROCK, side.z, -p.xy * scale, -px.xy * scale, -py.xy * scale, -x, -y);
    }
    let total = max(turf + bare + rock, 0.05);
    return Ground(sum.tone / total, sum.color / total, sum.slope / total, sum.roughness / total);
}

// Gullies and spurs too small for the mesh, as a height in metres.
fn crags(p: vec2f) -> f32 {
    var sum = 0.0;
    var size = 30.0;
    var q = p / 110.0;
    for (var i = 0; i < 4; i++) {
        let crest = 1.0 - abs(2.0 * value_noise(q) - 1.0);
        sum += crest * crest * size;
        size *= 0.45;
        q = mat2x2f(1.8, 1.3, -1.3, 1.8) * q + 11.0;
    }
    return sum;
}

// The mountains that ring the map, which are only ever seen from afar: bare rock, with snow where
// it can lie and dark forest on the lower slopes.
fn mountain(p: vec3f, normal: vec3f, near_color: vec3f, amount: f32, s: ptr<function, Surface>) {
    let step = max(3.0, length(p - frame.camera_time.xyz) * 0.004);
    let here = crags(p.xz);
    let slope = vec2f(crags(p.xz + vec2f(step, 0.0)) - here, crags(p.xz + vec2f(0.0, step)) - here) / step;
    let rough = normalize(normal - vec3f(slope.x, 0.0, slope.y) * 0.9 * amount);
    let patches = value_noise(p.xz * 0.021 + 7.0);
    let grain = value_noise(vec2f(p.x + p.z, p.y * 2.3) * 0.055);
    let stone = mix(vec3f(0.135, 0.118, 0.105), vec3f(0.300, 0.255, 0.215), 0.55 * grain + 0.45 * patches);
    let rocky = mix(stone, near_color, 0.22);
    let low = 1.0 - smoothstep(95.0, 185.0, p.y + 60.0 * (patches - 0.5) + here * 0.5);
    let green = near_color.g / max(near_color.r, 0.001);
    let wooded = low * smoothstep(0.62, 0.80, rough.y) * smoothstep(0.62, 0.85, green);
    var color = mix(rocky, vec3f(0.060, 0.072, 0.034) * (0.7 + 0.6 * grain), wooded * 0.85);
    let line = 225.0 + 70.0 * (patches - 0.5);
    let snow = smoothstep(line, line + 60.0, p.y) * smoothstep(0.60, 0.74, rough.y + 0.10 * (grain - 0.5));
    color = mix(color, vec3f(0.74, 0.78, 0.84), snow);
    (*s).albedo = mix((*s).albedo, color, amount);
    (*s).normal = normalize(mix((*s).normal, rough, amount));
}

fn surface(in: TerrainVertex) -> vec4f {
    let world_x = dpdx(in.world);
    let world_y = dpdy(in.world);
    let normal = normalize(in.normal);
    let rock = in.color.a;
    // Grassy ground is about as green as it is red; sand and dirt are much redder.
    let turf = smoothstep(0.72, 0.84, in.color.g / max(in.color.r, 0.001)) * (1.0 - rock);
    // Scans replace the computed detail.
    let detail = select(detail_at(in.world), 0.0, frame.surfaces.x > 0.0);
    // Two scales of variation keep large slopes from looking flat. Alpha marks bare rock.
    let broad = value_noise(in.world.xz * 0.07);
    let patches = value_noise(in.world.xz * 0.41 + broad * 3.0);
    var tone = 0.76 + 0.22 * broad + 0.16 * patches;
    var height = 0.0;
    var stones = 0.0;
    if (detail > 0.0) {
        // Steep faces take their pattern from the side, or it would smear down the slope.
        var p = in.world.xz;
        if (normal.y < 0.72) {
            p = vec2f(in.world.x + in.world.z, in.world.y * 1.2);
        }
        let clods = value_noise(p * 2.3);
        let grit = value_noise(p * 9.5);
        let sand = value_noise(p * 38.0);
        let small = pebbles(p * 3.1) + 0.5 * pebbles(p * 7.3 + 5.0);
        stones = min(small.x, 1.0) * detail * (1.0 - 0.92 * turf);
        let blades = value_noise(vec2f(p.x * 46.0 + clods * 6.0, p.y * 13.0));
        tone += detail * turf * (0.75 * (blades - 0.5) - 0.12);
        tone += detail * (0.26 * (clods - 0.5) + 0.24 * (grit - 0.5) + 0.20 * (sand - 0.5));
        height = detail * (0.030 * clods + (0.009 + 0.035 * rock) * grit + 0.0016 * sand + 0.018 * small.y * (1.0 - turf));
    }
    let layers = in.world.y * 1.1 + broad * 5.0;
    let strata = 0.84 + 0.12 * sin(layers) + 0.08 * sin(layers * 3.7 + patches * 4.0);
    let strata_fade = 1.0 - smoothstep(150.0, 700.0, length(in.world - frame.camera_time.xyz));
    // From afar only the thick bands show.
    let bands = 0.86 + 0.16 * sin(in.world.y * 0.33 + broad * 3.0) + 0.10 * (patches - 0.5);
    tone *= mix(1.0, mix(bands, strata, strata_fade), rock);
    height += detail * rock * 0.07 * sin(layers * 3.7 + patches * 4.0);
    var s: Surface;
    s.normal = relief(normal, in.world, height);
    s.albedo = mix(in.color.rgb * tone, vec3f(0.30, 0.27, 0.235) * (0.6 + 0.6 * broad), smoothstep(0.05, 0.4, stones) * 0.7);
    s.roughness = 0.92;
    s.reflectance = 0.035;
    if (frame.surfaces.x > 0.0) {
        // Images blur by themselves with distance, so they reach further than computed patterns.
        let reach = frame.wind.z * 3.0;
        let near = 1.0 - smoothstep(reach * 0.4, max(reach, 1.0), length(in.world - frame.camera_time.xyz));
        if (near > 0.0) {
            let ground = scan_ground(in.world, normal, world_x, world_y, turf, rock,
                                     smoothstep(0.86, 1.02, in.color.g / max(in.color.r, 0.001)), patches);
            let variety = 0.80 + 0.22 * broad + 0.14 * patches;
            let photo = mix(in.color.rgb, ground.color, 0.35) * ground.tone * variety * mix(1.0, strata, rock * 0.6);
            s.albedo = mix(s.albedo, photo, near);
            s.normal = normalize(normal + ground.slope * near);
            s.roughness = mix(s.roughness, ground.roughness, near);
        }
    }
    s.translucency = 0.0;
    let edge = max(abs(in.world.x), abs(in.world.z));
    let highland = smoothstep(1300.0, 1560.0, edge) * smoothstep(35.0, 75.0, in.world.y);
    if (highland > 0.0) {
        mountain(in.world, normal, in.color.rgb, highland, &s);
    }
    return vec4f(apply_fog(shade(s, in.world), in.world), 1.0);
}

@fragment
fn fs_main(in: TerrainVertex) -> @location(0) vec4f {
    return surface(in);
}

@fragment
fn fs_far(in: TerrainVertex) -> @location(0) vec4f {
    if (length(in.world.xz - frame.camera_time.xz) < frame.disc_color.w) {
        discard;
    }
    return surface(in);
}
