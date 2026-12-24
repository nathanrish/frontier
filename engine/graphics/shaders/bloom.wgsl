// Spreads bright light over its surroundings: shrink the picture in steps, then add the steps back
// together from the smallest up.
struct Post {
    texel: vec4f,   // xy one texel of the first texture in UV
}

@group(0) @binding(0) var<uniform> post: Post;
@group(1) @binding(0) var source: texture_2d<f32>;
@group(1) @binding(1) var source_sampler: sampler;
@group(1) @binding(2) var same: texture_2d<f32>;
@group(1) @binding(3) var same_sampler: sampler;

struct BloomOutput {
    @builtin(position) clip: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) index: u32) -> BloomOutput {
    let corner = vec2f(f32((index << 1u) & 2u), f32(index & 2u));
    var out: BloomOutput;
    out.clip = vec4f(corner * 2.0 - 1.0, 0.0, 1.0);
    out.uv = vec2f(corner.x, 1.0 - corner.y);
    return out;
}

fn tap(uv: vec2f) -> vec3f {
    return min(textureSampleLevel(source, source_sampler, uv, 0.0).rgb, vec3f(14.0));
}

@fragment
fn fs_down(in: BloomOutput) -> @location(0) vec4f {
    let t = post.texel.xy;
    let near = tap(in.uv + t * vec2f(-1.0, -1.0)) + tap(in.uv + t * vec2f(1.0, -1.0))
        + tap(in.uv + t * vec2f(-1.0, 1.0)) + tap(in.uv + t * vec2f(1.0, 1.0));
    return vec4f(near * 0.25, 1.0);
}

@fragment
fn fs_up(in: BloomOutput) -> @location(0) vec4f {
    let t = post.texel.xy;
    let wide = tap(in.uv + t * vec2f(-1.0, 0.0)) + tap(in.uv + t * vec2f(1.0, 0.0))
        + tap(in.uv + t * vec2f(0.0, -1.0)) + tap(in.uv + t * vec2f(0.0, 1.0))
        + 2.0 * (tap(in.uv + t * vec2f(-0.5, -0.5)) + tap(in.uv + t * vec2f(0.5, 0.5)));
    let own = textureSampleLevel(same, same_sampler, in.uv, 0.0).rgb;
    return vec4f(mix(own, wide / 8.0, 0.55), 1.0);
}
