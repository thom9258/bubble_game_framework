#version 450

#include "texture.shared"

layout(location = 0) in vec2 in_texcoord;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec3 in_world_position;

layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0, std140) uniform InfoBlock
{
	Info info;
};

layout(set = 1, binding = 0) 
uniform sampler2D diffuse;

void main() {
    const vec4 albedo = texture(diffuse, in_texcoord);
    if (albedo.a < 0.01) {
        discard;
    }

    vec3 normal = normalize(in_normal);
    if (!gl_FrontFacing) {
        normal = -normal;
    }

    vec3 light = hemisphere_light(info.hemisphere_light, normal);
    light += directional_light(info.directional_light, normal);

    for (int i = 0; i < BUBBLE_MAX_POINTLIGHTS; i++) {
        light += point_light(info.point_lights[i], normal, in_world_position);
    }

    for (int i = 0; i < BUBBLE_MAX_SPOTLIGHTS; i++) {
        light += spot_light(info.spot_lights[i], normal, in_world_position);
    }

    light = min(light, vec3(2.0));
    const vec4 color = vec4(albedo.rgb * light, albedo.a);
    out_color = ps1_fog(info.fog, color, 1.0 / gl_FragCoord.w);
}
