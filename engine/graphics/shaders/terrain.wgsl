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

fn surface(in: TerrainVertex) -> vec4f {
    let normal = normalize(in.normal);
    let rock = in.color.a;
    // Grassy ground is about as green as it is red; sand and dirt are much redder.
    let turf = smoothstep(0.72, 0.84, in.color.g / max(in.color.r, 0.001)) * (1.0 - rock);
    let detail = detail_at(in.world);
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
    tone *= mix(1.0, strata, rock * strata_fade);
    height += detail * rock * 0.07 * sin(layers * 3.7 + patches * 4.0);
    var s: Surface;
    s.normal = relief(normal, in.world, height);
    s.albedo = mix(in.color.rgb * tone, vec3f(0.30, 0.27, 0.235) * (0.6 + 0.6 * broad), smoothstep(0.05, 0.4, stones) * 0.7);
    s.roughness = 0.92;
    s.reflectance = 0.035;
    s.translucency = 0.0;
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
