#version 450
layout(push_constant) uniform Inputs { vec4 positions01; vec4 position2_uv0; vec4 uv12; } fixture;
layout(location=0) out vec2 uv;
void main(){
    vec2 p=gl_VertexIndex==0?fixture.positions01.xy:(gl_VertexIndex==1?fixture.positions01.zw:fixture.position2_uv0.xy);
    uv=gl_VertexIndex==0?fixture.position2_uv0.zw:(gl_VertexIndex==1?fixture.uv12.xy:fixture.uv12.zw);
    gl_Position=vec4(p.x,-p.y,0.0,1.0);
}
