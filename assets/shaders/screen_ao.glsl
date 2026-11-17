uniform sampler2D uScreenAO;
uniform int uScreenAOOn;
uniform vec2 uScreenAOInvSize,uScreenAODepth,uScreenAOMaxUv;
float screenAmbientOcclusion() {
    if(uScreenAOOn==0)return 1.0;
    vec2 sampleAO=texture(uScreenAO,min(gl_FragCoord.xy*uScreenAOInvSize,uScreenAOMaxUv)).rg;
    float depth=uScreenAODepth.y/(gl_FragCoord.z*2.0-1.0+uScreenAODepth.x);
    // Depth-only AO cannot describe a leaf/actor in front of the prepass. Reject
    // that background AO instead of projecting dark silhouettes onto the leaf.
    float tolerance=.06+depth*.005;
    return abs(sampleAO.g-depth)<tolerance?clamp(sampleAO.r,.25,1.0):1.0;
}
float screenCombineBakedAO(float baked,float screenAO) {
    // Relax baked geometry AO only where the screen pass actually contributes.
    // Contact beneath instanced objects absent from opaque depth stays intact.
    float overlap=.35*clamp((1.0-screenAO)*4.0,0.0,1.0);
    return mix(baked,1.0,overlap)*screenAO;
}
