// Sky irradiance / pi in 3-band real spherical harmonics. All coefficients and
// the GGX-prefiltered cubemap are linear HDR. AO is applied by the caller only
// to these indirect terms, never to the direct sun/lamps.
uniform samplerCube uIblCube;
#ifdef F_FRAME_UBO
#define IBL_SH(i) frameIblCoefficients[i].xyz
#else
uniform int uIblOn,uIblSpecular;
uniform vec3 uIblSH[9];
uniform float uIblGain,uIblMaxLod;
#define IBL_SH(i) uIblSH[i]
#endif
vec3 iblDiffuse(vec3 n) {
    vec3 c=IBL_SH(0)*.282094792;
    c+=IBL_SH(1)*(.488602512*n.y)+IBL_SH(2)*(.488602512*n.z)+IBL_SH(3)*(.488602512*n.x);
    c+=IBL_SH(4)*(1.092548431*n.x*n.y)+IBL_SH(5)*(1.092548431*n.y*n.z);
    c+=IBL_SH(6)*(.315391565*(3.0*n.z*n.z-1.0))+IBL_SH(7)*(1.092548431*n.x*n.z);
    c+=IBL_SH(8)*(.546274215*(n.x*n.x-n.y*n.y));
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
