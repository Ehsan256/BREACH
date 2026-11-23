#version 330 core
in vec2 vUV;
in float vOpacity;
uniform vec3 uTint;
uniform int uTonemap;
out vec4 frag;
vec3 tone(vec3 c){return clamp((c*(2.51*c+.03))/(c*(2.43*c+.59)+.14),0.0,1.0);}
void main(){
    float alpha=vOpacity*exp(-dot(vUV,vUV)*5.5);
    if(alpha<.002)discard;
    vec3 color=uTint;
    if(uTonemap==1)color=pow(tone(color*1.15),vec3(.4545));
    frag=vec4(color,alpha);
}
