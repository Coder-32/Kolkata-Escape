void MAIN()
{
    vec2 uv = UV0;
    if (uFlipbook > 0.5) {
        // 8x8 flipbook animation driven by uTime + subtle per-instance phase from VAR_COLOR
        float phase = fract(VAR_COLOR.r * 3.17 + VAR_COLOR.g * 5.73 + VAR_COLOR.b * 7.19);
        float frame = mod(floor(uTime * uFlipbookFps + phase * 64.0), 64.0);
        float col = mod(frame, 8.0);
        float row = floor(frame / 8.0);
        vec2 cellSize = vec2(0.125, 0.125);
        uv = vec2(col, 7.0 - row) * cellSize + clamp(UV0, 0.02, 0.98) * cellSize;
    }

    vec4 tex = texture(uTex, uv);
    float edgeSoft = smoothstep(0.0, 0.18, UV0.x) * smoothstep(1.0, 0.82, UV0.x)
                   * smoothstep(0.0, 0.18, UV0.y) * smoothstep(1.0, 0.82, UV0.y);
    float alpha = tex.a * VAR_COLOR.a * edgeSoft;

    if (alpha < 0.004) discard;

    vec3 colRgb = tex.rgb * VAR_COLOR.rgb;
    if (uAdditive > 0.5) {
        BASE_COLOR = vec4(0.0, 0.0, 0.0, alpha);
        EMISSIVE_COLOR = colRgb * alpha * uEmissiveBoost;
    } else {
        BASE_COLOR = vec4(colRgb, alpha);
        EMISSIVE_COLOR = colRgb * (alpha * uEmissiveBoost * 0.25);
    }
    ROUGHNESS = 1.0;
    METALNESS = 0.0;
}
