#version 450

#include "animation.shared"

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
    const vec3 normal = normalize(in_normal);

    vec3 light = total_light(in_world_position,
            normal,
            info.hemisphere_light,
            info.directional_light,
            info.point_lights,
            info.spot_lights);

    light = min(light, vec3(2.0));
    const vec4 albedo = texture(diffuse, in_texcoord) * info.tint;
    const vec4 color = vec4(albedo.rgb * light, albedo.a);
    out_color = ps1_fog(info.fog, color, 1.0 / gl_FragCoord.w);
}
