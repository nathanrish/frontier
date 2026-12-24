struct WaterOutput {
    @builtin(position) clip: vec4f,
    @location(0) world: vec3f,
}

// One large quad at water level, centred on the camera. Terrain hides it everywhere but in the
// river and lakes.
@vertex
fn vs_main(@builtin(vertex_index) index: u32) -> WaterOutput {
    var corners = array<vec2f, 6>(vec2f(-1.0, -1.0), vec2f(-1.0, 1.0), vec2f(1.0, 1.0),
                                  vec2f(-1.0, -1.0), vec2f(1.0, 1.0), vec2f(1.0, -1.0));
    var out: WaterOutput;
    let flat = corners[index] * 3000.0 + frame.camera_time.xz;
    out.world = vec3f(flat.x, 0.0, flat.y);
    out.clip = frame.view_projection * vec4f(out.world, 1.0);
    return out;
}

fn ripple(p: vec2f) -> f32 {
    let t = frame.camera_time.w;
    return value_noise(p * 0.55 + vec2f(0.15, 0.5) * t) + 0.5 * value_noise(p * 1.4 - vec2f(0.4, -0.7) * t)
        + 0.25 * value_noise(p * 3.7 + vec2f(-0.6, 1.1) * t);
}

@fragment
fn fs_main(in: WaterOutput) -> @location(0) vec4f {
    let p = in.world.xz;
    let distance = length(in.world - frame.camera_time.xyz);
    let e = 0.15 + distance * 0.004;
    let h = ripple(p);
    let strength = 0.16 / (1.0 + distance * 0.02);
    let normal = normalize(vec3f((h - ripple(p + vec2f(e, 0.0))) * strength / e, 1.0,
                                 (h - ripple(p + vec2f(0.0, e))) * strength / e));
    let view = normalize(frame.camera_time.xyz - in.world);
    let fresnel = 0.03 + 0.97 * pow(1.0 - max(dot(view, normal), 0.0), 5.0);
    let bounce = reflect(-view, normal);
    let reflection = sky_gradient(normalize(vec3f(bounce.x, abs(bounce.y) + 0.02, bounce.z)));
    let visibility = sun_visibility(in.world, vec3f(0.0, 1.0, 0.0), true);
    let half_vector = normalize(view + frame.sun_direction.xyz);
    let sparkle = pow(max(dot(normal, half_vector), 0.0), 240.0) * 6.0
        * (1.0 - frame.sun_direction.w) * visibility;
    let depth_color = vec3f(0.035, 0.085, 0.075)
        * (frame.sun_color.rgb * 0.5 * visibility + frame.sky_zenith.rgb * 1.6);
    let color = mix(depth_color, reflection, fresnel) + frame.sun_color.rgb * sparkle;
    return vec4f(apply_fog(color, in.world), mix(0.80, 0.98, fresnel));
}
