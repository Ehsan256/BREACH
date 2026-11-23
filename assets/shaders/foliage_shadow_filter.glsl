// Shared Intel-safe PCF structure, copied from the scene filter.
float shadowSingleMap(vec3 wp, vec3 n, float camD){
    if(uShadowOn == 0) return 1.0;
    float ndl = clamp(dot(n, uLightDir), 0.0, 1.0);
    if(ndl <= 0.0) return 0.0;   // facing away from the sun: already unlit, skip the lookup
    float ts = uShadowTexel;
    float texelWorld = uShadowSpan * ts;
    // normal-offset bias: push the lookup off the surface in proportion to the texel footprint
    vec3 off = n * texelWorld * (1.1 + 2.4 * (1.0 - ndl));
    vec3 p = (uShadowVP * vec4(wp + off, 1.0)).xyz * 0.5 + 0.5;
    if(p.x < 0.002 || p.x > 0.998 || p.y < 0.002 || p.y > 0.998 || p.z > 1.0) return 1.0;
    float bias = 0.00018 + 0.00045 * (1.0 - ndl);
    float z = p.z - bias;
    // camera-fit box: fade the shadow out towards the box edge instead of a hard cut
    vec2 e2 = abs(p.xy * 2.0 - 1.0);
    float edge = uShadowFit * smoothstep(0.80, 0.98, max(e2.x, e2.y));
    const vec2 pd[12] = vec2[](
        vec2(-0.326, -0.406), vec2(-0.840, -0.074), vec2(-0.696,  0.457), vec2(-0.203,  0.621),
        vec2( 0.962, -0.195), vec2( 0.473, -0.480), vec2( 0.519,  0.767), vec2( 0.185, -0.893),
        vec2( 0.507,  0.064), vec2( 0.896,  0.412), vec2(-0.322, -0.933), vec2(-0.792, -0.598));
    float ang = ign(gl_FragCoord.xy) * 6.2831853;
    float cs = cos(ang), sn = sin(ang);
    mat2 rot = mat2(cs, sn, -sn, cs);
    float rad = 1.55;
    // fewer taps on lower quality and for distant pixels (shadow detail is invisible there)
    int taps = uShadowTaps;
    if(camD > uShadowLod.y) taps = min(taps, 2);
    else if(camD > uShadowLod.x) taps = min(taps, 5);
    if(taps <= 1) return mix(texture(uShadowMap, vec3(p.xy, z)), 1.0, edge);
    float sum = 0.0;
    for(int i = 0; i < taps; i++){
        vec2 o = rot * pd[i] * rad * ts;
        sum += texture(uShadowMap, vec3(p.xy + o, z));
    }
    return mix(sum / float(taps), 1.0, edge);
}

// Cascade selection diverges per fragment. The non-mipmapped atlas must use
// explicit base-level lookups; implicit derivatives are undefined in that flow.
// Atlas PCF retains the early-return / function-level-loop form of the Intel
// single-map kernel. Clamp taps inside each tile, including hardware PCF's rim.
float shadowCascade(vec3 wp,vec3 n,float camD,int cascade){
    float ndl=clamp(dot(n,uLightDir),0.0,1.0);
    if(ndl<=0.0)return 0.0;
    vec4 info=uCascadeSample[cascade],rect=uCascadeRect[cascade];
    vec3 off=n*min(info.x*(.8+1.5*(1.0-ndl)),.12);
    vec3 p=(uCascadeVP[cascade]*vec4(wp+off,1.0)).xyz*.5+.5;
    if(p.x<0.0||p.x>1.0||p.y<0.0||p.y>1.0||p.z<0.0||p.z>1.0)return 1.0;
    float z=p.z-(.00007+.00016*(1.0-ndl))*info.y;
    vec2 uv=p.xy*rect.xy+rect.zw;
    vec2 stepUV=rect.xy*info.w;
    vec2 low=rect.zw+stepUV*.5,high=rect.zw+rect.xy-stepUV*.5;
    const vec2 pd[12]=vec2[](
        vec2(-.326,-.406),vec2(-.840,-.074),vec2(-.696,.457),vec2(-.203,.621),
        vec2(.962,-.195),vec2(.473,-.480),vec2(.519,.767),vec2(.185,-.893),
        vec2(.507,.064),vec2(.896,.412),vec2(-.322,-.933),vec2(-.792,-.598));
    float ang=ign(gl_FragCoord.xy)*6.2831853;
    float cs=cos(ang),sn=sin(ang);mat2 rot=mat2(cs,sn,-sn,cs);
    int taps=uShadowTaps;
    if(camD>uShadowLod.y)taps=min(taps,2);
    else if(camD>uShadowLod.x)taps=min(taps,5);
    if(taps<=1)return textureLod(uShadowMap,vec3(clamp(uv,low,high),z),0.0);
    float sum=0.0;
    for(int i=0;i<taps;i++){
        // Keep a constant kernel radius: making this a division/clamp of the
        // cascade footprint produced repeatable black captures on UHD 730.
        vec2 o=rot*pd[i]*1.55*stepUV;
        sum+=textureLod(uShadowMap,vec3(clamp(uv+o,low,high),z),0.0);
    }
    return sum/float(taps);
}
float shadowCalc(vec3 wp,vec3 n,float camD){
    if(uShadowOn==0)return 1.0;
    if(uCascadeCount==0)return shadowSingleMap(wp,n,camD);
    float depth=dot(wp-uViewPos,uCascadeForward);
    int cascade=0;
    if(depth>uCascadeSplits.x)cascade=1;
    if(uCascadeCount>2&&depth>uCascadeSplits.y)cascade=2;
    if(uCascadeCount>3&&depth>uCascadeSplits.z)cascade=3;
    cascade=min(cascade,uCascadeCount-1);
    float end=uCascadeSplits[cascade],blend=uCascadeSample[cascade].z;
    if(depth>=end&&cascade==uCascadeCount-1)return 1.0;
    float shade=shadowCascade(wp,n,camD,cascade);
    if(depth<=blend)return shade;
    float next=1.0;
    if(cascade+1<uCascadeCount)next=shadowCascade(wp,n,camD,cascade+1);
    return mix(shade,next,smoothstep(blend,end,depth));
}
