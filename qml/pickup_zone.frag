void MAIN()
{
    float dist = length(UV1 - uPlayerPos.xz);
    float pulse = 0.5 + 0.5 * sin(uTime * 2.4);
    bool isPrimary = (VAR_COLOR.a > 0.85);
    vec3 baseCol = VAR_COLOR.rgb;

    // 1. Ground-following filled disc + bright edge ring + progress sweep (UV0.y <= 1.2)
    if (UV0.y <= 1.2) {
        float fade600 = 1.0 - smoothstep(460.0, 620.0, dist);
        if (!isPrimary) {
            fade600 *= (1.0 - smoothstep(48.0, 62.0, dist));
        }

        float r = clamp(UV0.x, 0.0, 1.0);
        float ang = clamp(UV0.y, 0.0, 1.0);

        float fillAlpha = 0.22 + 0.06 * pulse;
        float edgeRing = smoothstep(0.86, 0.94, r);
        float innerTrack = smoothstep(0.66, 0.71, r) * (1.0 - smoothstep(0.83, 0.86, r));

        float alpha = mix(fillAlpha, 0.90, edgeRing);
        vec3 col = mix(baseCol * 1.10, baseCol * 1.50, edgeRing);

        if (isPrimary && uDwellProgress > 0.005) {
            float swept = step(ang, uDwellProgress);
            alpha = max(alpha, innerTrack * mix(0.20, 0.95, swept));
            col = mix(col, vec3(1.0, 0.98, 0.85) * 1.5, innerTrack * swept);
        }

        BASE_COLOR = vec4(0.0, 0.0, 0.0, alpha * fade600);
        EMISSIVE_COLOR = col * alpha * fade600;
        ROUGHNESS = 1.0;
        METALNESS = 0.0;
        return;
    }

    // 2. 80 m tall vertical beam (1.8 <= UV0.y <= 3.2, hNorm in 0..1)
    if (UV0.y <= 3.2) {
        float h = clamp(UV0.y - 2.0, 0.0, 1.0);
        float distFade = isPrimary
                             ? (1.0 - smoothstep(1300.0, 1550.0, dist))
                             : (1.0 - smoothstep(48.0, 62.0, dist));
        float vertFade = pow(1.0 - h, 1.45);
        float shimmer = 0.80 + 0.20 * pulse;
        float alpha = 0.44 * vertFade * shimmer * distFade;

        BASE_COLOR = vec4(0.0, 0.0, 0.0, alpha);
        EMISSIVE_COLOR = baseCol * 1.45 * alpha;
        ROUGHNESS = 1.0;
        METALNESS = 0.0;
        return;
    }

    // 3. GPS path ribbon (UV0.y > 3.5)
    float gpsPulse = 0.82 + 0.18 * sin(uTime * 3.0 - (UV0.y - 4.0) * 0.15);
    float ribbonAlpha = 0.72 * gpsPulse;
    BASE_COLOR = vec4(0.0, 0.0, 0.0, ribbonAlpha);
    EMISSIVE_COLOR = baseCol * 1.25 * ribbonAlpha;
    ROUGHNESS = 1.0;
    METALNESS = 0.0;
}
