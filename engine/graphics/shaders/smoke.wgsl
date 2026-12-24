struct SmokeInstance {
    @location(3) position: vec3f,
    @location(4) shape: vec3f,      // x metres across, y brightness of its own (0 is lit by the sun)
    @location(5) traits: vec4f,     // x a number that makes this puff unlike the others
    @location(6) tint: vec4f,       // rgb, a opacity
}

struct SmokeOutput {
    @builtin(position) clip: vec4f,
    @location(0) world: vec3f,
    @location(1) corner: vec2f,
    @location(2) @interpolate(flat) tint: vec4f,
    @location(3) @interpolate(flat) traits: vec2f, // glow, seed
    @location(4) @interpolate(flat) right: vec3f,
    @location(5) @interpolate(flat) up: vec3f,
}

// A soft puff that always faces the camera.
@vertex
fn vs_main(@builtin(vertex_index) index: u32, puff: SmokeInstance) -> SmokeOutput {
    var corners = array<vec2f, 6>(vec2f(-1.0, -1.0), vec2f(1.0, -1.0), vec2f(1.0, 1.0),
                                  vec2f(-1.0, -1.0), vec2f(1.0, 1.0), vec2f(-1.0, 1.0));
    let away = normalize(puff.position - frame.camera_time.xyz + vec3f(0.0001, 0.0, 0.0));
    let right = normalize(cross(away, vec3f(0.0, 1.0, 0.0)));
    let up = cross(right, away);
    var out: SmokeOutput;
    let corner = corners[index];
    out.world = puff.position + (right * corner.x + up * corner.y) * puff.shape.x * 0.5;
    out.clip = frame.view_projection * vec4f(out.world, 1.0);
    out.corner = corner;
    out.tint = puff.tint;
    out.traits = vec2f(puff.shape.y, puff.traits.x);
    out.right = right;
    out.up = up;
    return out;
}

@fragment
fn fs_main(in: SmokeOutput) -> @location(0) vec4f {
    let radius = length(in.corner);
    let seed = vec2f(in.traits.y * 37.0, in.traits.y * 91.0);
    let billow = fbm(in.corner * 1.9 + seed, 4);
    // The edge is eaten away by the pattern, so no two puffs share an outline.
    let density = smoothstep(0.0, 0.55, 1.0 - radius - (0.95 - billow * 1.9) * 0.42);
    let alpha = density * in.tint.a * smoothstep(1.0, 0.8, radius);
    if (alpha < 0.004) {
        discard;
    }
    let albedo = in.tint.rgb * 2.0 * (0.72 + 0.55 * billow);
    let glowing = albedo * in.traits.x * (0.35 + 1.5 * density * billow);
    let away = cross(in.up, in.right);
    let depth = sqrt(max(1.0 - radius * radius, 0.0));
    let normal = normalize(in.right * in.corner.x + in.up * (in.corner.y + (billow - 0.5) * 0.8)
        - away * (depth + 0.2));
    let facing = 0.5 + 0.5 * dot(normal, frame.sun_direction.xyz);
    let visibility = sun_visibility(in.world, frame.sun_direction.xyz, false);
    let sunlight = frame.sun_color.rgb * facing * facing * mix(0.35, 0.85, visibility)
        * (1.0 - 0.75 * frame.sun_direction.w);
    let skylight = mix(frame.ambient_ground.rgb, mix(frame.sky_horizon.rgb, frame.sky_zenith.rgb, 0.4),
                       0.5 + 0.5 * normal.y);
    let lit = albedo * (sunlight + skylight * 0.8);
    let color = select(lit, glowing, in.traits.x > 0.0);
    return vec4f(apply_fog(color, in.world), alpha);
}
