struct SkyOutput {
    @builtin(position) clip: vec4f,
    @location(0) ndc: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) index: u32) -> SkyOutput {
    let corner = vec2f(f32((index << 1u) & 2u), f32(index & 2u)) * 2.0 - 1.0;
    var out: SkyOutput;
    out.clip = vec4f(corner, 1.0, 1.0);
    out.ndc = corner;
    return out;
}

@fragment
fn fs_main(in: SkyOutput) -> @location(0) vec4f {
    let far = frame.inverse_view_projection * vec4f(in.ndc, 1.0, 1.0);
    let direction = normalize(far.xyz / far.w - frame.camera_time.xyz);
    var color = sky_gradient(direction);
    let cover = frame.sun_direction.w;

    let stars = frame.sun_color.w;
    if (stars > 0.0 && direction.y > 0.0) {
        let grid = direction.xz / (direction.y + 0.35) * 230.0;
        let spark = hash21(floor(grid));
        let shape = smoothstep(0.38, 0.0, length(fract(grid) - 0.5));
        color += vec3f(0.9, 0.95, 1.0) * step(0.988, spark) * shape * stars * (0.3 + spark);
    }

    let alignment = dot(direction, frame.sun_direction.xyz);
    let disc = smoothstep(0.99955, 0.99975, alignment) * (1.0 - cover);
    color += frame.disc_color.rgb * disc;

    if (direction.y > 0.01) {
        let plane = direction.xz / (direction.y + 0.12);
        let drift = vec2f(frame.camera_time.w * 0.004, frame.camera_time.w * 0.0015);
        let shape = fbm(plane * 1.3 + drift, 5);
        let edge = mix(0.62, 0.22, cover);
        let density = smoothstep(edge, edge + 0.25, shape) * smoothstep(0.01, 0.16, direction.y);
        let thickness = smoothstep(edge, edge + 0.5, fbm(plane * 1.3 + drift
            + frame.sun_direction.xz * 0.12, 4));
        let bright = frame.sun_color.rgb * mix(0.36, 0.10, cover) + frame.sky_zenith.rgb * 0.55;
        let dark = frame.sky_horizon.rgb * mix(0.62, 0.42, cover);
        color = mix(color, mix(bright, dark, thickness * 0.8), density * 0.92);
    }
    // Everything in the sky lies behind all of the fog.
    let falloff = max(frame.ambient_ground.w, 0.0001);
    let start = exp(-max(frame.camera_time.y, 0.0) * falloff);
    let veil = 1.0 - exp(-frame.sky_horizon.w * start / (falloff * max(direction.y, 0.02)));
    return vec4f(mix(color, sky_gradient(vec3f(direction.x, max(direction.y, 0.02), direction.z)), veil), 1.0);
}
