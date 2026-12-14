// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Operacoes de pixel do compositor (docs/protocolo-dds.md, "Formato de pixel"): BGRA de 32 bits,
// pre-multiplicado. Tudo em inteiros, dois canais por vez dentro de uma palavra (SWAR), sem
// divisao e sem tabela; o compilador vetoriza os lacos que usam estas funcoes.
#pragma once
#include <stdint.h>

namespace px {

constexpr uint32_t kPair = 0x00FF00FFu;

// x * m / 255 arredondado, para dois canais (nos bits 0-7 e 16-23), m de 0 a 255. Exato.
inline uint32_t mul_pair(uint32_t pair, uint32_t m) {
    const uint32_t t = pair * m + 0x00800080u;
    return ((t + ((t >> 8) & kPair)) >> 8) & kPair;
}

// Cada canal de p vezes m / 255.
inline uint32_t scale(uint32_t p, uint32_t m) {
    return mul_pair(p & kPair, m) | (mul_pair((p >> 8) & kPair, m) << 8);
}

// Soma canal a canal, saturando em 255 (um buffer que viola o pre-multiplicado nao vaza
// para o canal do lado).
inline uint32_t add_sat(uint32_t a, uint32_t b) {
    uint32_t e = (a & kPair) + (b & kPair);
    uint32_t g = ((a >> 8) & kPair) + ((b >> 8) & kPair);
    e = (e | (((e >> 8) & 0x00010001u) * 255u)) & kPair;
    g = (g | (((g >> 8) & 0x00010001u) * 255u)) & kPair;
    return e | (g << 8);
}

// src sobre dst, os dois pre-multiplicados.
inline uint32_t over(uint32_t src, uint32_t dst) { return add_sat(src, scale(dst, 255u - (src >> 24))); }

// Mistura linear (f de 0 a 256, peso de b) canal a canal; arredonda para baixo.
inline uint32_t lerp(uint32_t a, uint32_t b, uint32_t f) {
    const uint32_t e = ((a & kPair) * (256u - f) + (b & kPair) * f) >> 8;
    const uint32_t g = (((a >> 8) & kPair) * (256u - f) + ((b >> 8) & kPair) * f) >> 8;
    return (e & kPair) | ((g & kPair) << 8);
}

}  // namespace px
