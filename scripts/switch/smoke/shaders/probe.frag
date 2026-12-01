// SPDX-License-Identifier: MIT
#version 450
layout(location=0) in vec3 color;
layout(location=0) out vec4 pixel;
layout(push_constant) uniform Phase { uint index; } phase;
void main() {
    vec3 c = color;
    if (phase.index == 1u) c = c.brg;
    else if (phase.index == 2u) c = c.gbr;
    pixel = vec4(c,1.0);
}
