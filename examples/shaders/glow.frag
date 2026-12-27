#version 300 es
// Example programmable fragment shader. Custom uniforms (u_glow, u_glow_color)
// are reflected by the engine and set with renderer3d-set-shader-uniform.
precision highp float;
in vec3 v_normal;
in vec3 v_world_pos;
in vec2 v_uv;
in vec4 v_tint;
in vec4 v_shadow_pos;
uniform highp sampler2D u_texture;
uniform highp sampler2D u_shadow_map;
uniform int u_shadows_enabled;
uniform float u_shadow_texel;
uniform int u_triplanar;
uniform int u_has_texture;
uniform vec4 u_color;
uniform int u_shader_mode;
uniform int u_unlit;
uniform float u_invert;
uniform vec2 u_uv_scroll;
uniform vec3 u_ambient;
uniform vec3 u_light_dir;
uniform vec3 u_light_color;
uniform vec3 u_cam_pos;
uniform vec3 u_fog_color;
uniform vec2 u_fog_range;
uniform int u_fog_enabled;
uniform vec3 u_glow_color;
uniform float u_glow;
out vec4 out_color;
void main() {
    vec2 uv = v_uv;
    if (u_triplanar == 1) {
        vec3 an = abs(normalize(v_normal + vec3(0.0, 0.0001, 0.0)));
        if (an.y >= an.x && an.y >= an.z) uv = v_world_pos.xz;
        else if (an.x >= an.z) uv = v_world_pos.zy;
        else uv = v_world_pos.xy;
    }
    uv += ((u_shader_mode == 3) ? u_uv_scroll : vec2(0.0));
    vec4 tex = (u_has_texture == 1) ? texture(u_texture, uv) : vec4(1.0);
    if (tex.a < 0.02) discard;
    vec3 tint = u_color.rgb * v_tint.rgb;
    float alpha = u_color.a * v_tint.a;
    vec3 n = normalize(v_normal);
    float ndl = max(dot(n, normalize(u_light_dir)), 0.0);
    vec3 shade = u_ambient + u_light_color * ndl;
    vec3 color = tex.rgb * tint * shade;
    color += u_glow_color * u_glow * (0.35 + 0.65 * max(0.0, dot(n, normalize(u_cam_pos - v_world_pos))));
    if (u_fog_enabled == 1) {
        float fog_dist = distance(v_world_pos, u_cam_pos);
        float fog_factor = smoothstep(u_fog_range.x, u_fog_range.y, fog_dist);
        color = mix(color, u_fog_color, fog_factor);
    }
    out_color = vec4(color, tex.a * alpha);
}
