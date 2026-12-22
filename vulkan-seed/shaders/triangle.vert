#version 450
layout(push_constant) uniform Inputs {
    vec4 positions01;
    vec4 position2;
    vec4 color;
} fixture;
layout(location=0) out vec4 paint;

void main() {
    vec2 p = (gl_VertexIndex == 0) ? fixture.positions01.xy :
             (gl_VertexIndex == 1) ? fixture.positions01.zw : fixture.position2.xy;
    // The sample uses a positive-height Vulkan viewport. The fixture's y is up.
    gl_Position = vec4(p.x, -p.y, fixture.position2.z, 1.0);
    paint = fixture.color;
}
