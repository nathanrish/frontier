// Colours a body. Hair and hems are cut out along the image, and seen from both sides.
@fragment
fn fs_skinned(in: MeshOutput, @builtin(front_facing) front: bool) -> @location(0) vec4f {
    let layer = max(in.kind, FIRST_SCANNED) - 1u;
    let alpha = textureSample(scan_colors, scan_sampler, in.uv, layer).a;
    if (in.kind >= PERSON && alpha < 0.5) {
        discard;
    }
    var seen = in;
    if (!front) {
        seen.normal = -in.normal;
    }
    return surface(seen);
}
