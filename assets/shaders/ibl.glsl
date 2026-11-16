// Sky irradiance / pi in 3-band real spherical harmonics. All coefficients and
// the GGX-prefiltered cubemap are linear HDR. AO is applied by the caller only
// to these indirect terms, never to the direct sun/lamps.
uniform int uIblOn,uIblSpecular;
uniform vec3 uIblSH[9];
uniform samplerCube uIblCube;
uniform float uIblGain,uIblMaxLod;
vec3 iblDiffuse(vec3 n) {
    vec3 c=uIblSH[0]*.282094792;
    c+=uIblSH[1]*(.488602512*n.y)+uIblSH[2]*(.488602512*n.z)+uIblSH[3]*(.488602512*n.x);
    c+=uIblSH[4]*(1.092548431*n.x*n.y)+uIblSH[5]*(1.092548431*n.y*n.z);
    c+=uIblSH[6]*(.315391565*(3.0*n.z*n.z-1.0))+uIblSH[7]*(1.092548431*n.x*n.z);
    c+=uIblSH[8]*(.546274215*(n.x*n.x-n.y*n.y));
    return max(c,vec3(0))*uIblGain;
}
vec3 iblSpecular(vec3 n,vec3 v,vec3 f0,float roughness) {
    if(uIblSpecular==0)return vec3(0);
    // Split-sum DFG fit: scale/bias integrate the Fresnel/visibility term while
    // the prefiltered mip supplies the GGX lobe. One cubemap lookup per pixel.
    float nv=max(dot(n,v),0.0);
    vec4 r=roughness*vec4(-1.0,-.0275,-.572,.022)+vec4(1.0,.0425,1.04,-.04);
    float a004=min(r.x*r.x,exp2(-9.28*nv))*r.x+r.y;
    vec2 ab=vec2(-1.04,1.04)*a004+r.zw;
    vec3 radiance=textureLod(uIblCube,reflect(-v,n),roughness*uIblMaxLod).rgb;
    return radiance*max(f0*ab.x+ab.y,vec3(0))*uIblGain;
}
