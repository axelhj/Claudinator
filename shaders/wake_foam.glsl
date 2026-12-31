// Estimate age along each sampled stern segment, so the shoulders
// continue widening across its neighbours. The prop wash disperses
// more quickly than the V-shaped crests on either side.
float sternFoam(float along, float side, float age, float speed, float fp,
                float turbulence, float grain) {
    float t=clamp(age-along/max(1.3,10.*speed),0.,5.);
    float fade=(1.-smoothstep(.48,5.,t))*(1.-smoothstep(3.55,5.,age));
    float reach=1.-smoothstep(.68,2.8,abs(along));
    float radius=.65+.59*t*speed+.32*(turbulence-.5);
    float width=.38+.077*t+.33*min(fp,1.);
    float shoulder=1.-smoothstep(.07,width,abs(side-radius));
    float churn=(1.-smoothstep(0.,2.85,t))*(1.-smoothstep(.12,radius,side));
    float lace=smoothstep(.19,.74,.36*turbulence+.64*grain);
    float foam=.86*shoulder*(.37+.63*lace)+.48*churn*lace;
    return speed*reach*fade*min(foam,.93);
}
