void MAIN()
{
    vec2 uvConcrete = vec2(UV0.x * 0.866025 - UV0.y * 0.5,
                           UV0.x * 0.5 + UV0.y * 0.866025) / 3.0;
    vec2 uvEarth = UV0 / 2.8;

    vec3 mCoarse = texture(uMaskMap, UV0 / 64.0).rgb;
    vec3 mMedium = texture(uMaskMap, vec2(UV0.x * 0.707 - UV0.y * 0.707,
                                          UV0.x * 0.707 + UV0.y * 0.707) / 22.0).rgb;

    // Urban Kolkata Ground Reconstruction:
    // Predominantly weathered urban concrete & residential paving instead of desert sand,
    // with subtle courtyard moss/grass tints and occasional earth verges.
    float pavingMask = smoothstep(0.22, 0.55, mCoarse.r * 0.55 + mMedium.g * 0.45);
    float greenTintMask = smoothstep(0.60, 0.85, mCoarse.g * 0.55 + mMedium.b * 0.45);

    vec3 colEarth = pow(texture(uBaseA, uvEarth).rgb, vec3(2.2)) * vec3(0.68, 0.70, 0.64);
    vec3 colConcrete = pow(texture(uBaseB, uvConcrete).rgb, vec3(2.2)) * vec3(0.88, 0.89, 0.88);
    vec3 colTurf = colEarth * vec3(0.72, 0.92, 0.65);

    vec3 col = mix(colEarth, colConcrete, mix(0.62, 0.96, pavingMask));
    col = mix(col, colTurf, greenTintMask * 0.38);
    BASE_COLOR = vec4(col, 1.0);

    float roughA = texture(uRoughA, uvEarth).r;
    float roughB = texture(uRoughB, uvConcrete).r;
    ROUGHNESS = clamp(mix(roughA, roughB, pavingMask), 0.68, 0.96);
    METALNESS = 0.0;

    vec3 nA = texture(uNormA, uvEarth).xyz * 2.0 - 1.0;
    vec3 nB = texture(uNormB, uvConcrete).xyz * 2.0 - 1.0;
    vec3 nMix = normalize(mix(nA, nB, pavingMask));
    NORMAL = normalize(vec3(nMix.x * 0.20, nMix.z, -nMix.y * 0.20));
}
