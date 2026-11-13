void MAIN()
{
    vec2 uvA = UV0 / 2.4;
    vec2 uvB = vec2(UV0.x * 0.866025 - UV0.y * 0.5,
                    UV0.x * 0.5 + UV0.y * 0.866025) / 3.2;

    // Multi-scale irregular patches (coarse plot variation + concrete/dirt patches)
    vec3 mCoarse = texture(uMaskMap, UV0 / 72.0).rgb;
    vec3 mMedium = texture(uMaskMap, vec2(UV0.x * 0.707 - UV0.y * 0.707,
                                          UV0.x * 0.707 + UV0.y * 0.707) / 26.0).rgb;

    float concreteMask = smoothstep(0.36, 0.66, mCoarse.r * 0.62 + mMedium.g * 0.38);
    float darkDirtPatch = smoothstep(0.56, 0.78, mCoarse.g * 0.50 + mMedium.b * 0.50);
    float lightSlabPatch = smoothstep(0.58, 0.78, mCoarse.b * 0.45 + mMedium.r * 0.55);

    vec3 colEarth = pow(texture(uBaseA, uvA).rgb, vec3(2.2));
    vec3 colConcrete = pow(texture(uBaseB, uvB).rgb, vec3(2.2));

    vec3 col = mix(colEarth, colConcrete, concreteMask);
    // Subtle darker earth depressions and lighter worn concrete patches between buildings
    col = mix(col, colEarth * vec3(0.74, 0.73, 0.70), darkDirtPatch * 0.65);
    col = mix(col, colConcrete * vec3(1.12, 1.11, 1.09), lightSlabPatch * 0.50);
    BASE_COLOR = vec4(col, 1.0);

    float roughA = texture(uRoughA, uvA).r;
    float roughB = texture(uRoughB, uvB).r;
    ROUGHNESS = clamp(mix(roughA, roughB, concreteMask) + darkDirtPatch * 0.05 - lightSlabPatch * 0.06, 0.65, 0.98);
    METALNESS = 0.0;

    vec3 nA = texture(uNormA, uvA).xyz * 2.0 - 1.0;
    vec3 nB = texture(uNormB, uvB).xyz * 2.0 - 1.0;
    vec3 nMix = normalize(mix(nA, nB, concreteMask));
    NORMAL = normalize(vec3(nMix.x * 0.22, nMix.z, -nMix.y * 0.22));
}

