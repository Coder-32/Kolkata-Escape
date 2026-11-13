void MAIN()
{
    float bayIndex = floor(UV0.x);
    float seed = floor(UV1.x + 0.001) + bayIndex * 3.0;
    float idx = mod(floor(seed + fract(sin(seed * 12.9898) * 43758.5453) * 8.0), 8.0);

    float row = floor(idx * 0.25);
    float col = idx - row * 4.0;

    float marginU = 2.0 / 2048.0;
    float marginV = 2.0 / 1024.0;
    float spanU = 0.25 - 2.0 * marginU;
    float spanV = 0.50 - 2.0 * marginV;

    vec2 cellOrigin = vec2(col * 0.25, (1.0 - row) * 0.50);
    vec2 fuv = fract(UV0);
    vec2 atlasUV = cellOrigin + vec2(marginU, marginV) + fuv * vec2(spanU, spanV);

    vec2 gradX = dFdx(UV0) * vec2(spanU, spanV);
    vec2 gradY = dFdy(UV0) * vec2(spanU, spanV);

    vec3 albedo = pow(textureGrad(uBase, atlasUV, gradX, gradY).rgb, vec3(2.2));
    float roughVal = textureGrad(uRough, atlasUV, gradX, gradY).r;
    vec3 nTex = textureGrad(uNorm, atlasUV, gradX, gradY).xyz * 2.0 - 1.0;

    // Lowest 1.2 m street splash grime
    float baseGrime = 1.0 - smoothstep(0.0, 1.25, UV1.y);
    albedo = mix(albedo, vec3(0.18, 0.17, 0.15), baseGrime * 0.55);

    BASE_COLOR = vec4(albedo * VAR_COLOR.rgb, 1.0);
    ROUGHNESS = clamp(roughVal + baseGrime * 0.10, 0.25, 0.96);
    METALNESS = mix(0.18, 0.0, smoothstep(0.45, 0.72, roughVal));

    vec3 n = normalize(NORMAL);
    vec3 upRef = abs(n.y) > 0.98 ? vec3(0.0, 0.0, 1.0) : vec3(0.0, 1.0, 0.0);
    vec3 tangent = normalize(cross(upRef, n));
    vec3 bitangent = normalize(cross(n, tangent));
    NORMAL = normalize(n + tangent * (nTex.x * 0.85) + bitangent * (nTex.y * 0.85));
}

