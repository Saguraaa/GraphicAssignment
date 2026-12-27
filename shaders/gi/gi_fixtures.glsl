// One visibility ray for each contributing fixture at the primary surface.
vec3 localBRDF(Surface s,vec3 V,vec3 L,float angularVariance) {
    vec3 H=safeNormal(V+L);
    float nh=saturate(dot(s.N,H)),nv=max(.001,dot(s.N,V)),nl=max(.001,dot(s.N,L));
    vec3 F0=mix(vec3(.04),s.base,s.metal);
    vec3 F=F0+(1.-F0)*pow(1.-saturate(dot(V,H)),5.);
    // A finite source broadens the specular lobe. A point-sized surrogate
    // otherwise produces isolated bright pixels on the window glass.
    float a2=min(1.,sq(max(.012,s.rough*s.rough))+angularVariance);
    float k=sq(1.+s.rough)*.125;
    float D=a2/(PI*sq(nh*nh*(a2-1.)+1.));
    vec3 spec=D*.25*F/(mix(nv,1.,k)*mix(nl,1.,k));
    return (1.-F)*s.base*(1.-s.metal)/PI+spec;
}

vec3 fixtureLighting(Surface s,vec3 origin,vec3 V,uint salt) {
    vec3 sum=vec3(0);
    for(int i=0;i<fixtureCount;++i) {
        LightSample lamp;
        float variance;
        if(!lampSample(i,origin,s.N,lamp,variance)) continue;
        if(shadows && traceRay(origin,lamp.d,lamp.distance-.001,hash32(salt+uint(i)*719u),true).object!=-1) continue;
        sum+=lamp.power*localBRDF(s,V,lamp.d,variance);
    }
    return sum;
}

vec3 panelLighting(Surface s,vec3 origin,vec3 V,inout uint seed) {
    if(all(lessThanEqual(panelRadiance,vec3(0)))) return vec3(0.);
    vec3 L;
    float dist;
    vec3 power=panelSample(origin,s.N,seed,L,dist);
    if(luminance(power)<=0. || (shadows && traceRay(origin,L,dist-.001,hash32(seed^805u),true).object!=-1))
        return vec3(0.);
    return power*localBRDF(s,V,L,0.);
}
