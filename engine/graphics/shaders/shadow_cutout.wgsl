// Shadows of leaves in the shape of their image. Needs mesh.wgsl.
@group(1) @binding(0) var cutout_images: texture_2d_array<f32>;
@group(1) @binding(1) var cutout_sampler: sampler;

struct CutoutOutput {
    @builtin(position) clip: vec4f,
    @location(0) uv: vec2f,
    @location(1) @interpolate(flat) kind: u32,
}

@vertex
fn vs_shadow_cutout(vertex: MeshVertex, instance: MeshInstance) -> CutoutOutput {
    var out: CutoutOutput;
    out.clip = frame.view_projection * vec4f(place(vertex, instance), 1.0);
    out.uv = vertex.uv;
    out.kind = surface_kind(vertex);
    if (out.kind == TREE) {
        out.kind = TREE_IMAGE;
        out.uv = tree_uv(vertex.uv, instance);
    }
    return out;
}

@fragment
fn fs_shadow_cutout(in: CutoutOutput) {
    let layer = max(in.kind, FIRST_SCANNED) - 1u;
    let alpha = textureSample(cutout_images, cutout_sampler, in.uv, layer).a;
    if (in.kind >= FIRST_CARD && alpha < 0.5) {
        discard;
    }
}
