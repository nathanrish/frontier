@fragment
fn fs_main(in: MeshOutput) -> @location(0) vec4f {
    let normal = normalize(in.normal);
    let translucency = select(0.0, 0.35, in.color.a > 0.0);
    return vec4f(apply_fog(shade(in.color.rgb, normal, in.world, translucency), in.world), 1.0);
}
