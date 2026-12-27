#version 300 es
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
    vec3 color;
    if (u_shader_mode == 2) {
        color = mix(tex.rgb, 1.0 - tex.rgb, u_invert) * tint;
    } else if (u_shader_mode == 1 || u_unlit == 1) {
        color = tex.rgb * tint;
    } else {
        vec3 n = normalize(v_normal);
        float ndl = max(dot(n, normalize(u_light_dir)), 0.0);
        float shadow = 1.0;
        if (u_shadows_enabled == 1) {
            vec3 sc = v_shadow_pos.xyz / v_shadow_pos.w;
            vec3 suv = sc * 0.5 + 0.5;
            if (suv.x >= 0.0 && suv.x <= 1.0 && suv.y >= 0.0 && suv.y <= 1.0 && suv.z <= 1.0 && suv.z >= 0.0) {
                float bias = max(0.0025 * (1.0 - ndl), 0.0007);
                float lit = 0.0;
                vec2 tx = vec2(u_shadow_texel, u_shadow_texel);
                lit += (suv.z - bias <= texture(u_shadow_map, suv.xy + vec2(-0.5, -0.5) * tx).r) ? 1.0 : 0.0;
                lit += (suv.z - bias <= texture(u_shadow_map, suv.xy + vec2( 0.5, -0.5) * tx).r) ? 1.0 : 0.0;
                lit += (suv.z - bias <= texture(u_shadow_map, suv.xy + vec2(-0.5,  0.5) * tx).r) ? 1.0 : 0.0;
                lit += (suv.z - bias <= texture(u_shadow_map, suv.xy + vec2( 0.5,  0.5) * tx).r) ? 1.0 : 0.0;
                shadow = lit * 0.25;
            }
        }
        vec3 shade = u_ambient + u_light_color * ndl * shadow;
        color = tex.rgb * tint * shade;
    }
    if (u_fog_enabled == 1) {
        float fog_dist = distance(v_world_pos, u_cam_pos);
        float fog_factor = smoothstep(u_fog_range.x, u_fog_range.y, fog_dist);
        color = mix(color, u_fog_color, fog_factor);
    }
    out_color = vec4(color, tex.a * alpha);
}
