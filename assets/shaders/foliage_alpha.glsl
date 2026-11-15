float foliageNoise(vec2 p){return fract(52.9829189*fract(dot(p,vec2(.06711056,.00583715))));}
void foliageCoverage(float alpha) {
    float threshold=foliageNoise(gl_FragCoord.xy+vec2(vSeed*37.0,vSeed*19.0));
    if(vParams.y>.5 ? threshold<vParams.x : threshold>=vParams.x)discard;
    if(uCutout==1) {
        float coverage=clamp((alpha-.30)/.40,0.0,1.0);
        if(foliageNoise(gl_FragCoord.xy+vec2(17.17+vSeed,91.91-vSeed))>=coverage)discard;
    }
}
