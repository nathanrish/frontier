// Resolves the HDR scene to the screen: upscale, edge smoothing, bloom, tone mapping.
struct Post {
    texel: vec4f,   // xy one scene texel in UV, z exposure, w saturation
    glow: vec4f,    // x share of bloom, y strength of heat shimmer, z horizon in UV, w seconds
}

@group(0) @binding(0) var<uniform> post: Post;
@group(1) @binding(0) var scene: texture_2d<f32>;
@group(1) @binding(1) var scene_sampler: sampler;
@group(1) @binding(2) var bloom: texture_2d<f32>;
@group(1) @binding(3) var bloom_sampler: sampler;

struct PostOutput {
    @builtin(position) clip: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) index: u32) -> PostOutput {
    let corner = vec2f(f32((index << 1u) & 2u), f32(index & 2u));
    var out: PostOutput;
    out.clip = vec4f(corner * 2.0 - 1.0, 0.0, 1.0);
    out.uv = vec2f(corner.x, 1.0 - corner.y);
    return out;
}

fn tap(uv: vec2f) -> vec3f {
    return textureSampleLevel(scene, scene_sampler, uv, 0.0).rgb;
}

// Tone maps first, so that edges next to very bright pixels are still smoothed.
fn mapped(uv: vec2f) -> vec3f {
    let spread = textureSampleLevel(bloom, bloom_sampler, uv, 0.0).rgb;
    let x = mix(tap(uv), spread, post.glow.x) * post.texel.z;
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), vec3f(0.0), vec3f(1.0));
}

fn luma(color: vec3f) -> f32 {
    return sqrt(dot(color, vec3f(0.299, 0.587, 0.114)));
}

// Hot air near the ground bends the view, most of all just under the horizon.
fn shimmer(uv: vec2f) -> vec2f {
    let below = (uv.y - post.glow.z - 0.015) / 0.055;
    let amount = post.glow.y * exp(-below * below) * 0.0013;
    let time = post.glow.w;
    return uv + amount * vec2f(sin(uv.y * 310.0 + time * 7.0) + sin(uv.y * 173.0 + uv.x * 40.0 - time * 5.0),
                               0.6 * sin(uv.x * 210.0 + time * 6.0));
}

@fragment
fn fs_main(in: PostOutput) -> @location(0) vec4f {
    let t = post.texel.xy;
    let view = shimmer(in.uv);
    let center = mapped(view);
    let nw = luma(mapped(view + vec2f(-0.5, -0.5) * t));
    let ne = luma(mapped(view + vec2f(0.5, -0.5) * t));
    let sw = luma(mapped(view + vec2f(-0.5, 0.5) * t));
    let se = luma(mapped(view + vec2f(0.5, 0.5) * t));
    let low = min(luma(center), min(min(nw, ne), min(sw, se)));
    let high = max(luma(center), max(max(nw, ne), max(sw, se)));
    var color = center;
    if (high - low > max(0.05, high * 0.12)) {
        // FXAA: blur along the edge.
        var direction = vec2f(-((nw + ne) - (sw + se)), (nw + sw) - (ne + se));
        let reduce = max((nw + ne + sw + se) * 0.03125, 0.0078);
        let scale = 1.0 / (min(abs(direction.x), abs(direction.y)) + reduce);
        direction = clamp(direction * scale, vec2f(-8.0), vec2f(8.0)) * t;
        let near = 0.5 * (mapped(view - direction / 6.0) + mapped(view + direction / 6.0));
        let wide = near * 0.5
            + 0.25 * (mapped(view - direction * 0.5) + mapped(view + direction * 0.5));
        let wide_luma = luma(wide);
        color = select(wide, near, wide_luma < low || wide_luma > high);
    }
    let grey = dot(color, vec3f(0.299, 0.587, 0.114));
    color = mix(vec3f(grey), color, post.texel.w);
    let edge = length(in.uv - 0.5);
    color *= 1.0 - 0.35 * smoothstep(0.45, 0.85, edge);
    let encoded = pow(max(color, vec3f(0.0)), vec3f(1.0 / 2.2));
    // Half a step of noise hides banding in the sky.
    let noise = fract(52.9829189 * fract(dot(in.clip.xy, vec2f(0.06711056, 0.00583715)))) - 0.5;
    return vec4f(encoded + noise / 255.0, 1.0);
}
