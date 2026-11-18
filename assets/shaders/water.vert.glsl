#version 330 core
layout(location=0) in vec3 aPos;
uniform mat4 uVP,uModel;
out vec3 vWorld;
invariant gl_Position;
void main(){vec4 world=uModel*vec4(aPos,1.0);vWorld=world.xyz;gl_Position=uVP*world;}
