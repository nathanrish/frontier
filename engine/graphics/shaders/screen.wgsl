// Helpers for passes that cover the screen and read the scene's depth. Needs common.wgsl.
@vertex
fn vs_main(@builtin(vertex_index) index: u32) -> @builtin(position) vec4f {
    let corner = vec2f(f32((index << 1u) & 2u), f32(index & 2u));
    return vec4f(corner * 2.0 - 1.0, 0.0, 1.0);
}

// Distance in front of the camera, in metres.
fn depth_metres(depth: f32) -> f32 {
    let m = frame.inverse_view_projection;
    return 1.0 / max(m[2].w * depth + m[3].w, 1e-6);
}

fn world_at(uv: vec2f, depth: f32) -> vec3f {
    let far = frame.inverse_view_projection * vec4f(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, depth, 1.0);
    return far.xyz / far.w;
}
