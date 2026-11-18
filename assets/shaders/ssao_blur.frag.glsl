#version 330 core
uniform sampler2D uAO;
uniform vec2 uViewport,uTextureSize;
layout(location=0) out vec2 frag;
void main() {
    vec2 pixel=1.0/uTextureSize;
    vec2 uv=gl_FragCoord.xy/uTextureSize;
    vec2 center=textureLod(uAO,uv,0.0).rg;
    vec2 low=.5/uTextureSize,high=(uViewport-.5)/uTextureSize;
    float total=0.0,weightSum=0.0;
    for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++) {
        vec2 value=textureLod(uAO,clamp(uv+vec2(x,y)*pixel,low,high),0.0).rg;
        float difference=(value.g-center.g)/max(.04,center.g*.01);
        float weight=(x==0&&y==0?1.0:.65)/(1.0+difference*difference*16.0);
        total+=value.r*weight;weightSum+=weight;
    }
    frag=vec2(total/max(weightSum,.001),center.g);
}
