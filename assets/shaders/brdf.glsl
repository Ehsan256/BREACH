// Metallic/roughness BRDF. Values and lighting stay linear until the HDR composite.
const float PBR_PI = 3.14159265359;
vec3 pbrFresnel(vec3 f0, float cosine) {
    float x = 1.0 - clamp(cosine, 0.0, 1.0);
    float x2 = x*x;
    return f0 + (1.0-f0)*(x2*x2*x);
}
vec3 pbrBrdf(vec3 base, float metal, float rough, vec3 N, vec3 V, vec3 L) {
    vec3 H = normalize(V+L);
    float nv = max(dot(N,V), .001), nl = max(dot(N,L), 0.0);
    float nh = clamp(dot(N,H), 0.0, 1.0), vh = clamp(dot(V,H), 0.0, 1.0);
    float alpha = rough*rough, a2 = alpha*alpha;
    float denominator = nh*nh*(a2-1.0)+1.0;
    float D = a2 / (PBR_PI*max(denominator*denominator, 1e-10));
    float k = (rough+1.0)*(rough+1.0)*.125;
    float visibility = .25 / max((nv*(1.0-k)+k)*(nl*(1.0-k)+k), .00001);
    vec3 F = pbrFresnel(mix(vec3(.04), base, metal), vh);
    return ((1.0-F)*(1.0-metal)*base/PBR_PI + D*visibility*F)*nl;
}

