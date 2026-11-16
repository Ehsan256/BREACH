#ifdef F_LIGHTS
uniform int uPointCount;
uniform vec4 uPointPos[12];
uniform vec3 uPointColor[12],uSpotPos,uSpotDir;
uniform float uSpotI;
vec3 localPbrLights(vec3 base,float metal,float rough,vec3 N,vec3 V,vec3 world) {
    vec3 color=vec3(0);
    for(int i=0;i<uPointCount;i++) {
        vec3 delta=uPointPos[i].xyz-world;float distanceToLight=length(delta);
        float attenuation=clamp(1.0-distanceToLight/max(uPointPos[i].w,.001),0.0,1.0);
        color+=pbrBrdf(base,metal,rough,N,V,delta/max(distanceToLight,.001))*uPointColor[i]*(PBR_PI*1.5*attenuation*attenuation);
    }
    if(uSpotI>0.0) {
        vec3 delta=uSpotPos-world;float distanceToLight=length(delta);vec3 L=delta/max(distanceToLight,.001);
        float cone=smoothstep(.84,.955,dot(-L,uSpotDir));
        float attenuation=clamp(1.6-distanceToLight/28.0,0.0,1.0)/(1.0+.045*distanceToLight*distanceToLight);
        color+=pbrBrdf(base,metal,rough,N,V,L)*vec3(1,.93,.78)*(PBR_PI*4.2*cone*attenuation*uSpotI);
    }
    return color;
}
#endif
