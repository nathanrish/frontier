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

fn surface(in: TerrainVertex, detail: f32) -> vec4f {
    let normal = normalize(in.normal);
    // Two scales of variation keep large slopes from looking flat. Alpha marks bare rock.
    let broad = value_noise(in.world.xz * 0.07);
    let fine = mix(0.5, value_noise(in.world.xz * 2.3) * 0.6 + value_noise(in.world.xz * 7.0) * 0.4,
                   detail);
    var albedo = in.color.rgb * (0.78 + 0.22 * broad + 0.30 * (fine - 0.5));
    let strata = 0.88 + 0.12 * sin(in.world.y * 1.1 + broad * 5.0);
    let strata_fade = 1.0 - smoothstep(150.0, 700.0, length(in.world - frame.camera_time.xyz));
    albedo *= mix(1.0, strata, in.color.a * strata_fade);
    return vec4f(apply_fog(shade(albedo, normal, in.world, 0.0), in.world), 1.0);
}

@fragment
fn fs_main(in: TerrainVertex) -> @location(0) vec4f {
    let distance = length(in.world - frame.camera_time.xyz);
    return surface(in, 1.0 - smoothstep(30.0, 140.0, distance));
}

@fragment
fn fs_far(in: TerrainVertex) -> @location(0) vec4f {
    if (length(in.world.xz - frame.camera_time.xz) < frame.disc_color.w) {
        discard;
    }
    return surface(in, 0.0);
}
