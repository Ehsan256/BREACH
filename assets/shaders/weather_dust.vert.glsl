#version 330 core
layout(location=0) in vec3 aPos;
layout(location=8) in vec4 iMatrix0;
layout(location=9) in vec4 iMatrix1;
layout(location=10) in vec4 iMatrix2;
layout(location=11) in vec4 iMatrix3;
layout(location=13) in vec4 iParams;
uniform mat4 uVP;
out vec2 vUV;
out float vOpacity;
void main(){
    vUV=aPos.xy;vOpacity=iParams.x;
    gl_Position=uVP*mat4(iMatrix0,iMatrix1,iMatrix2,iMatrix3)*vec4(aPos,1.0);
}
