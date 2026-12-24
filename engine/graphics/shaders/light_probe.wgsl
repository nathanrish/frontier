// Half-size pass: light scattered towards the camera by hazy air (rgb), and how much skylight
// reaches each point past its surroundings (a). Needs common, lighting and screen.
@group(1) @binding(2) var scene_depth: texture_depth_2d;

fn load_depth(uv: vec2f) -> f32 {
    let size = vec2f(textureDimensions(scene_depth));
    let pixel = clamp(uv * size, vec2f(0.0), size - 1.0);
    return textureLoad(scene_depth, vec2i(pixel), 0);
}

fn lit_air(position: vec3f) -> f32 {
    let distance = length(position - frame.camera_time.xyz);
    var index = 2;
    if (distance < frame.cascade_ends.x) {
        index = 0;
    } else if (distance < frame.cascade_ends.y) {
        index = 1;
    }
    let clip = frame.shadow_matrices[index] * vec4f(position, 1.0);
    let local = clamp(vec2f(clip.x * 0.5 + 0.5, 0.5 - clip.y * 0.5), vec2f(0.002), vec2f(0.998));
    return textureSampleCompareLevel(shadow_atlas, shadow_sampler,
                                     vec2f((local.x + f32(index)) / 3.0, local.y), clip.z);
}

fn occlusion(uv: vec2f, depth: f32, origin: vec3f, noise: f32) -> f32 {
    let size = vec2f(textureDimensions(scene_depth));
    let step = 1.0 / size;
    // The nearer neighbour on each side avoids false normals at silhouettes.
    let r = load_depth(uv + vec2f(step.x, 0.0));
    let l = load_depth(uv - vec2f(step.x, 0.0));
    let d = load_depth(uv + vec2f(0.0, step.y));
    let u = load_depth(uv - vec2f(0.0, step.y));
    let dx = select(origin - world_at(uv - vec2f(step.x, 0.0), l),
                    world_at(uv + vec2f(step.x, 0.0), r) - origin, abs(r - depth) < abs(l - depth));
    let dy = select(origin - world_at(uv - vec2f(0.0, step.y), u),
                    world_at(uv + vec2f(0.0, step.y), d) - origin, abs(d - depth) < abs(u - depth));
    let normal = normalize(cross(dy, dx));
    let metres = depth_metres(depth);
    let vp = frame.view_projection;
    let zoom = vec2f(length(vec3f(vp[0].x, vp[1].x, vp[2].x)), length(vec3f(vp[0].y, vp[1].y, vp[2].y)));
    let reach = 1.1;
    let spread = min(zoom * 0.5 * reach / metres, vec2f(0.16));
    var blocked = 0.0;
    for (var i = 0; i < 10; i++) {
        let t = (f32(i) + 0.5) / 10.0;
        let angle = (f32(i) * 2.4 + noise * 6.2832);
        let at = uv + vec2f(cos(angle), sin(angle)) * spread * t;
        let towards = world_at(at, load_depth(at)) - origin;
        let squared = dot(towards, towards);
        let near = max(1.0 - squared / (reach * reach), 0.0);
        blocked += near * max(dot(towards, normal) - 0.012 * metres * 0.2 - 0.015, 0.0) / (squared + 0.02) * 0.45;
    }
    let open = clamp(1.0 - blocked * 0.42, 0.0, 1.0);
    return mix(open, 1.0, smoothstep(50.0, 90.0, metres));
}

@fragment
fn fs_main(@builtin(position) clip: vec4f) -> @location(0) vec4f {
    let half_size = ceil(vec2f(textureDimensions(scene_depth)) * 0.5);
    let uv = clip.xy / half_size;
    let depth = load_depth(uv);
    let noise = fract(52.9829189 * fract(dot(clip.xy, vec2f(0.06711056, 0.00583715))));
    let origin = world_at(uv, min(depth, 0.99999));
    var open = 1.0;
    if (depth < 1.0) {
        open = occlusion(uv, depth, origin, noise);
    }

    let eye = frame.camera_time.xyz;
    let ray = origin - eye;
    let far = length(ray);
    let direction = ray / max(far, 0.001);
    let reach = min(far, frame.cascade_ends.z * 0.95);
    let align = dot(direction, frame.sun_direction.xyz);
    let g = 0.68;
    let phase = (1.0 - g * g) / pow(1.0 + g * g - 2.0 * g * align, 1.5) * 0.08 + 0.035;
    let low_sun = 1.0 - smoothstep(0.10, 0.55, frame.sun_direction.y);
    let thickness = (0.0011 + 0.0032 * low_sun + frame.sky_horizon.w * 0.5) * (1.0 - 0.85 * frame.sun_direction.w);
    var glow = 0.0;
    const STEPS = 14;
    for (var i = 0; i < STEPS; i++) {
        // Steps grow with distance, so nearby shafts stay sharp.
        let a = (f32(i) + noise) / f32(STEPS);
        let at = eye + direction * (reach * a * a);
        let width = reach * 2.0 * a / f32(STEPS);
        glow += lit_air(at) * exp(-max(at.y, 0.0) * 0.014) * width;
    }
    return vec4f(frame.sun_color.rgb * (glow * thickness * phase), open);
}
