void MAIN()
{
    if (uVeilAlpha <= 0.01) discard;

    // Tileable hexagonal energy pattern scrolling gently upward
    vec2 hexUv = UV0 * vec2(85.0, 16.0) + vec2(uTime * 0.03, -uTime * 0.06);
    vec4 hexTex = texture(uHexTex, hexUv);

    // Brighten strongly near the player car (VAR_WORLD_POSITION is provided by Shaded CustomMaterial)
    float distToCar = length(VAR_WORLD_POSITION - uCarPos);
    float carProx = 1.0 - smoothstep(12.0, 110.0, distToCar);

    // Vertical fade at top & bottom of dome skirt + subtle shimmer
    float vFade = smoothstep(0.0, 0.08, UV0.y) * (1.0 - smoothstep(0.55, 1.0, UV0.y));
    float shimmer = 0.78 + 0.22 * sin(uTime * 4.5 + UV0.x * 40.0 + UV0.y * 12.0);

    float hexLine = hexTex.r;
    float baseField = 0.06 + 0.16 * hexLine;
    float nearBoost = carProx * (0.28 + 0.65 * hexLine);
    float alpha = clamp((baseField + nearBoost) * vFade * shimmer * uVeilAlpha, 0.0, 0.92);

    vec3 teal = vec3(0.08, 0.85, 0.98);
    vec3 hotCyan = vec3(0.55, 0.98, 1.00);
    vec3 col = mix(teal, hotCyan, clamp(carProx * 0.8 + hexLine * 0.35, 0.0, 1.0));

    BASE_COLOR = vec4(0.0, 0.0, 0.0, alpha);
    EMISSIVE_COLOR = col * alpha * (1.35 + carProx * 1.85);
    ROUGHNESS = 0.2;
    METALNESS = 0.0;
}
