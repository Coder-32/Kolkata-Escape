void MAIN()
{
    float idx = clamp(floor(UV1.x + 0.001), 0.0, 15.0);
    float hNorm = clamp((UV1.x - idx) / 0.45, 0.0, 1.0);
    float row = floor(idx * 0.25);
    float col = idx - row * 4.0;

    float margin = 2.0 / 2048.0;
    float spanU = 0.25 - 2.0 * margin;
    float spanV = 0.25 - 2.0 * margin;

    vec2 cellOrigin = vec2(col * 0.25, (3.0 - row) * 0.25);
    vec2 fuv = fract(UV0);
    vec2 atlasUV = cellOrigin + margin + fuv * vec2(spanU, spanV);

    vec2 gradX = dFdx(UV0) * vec2(spanU, spanV);
    vec2 gradY = dFdy(UV0) * vec2(spanU, spanV);

    vec3 albedo = pow(textureGrad(uBase, atlasUV, gradX, gradY).rgb, vec3(2.2));
    float roughVal = textureGrad(uRough, atlasUV, gradX, gradY).r;
    vec3 nTex = textureGrad(uNorm, atlasUV, gradX, gradY).xyz * 2.0 - 1.0;

    // Per-window bay & floor deterministic hash for realistic window-to-window variety
    vec2 winCell = vec2(floor(UV0.x * 2.0), floor(UV0.y));
    float winHash = fract(sin(dot(winCell, vec2(12.9898, 78.233)) + idx * 19.31) * 43758.5453);
    float winHash2 = fract(sin(dot(winCell, vec2(39.346, 11.135)) + idx * 7.13) * 24634.6345);
    float isGlass = 1.0 - smoothstep(0.24, 0.36, roughVal);
    if (isGlass > 0.01) {
        // Vary glass darkness/sky reflection and add muted curtains in a fraction of windows
        float glassBright = mix(0.55, 1.55, winHash);
        vec3 glassCol = albedo * glassBright + vec3(0.015, 0.020, 0.026) * winHash;
        if (winHash2 > 0.62 && fuv.x > 0.42) {
            vec3 curtainCol = mix(vec3(0.14, 0.12, 0.09), vec3(0.10, 0.12, 0.13), fract(winHash * 7.0));
            glassCol = mix(glassCol, curtainCol, 0.65);
        }
        albedo = mix(albedo, glassCol, isGlass);
    }

    // Subtle per-building tint on matte wall surfaces (skip dark reflective glass)
    albedo *= mix(vec3(1.0), VAR_COLOR.rgb, smoothstep(0.28, 0.50, roughVal));

    // Lowest 1.5 m grime splashback band + subtle top dirt gradient
    float grimeLimit = 1.45 + 0.22 * sin(UV0.x * 7.3) + 0.12 * cos(UV0.x * 17.7);
    float baseGrime = 1.0 - smoothstep(0.0, grimeLimit, UV1.y);
    float topDirt = smoothstep(0.68, 1.0, hNorm) * 0.22;
    float grimeAmt = clamp(baseGrime * 0.62 + topDirt, 0.0, 0.72);
    albedo = mix(albedo, vec3(0.19, 0.18, 0.16), grimeAmt * smoothstep(0.26, 0.45, roughVal));

    BASE_COLOR = vec4(albedo, 1.0);
    ROUGHNESS = clamp(roughVal + baseGrime * 0.12, 0.15, 0.98);
    METALNESS = mix(0.05, 0.0, smoothstep(0.25, 0.45, roughVal));

    // Perturb world normal in tangent frame along wall surface
    vec3 n = normalize(NORMAL);
    vec3 upRef = abs(n.y) > 0.98 ? vec3(0.0, 0.0, 1.0) : vec3(0.0, 1.0, 0.0);
    vec3 tangent = normalize(cross(upRef, n));
    vec3 bitangent = normalize(cross(n, tangent));
    NORMAL = normalize(n + tangent * (nTex.x * 0.85) + bitangent * (nTex.y * 0.85));
}
