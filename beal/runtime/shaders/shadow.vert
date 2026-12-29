#version 300 es
precision highp float;
in vec3 a_pos;
in vec4 a_inst0;
in vec4 a_inst1;
in vec4 a_inst2;
in vec4 a_inst3;
uniform mat4 u_light_vp;
uniform vec3 u_offset;
void main() {
    mat4 model = mat4(a_inst0, a_inst1, a_inst2, a_inst3);
    model[3].xyz += u_offset;
    gl_Position = u_light_vp * model * vec4(a_pos, 1.0);
}
