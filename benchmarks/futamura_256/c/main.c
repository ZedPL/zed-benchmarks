/* Futamura 256 — C11 reference benchmark harness.
 * Based directly on https://github.com/keithadler/futamura-256 (baseline/rule.c).
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static const uint64_t MASK56 = 0x00FFFFFFFFFFFFFFULL;

static inline __attribute__((always_inline))
uint64_t step(uint8_t rule, uint64_t l, uint64_t c, uint64_t r) {
    uint64_t out = 0;
    for (int i = 0; i < 8; i++) {
        uint64_t row = (i & 4 ? l : ~l) & (i & 2 ? c : ~c) & (i & 1 ? r : ~r);
        if ((rule >> i) & 1) out |= row;
    }
    return out;
}

#define ONE(n) \
    __attribute__((noinline)) \
    uint64_t rule_##n(uint64_t l, uint64_t c, uint64_t r) { return step(n, l, c, r); }

ONE(0) ONE(1) ONE(2) ONE(3) ONE(4) ONE(5) ONE(6) ONE(7)
ONE(8) ONE(9) ONE(10) ONE(11) ONE(12) ONE(13) ONE(14) ONE(15)
ONE(16) ONE(17) ONE(18) ONE(19) ONE(20) ONE(21) ONE(22) ONE(23)
ONE(24) ONE(25) ONE(26) ONE(27) ONE(28) ONE(29) ONE(30) ONE(31)
ONE(32) ONE(33) ONE(34) ONE(35) ONE(36) ONE(37) ONE(38) ONE(39)
ONE(40) ONE(41) ONE(42) ONE(43) ONE(44) ONE(45) ONE(46) ONE(47)
ONE(48) ONE(49) ONE(50) ONE(51) ONE(52) ONE(53) ONE(54) ONE(55)
ONE(56) ONE(57) ONE(58) ONE(59) ONE(60) ONE(61) ONE(62) ONE(63)
ONE(64) ONE(65) ONE(66) ONE(67) ONE(68) ONE(69) ONE(70) ONE(71)
ONE(72) ONE(73) ONE(74) ONE(75) ONE(76) ONE(77) ONE(78) ONE(79)
ONE(80) ONE(81) ONE(82) ONE(83) ONE(84) ONE(85) ONE(86) ONE(87)
ONE(88) ONE(89) ONE(90) ONE(91) ONE(92) ONE(93) ONE(94) ONE(95)
ONE(96) ONE(97) ONE(98) ONE(99) ONE(100) ONE(101) ONE(102) ONE(103)
ONE(104) ONE(105) ONE(106) ONE(107) ONE(108) ONE(109) ONE(110) ONE(111)
ONE(112) ONE(113) ONE(114) ONE(115) ONE(116) ONE(117) ONE(118) ONE(119)
ONE(120) ONE(121) ONE(122) ONE(123) ONE(124) ONE(125) ONE(126) ONE(127)
ONE(128) ONE(129) ONE(130) ONE(131) ONE(132) ONE(133) ONE(134) ONE(135)
ONE(136) ONE(137) ONE(138) ONE(139) ONE(140) ONE(141) ONE(142) ONE(143)
ONE(144) ONE(145) ONE(146) ONE(147) ONE(148) ONE(149) ONE(150) ONE(151)
ONE(152) ONE(153) ONE(154) ONE(155) ONE(156) ONE(157) ONE(158) ONE(159)
ONE(160) ONE(161) ONE(162) ONE(163) ONE(164) ONE(165) ONE(166) ONE(167)
ONE(168) ONE(169) ONE(170) ONE(171) ONE(172) ONE(173) ONE(174) ONE(175)
ONE(176) ONE(177) ONE(178) ONE(179) ONE(180) ONE(181) ONE(182) ONE(183)
ONE(184) ONE(185) ONE(186) ONE(187) ONE(188) ONE(189) ONE(190) ONE(191)
ONE(192) ONE(193) ONE(194) ONE(195) ONE(196) ONE(197) ONE(198) ONE(199)
ONE(200) ONE(201) ONE(202) ONE(203) ONE(204) ONE(205) ONE(206) ONE(207)
ONE(208) ONE(209) ONE(210) ONE(211) ONE(212) ONE(213) ONE(214) ONE(215)
ONE(216) ONE(217) ONE(218) ONE(219) ONE(220) ONE(221) ONE(222) ONE(223)
ONE(224) ONE(225) ONE(226) ONE(227) ONE(228) ONE(229) ONE(230) ONE(231)
ONE(232) ONE(233) ONE(234) ONE(235) ONE(236) ONE(237) ONE(238) ONE(239)
ONE(240) ONE(241) ONE(242) ONE(243) ONE(244) ONE(245) ONE(246) ONE(247)
ONE(248) ONE(249) ONE(250) ONE(251) ONE(252) ONE(253) ONE(254) ONE(255)

static inline uint64_t xorshift56(uint64_t x) {
    x = (x ^ ((x & 0x000007FFFFFFFFFFULL) << 13)) & MASK56;
    x = (x ^ (x >> 7)) & MASK56;
    x = (x ^ ((x & 0x0000007FFFFFFFFFULL) << 17)) & MASK56;
    return x;
}

static inline uint64_t mix_acc(uint64_t acc, uint64_t val) {
    return ((acc << 1) ^ val) & MASK56;
}

static uint64_t eval_all_lo(uint64_t l, uint64_t c, uint64_t r) {
    uint64_t acc = 0;
    acc = mix_acc(acc, rule_0(l, c, r));
    acc = mix_acc(acc, rule_1(l, c, r));
    acc = mix_acc(acc, rule_2(l, c, r));
    acc = mix_acc(acc, rule_3(l, c, r));
    acc = mix_acc(acc, rule_4(l, c, r));
    acc = mix_acc(acc, rule_5(l, c, r));
    acc = mix_acc(acc, rule_6(l, c, r));
    acc = mix_acc(acc, rule_7(l, c, r));
    acc = mix_acc(acc, rule_8(l, c, r));
    acc = mix_acc(acc, rule_9(l, c, r));
    acc = mix_acc(acc, rule_10(l, c, r));
    acc = mix_acc(acc, rule_11(l, c, r));
    acc = mix_acc(acc, rule_12(l, c, r));
    acc = mix_acc(acc, rule_13(l, c, r));
    acc = mix_acc(acc, rule_14(l, c, r));
    acc = mix_acc(acc, rule_15(l, c, r));
    acc = mix_acc(acc, rule_16(l, c, r));
    acc = mix_acc(acc, rule_17(l, c, r));
    acc = mix_acc(acc, rule_18(l, c, r));
    acc = mix_acc(acc, rule_19(l, c, r));
    acc = mix_acc(acc, rule_20(l, c, r));
    acc = mix_acc(acc, rule_21(l, c, r));
    acc = mix_acc(acc, rule_22(l, c, r));
    acc = mix_acc(acc, rule_23(l, c, r));
    acc = mix_acc(acc, rule_24(l, c, r));
    acc = mix_acc(acc, rule_25(l, c, r));
    acc = mix_acc(acc, rule_26(l, c, r));
    acc = mix_acc(acc, rule_27(l, c, r));
    acc = mix_acc(acc, rule_28(l, c, r));
    acc = mix_acc(acc, rule_29(l, c, r));
    acc = mix_acc(acc, rule_30(l, c, r));
    acc = mix_acc(acc, rule_31(l, c, r));
    acc = mix_acc(acc, rule_32(l, c, r));
    acc = mix_acc(acc, rule_33(l, c, r));
    acc = mix_acc(acc, rule_34(l, c, r));
    acc = mix_acc(acc, rule_35(l, c, r));
    acc = mix_acc(acc, rule_36(l, c, r));
    acc = mix_acc(acc, rule_37(l, c, r));
    acc = mix_acc(acc, rule_38(l, c, r));
    acc = mix_acc(acc, rule_39(l, c, r));
    acc = mix_acc(acc, rule_40(l, c, r));
    acc = mix_acc(acc, rule_41(l, c, r));
    acc = mix_acc(acc, rule_42(l, c, r));
    acc = mix_acc(acc, rule_43(l, c, r));
    acc = mix_acc(acc, rule_44(l, c, r));
    acc = mix_acc(acc, rule_45(l, c, r));
    acc = mix_acc(acc, rule_46(l, c, r));
    acc = mix_acc(acc, rule_47(l, c, r));
    acc = mix_acc(acc, rule_48(l, c, r));
    acc = mix_acc(acc, rule_49(l, c, r));
    acc = mix_acc(acc, rule_50(l, c, r));
    acc = mix_acc(acc, rule_51(l, c, r));
    acc = mix_acc(acc, rule_52(l, c, r));
    acc = mix_acc(acc, rule_53(l, c, r));
    acc = mix_acc(acc, rule_54(l, c, r));
    acc = mix_acc(acc, rule_55(l, c, r));
    acc = mix_acc(acc, rule_56(l, c, r));
    acc = mix_acc(acc, rule_57(l, c, r));
    acc = mix_acc(acc, rule_58(l, c, r));
    acc = mix_acc(acc, rule_59(l, c, r));
    acc = mix_acc(acc, rule_60(l, c, r));
    acc = mix_acc(acc, rule_61(l, c, r));
    acc = mix_acc(acc, rule_62(l, c, r));
    acc = mix_acc(acc, rule_63(l, c, r));
    acc = mix_acc(acc, rule_64(l, c, r));
    acc = mix_acc(acc, rule_65(l, c, r));
    acc = mix_acc(acc, rule_66(l, c, r));
    acc = mix_acc(acc, rule_67(l, c, r));
    acc = mix_acc(acc, rule_68(l, c, r));
    acc = mix_acc(acc, rule_69(l, c, r));
    acc = mix_acc(acc, rule_70(l, c, r));
    acc = mix_acc(acc, rule_71(l, c, r));
    acc = mix_acc(acc, rule_72(l, c, r));
    acc = mix_acc(acc, rule_73(l, c, r));
    acc = mix_acc(acc, rule_74(l, c, r));
    acc = mix_acc(acc, rule_75(l, c, r));
    acc = mix_acc(acc, rule_76(l, c, r));
    acc = mix_acc(acc, rule_77(l, c, r));
    acc = mix_acc(acc, rule_78(l, c, r));
    acc = mix_acc(acc, rule_79(l, c, r));
    acc = mix_acc(acc, rule_80(l, c, r));
    acc = mix_acc(acc, rule_81(l, c, r));
    acc = mix_acc(acc, rule_82(l, c, r));
    acc = mix_acc(acc, rule_83(l, c, r));
    acc = mix_acc(acc, rule_84(l, c, r));
    acc = mix_acc(acc, rule_85(l, c, r));
    acc = mix_acc(acc, rule_86(l, c, r));
    acc = mix_acc(acc, rule_87(l, c, r));
    acc = mix_acc(acc, rule_88(l, c, r));
    acc = mix_acc(acc, rule_89(l, c, r));
    acc = mix_acc(acc, rule_90(l, c, r));
    acc = mix_acc(acc, rule_91(l, c, r));
    acc = mix_acc(acc, rule_92(l, c, r));
    acc = mix_acc(acc, rule_93(l, c, r));
    acc = mix_acc(acc, rule_94(l, c, r));
    acc = mix_acc(acc, rule_95(l, c, r));
    acc = mix_acc(acc, rule_96(l, c, r));
    acc = mix_acc(acc, rule_97(l, c, r));
    acc = mix_acc(acc, rule_98(l, c, r));
    acc = mix_acc(acc, rule_99(l, c, r));
    acc = mix_acc(acc, rule_100(l, c, r));
    acc = mix_acc(acc, rule_101(l, c, r));
    acc = mix_acc(acc, rule_102(l, c, r));
    acc = mix_acc(acc, rule_103(l, c, r));
    acc = mix_acc(acc, rule_104(l, c, r));
    acc = mix_acc(acc, rule_105(l, c, r));
    acc = mix_acc(acc, rule_106(l, c, r));
    acc = mix_acc(acc, rule_107(l, c, r));
    acc = mix_acc(acc, rule_108(l, c, r));
    acc = mix_acc(acc, rule_109(l, c, r));
    acc = mix_acc(acc, rule_110(l, c, r));
    acc = mix_acc(acc, rule_111(l, c, r));
    acc = mix_acc(acc, rule_112(l, c, r));
    acc = mix_acc(acc, rule_113(l, c, r));
    acc = mix_acc(acc, rule_114(l, c, r));
    acc = mix_acc(acc, rule_115(l, c, r));
    acc = mix_acc(acc, rule_116(l, c, r));
    acc = mix_acc(acc, rule_117(l, c, r));
    acc = mix_acc(acc, rule_118(l, c, r));
    acc = mix_acc(acc, rule_119(l, c, r));
    acc = mix_acc(acc, rule_120(l, c, r));
    acc = mix_acc(acc, rule_121(l, c, r));
    acc = mix_acc(acc, rule_122(l, c, r));
    acc = mix_acc(acc, rule_123(l, c, r));
    acc = mix_acc(acc, rule_124(l, c, r));
    acc = mix_acc(acc, rule_125(l, c, r));
    acc = mix_acc(acc, rule_126(l, c, r));
    acc = mix_acc(acc, rule_127(l, c, r));
    return acc;
}

static uint64_t eval_all_hi(uint64_t l, uint64_t c, uint64_t r) {
    uint64_t acc = 0;
    acc = mix_acc(acc, rule_128(l, c, r));
    acc = mix_acc(acc, rule_129(l, c, r));
    acc = mix_acc(acc, rule_130(l, c, r));
    acc = mix_acc(acc, rule_131(l, c, r));
    acc = mix_acc(acc, rule_132(l, c, r));
    acc = mix_acc(acc, rule_133(l, c, r));
    acc = mix_acc(acc, rule_134(l, c, r));
    acc = mix_acc(acc, rule_135(l, c, r));
    acc = mix_acc(acc, rule_136(l, c, r));
    acc = mix_acc(acc, rule_137(l, c, r));
    acc = mix_acc(acc, rule_138(l, c, r));
    acc = mix_acc(acc, rule_139(l, c, r));
    acc = mix_acc(acc, rule_140(l, c, r));
    acc = mix_acc(acc, rule_141(l, c, r));
    acc = mix_acc(acc, rule_142(l, c, r));
    acc = mix_acc(acc, rule_143(l, c, r));
    acc = mix_acc(acc, rule_144(l, c, r));
    acc = mix_acc(acc, rule_145(l, c, r));
    acc = mix_acc(acc, rule_146(l, c, r));
    acc = mix_acc(acc, rule_147(l, c, r));
    acc = mix_acc(acc, rule_148(l, c, r));
    acc = mix_acc(acc, rule_149(l, c, r));
    acc = mix_acc(acc, rule_150(l, c, r));
    acc = mix_acc(acc, rule_151(l, c, r));
    acc = mix_acc(acc, rule_152(l, c, r));
    acc = mix_acc(acc, rule_153(l, c, r));
    acc = mix_acc(acc, rule_154(l, c, r));
    acc = mix_acc(acc, rule_155(l, c, r));
    acc = mix_acc(acc, rule_156(l, c, r));
    acc = mix_acc(acc, rule_157(l, c, r));
    acc = mix_acc(acc, rule_158(l, c, r));
    acc = mix_acc(acc, rule_159(l, c, r));
    acc = mix_acc(acc, rule_160(l, c, r));
    acc = mix_acc(acc, rule_161(l, c, r));
    acc = mix_acc(acc, rule_162(l, c, r));
    acc = mix_acc(acc, rule_163(l, c, r));
    acc = mix_acc(acc, rule_164(l, c, r));
    acc = mix_acc(acc, rule_165(l, c, r));
    acc = mix_acc(acc, rule_166(l, c, r));
    acc = mix_acc(acc, rule_167(l, c, r));
    acc = mix_acc(acc, rule_168(l, c, r));
    acc = mix_acc(acc, rule_169(l, c, r));
    acc = mix_acc(acc, rule_170(l, c, r));
    acc = mix_acc(acc, rule_171(l, c, r));
    acc = mix_acc(acc, rule_172(l, c, r));
    acc = mix_acc(acc, rule_173(l, c, r));
    acc = mix_acc(acc, rule_174(l, c, r));
    acc = mix_acc(acc, rule_175(l, c, r));
    acc = mix_acc(acc, rule_176(l, c, r));
    acc = mix_acc(acc, rule_177(l, c, r));
    acc = mix_acc(acc, rule_178(l, c, r));
    acc = mix_acc(acc, rule_179(l, c, r));
    acc = mix_acc(acc, rule_180(l, c, r));
    acc = mix_acc(acc, rule_181(l, c, r));
    acc = mix_acc(acc, rule_182(l, c, r));
    acc = mix_acc(acc, rule_183(l, c, r));
    acc = mix_acc(acc, rule_184(l, c, r));
    acc = mix_acc(acc, rule_185(l, c, r));
    acc = mix_acc(acc, rule_186(l, c, r));
    acc = mix_acc(acc, rule_187(l, c, r));
    acc = mix_acc(acc, rule_188(l, c, r));
    acc = mix_acc(acc, rule_189(l, c, r));
    acc = mix_acc(acc, rule_190(l, c, r));
    acc = mix_acc(acc, rule_191(l, c, r));
    acc = mix_acc(acc, rule_192(l, c, r));
    acc = mix_acc(acc, rule_193(l, c, r));
    acc = mix_acc(acc, rule_194(l, c, r));
    acc = mix_acc(acc, rule_195(l, c, r));
    acc = mix_acc(acc, rule_196(l, c, r));
    acc = mix_acc(acc, rule_197(l, c, r));
    acc = mix_acc(acc, rule_198(l, c, r));
    acc = mix_acc(acc, rule_199(l, c, r));
    acc = mix_acc(acc, rule_200(l, c, r));
    acc = mix_acc(acc, rule_201(l, c, r));
    acc = mix_acc(acc, rule_202(l, c, r));
    acc = mix_acc(acc, rule_203(l, c, r));
    acc = mix_acc(acc, rule_204(l, c, r));
    acc = mix_acc(acc, rule_205(l, c, r));
    acc = mix_acc(acc, rule_206(l, c, r));
    acc = mix_acc(acc, rule_207(l, c, r));
    acc = mix_acc(acc, rule_208(l, c, r));
    acc = mix_acc(acc, rule_209(l, c, r));
    acc = mix_acc(acc, rule_210(l, c, r));
    acc = mix_acc(acc, rule_211(l, c, r));
    acc = mix_acc(acc, rule_212(l, c, r));
    acc = mix_acc(acc, rule_213(l, c, r));
    acc = mix_acc(acc, rule_214(l, c, r));
    acc = mix_acc(acc, rule_215(l, c, r));
    acc = mix_acc(acc, rule_216(l, c, r));
    acc = mix_acc(acc, rule_217(l, c, r));
    acc = mix_acc(acc, rule_218(l, c, r));
    acc = mix_acc(acc, rule_219(l, c, r));
    acc = mix_acc(acc, rule_220(l, c, r));
    acc = mix_acc(acc, rule_221(l, c, r));
    acc = mix_acc(acc, rule_222(l, c, r));
    acc = mix_acc(acc, rule_223(l, c, r));
    acc = mix_acc(acc, rule_224(l, c, r));
    acc = mix_acc(acc, rule_225(l, c, r));
    acc = mix_acc(acc, rule_226(l, c, r));
    acc = mix_acc(acc, rule_227(l, c, r));
    acc = mix_acc(acc, rule_228(l, c, r));
    acc = mix_acc(acc, rule_229(l, c, r));
    acc = mix_acc(acc, rule_230(l, c, r));
    acc = mix_acc(acc, rule_231(l, c, r));
    acc = mix_acc(acc, rule_232(l, c, r));
    acc = mix_acc(acc, rule_233(l, c, r));
    acc = mix_acc(acc, rule_234(l, c, r));
    acc = mix_acc(acc, rule_235(l, c, r));
    acc = mix_acc(acc, rule_236(l, c, r));
    acc = mix_acc(acc, rule_237(l, c, r));
    acc = mix_acc(acc, rule_238(l, c, r));
    acc = mix_acc(acc, rule_239(l, c, r));
    acc = mix_acc(acc, rule_240(l, c, r));
    acc = mix_acc(acc, rule_241(l, c, r));
    acc = mix_acc(acc, rule_242(l, c, r));
    acc = mix_acc(acc, rule_243(l, c, r));
    acc = mix_acc(acc, rule_244(l, c, r));
    acc = mix_acc(acc, rule_245(l, c, r));
    acc = mix_acc(acc, rule_246(l, c, r));
    acc = mix_acc(acc, rule_247(l, c, r));
    acc = mix_acc(acc, rule_248(l, c, r));
    acc = mix_acc(acc, rule_249(l, c, r));
    acc = mix_acc(acc, rule_250(l, c, r));
    acc = mix_acc(acc, rule_251(l, c, r));
    acc = mix_acc(acc, rule_252(l, c, r));
    acc = mix_acc(acc, rule_253(l, c, r));
    acc = mix_acc(acc, rule_254(l, c, r));
    acc = mix_acc(acc, rule_255(l, c, r));
    return acc;
}

static int verify_all(void) {
    const uint64_t L = 0xF0ULL;
    const uint64_t C = 0xCCULL;
    const uint64_t R = 0xAAULL;
    int ok = 0;
    if ((rule_0(L, C, R) & 0xFFULL) == 0ULL) ok++;
    if ((rule_1(L, C, R) & 0xFFULL) == 1ULL) ok++;
    if ((rule_2(L, C, R) & 0xFFULL) == 2ULL) ok++;
    if ((rule_3(L, C, R) & 0xFFULL) == 3ULL) ok++;
    if ((rule_4(L, C, R) & 0xFFULL) == 4ULL) ok++;
    if ((rule_5(L, C, R) & 0xFFULL) == 5ULL) ok++;
    if ((rule_6(L, C, R) & 0xFFULL) == 6ULL) ok++;
    if ((rule_7(L, C, R) & 0xFFULL) == 7ULL) ok++;
    if ((rule_8(L, C, R) & 0xFFULL) == 8ULL) ok++;
    if ((rule_9(L, C, R) & 0xFFULL) == 9ULL) ok++;
    if ((rule_10(L, C, R) & 0xFFULL) == 10ULL) ok++;
    if ((rule_11(L, C, R) & 0xFFULL) == 11ULL) ok++;
    if ((rule_12(L, C, R) & 0xFFULL) == 12ULL) ok++;
    if ((rule_13(L, C, R) & 0xFFULL) == 13ULL) ok++;
    if ((rule_14(L, C, R) & 0xFFULL) == 14ULL) ok++;
    if ((rule_15(L, C, R) & 0xFFULL) == 15ULL) ok++;
    if ((rule_16(L, C, R) & 0xFFULL) == 16ULL) ok++;
    if ((rule_17(L, C, R) & 0xFFULL) == 17ULL) ok++;
    if ((rule_18(L, C, R) & 0xFFULL) == 18ULL) ok++;
    if ((rule_19(L, C, R) & 0xFFULL) == 19ULL) ok++;
    if ((rule_20(L, C, R) & 0xFFULL) == 20ULL) ok++;
    if ((rule_21(L, C, R) & 0xFFULL) == 21ULL) ok++;
    if ((rule_22(L, C, R) & 0xFFULL) == 22ULL) ok++;
    if ((rule_23(L, C, R) & 0xFFULL) == 23ULL) ok++;
    if ((rule_24(L, C, R) & 0xFFULL) == 24ULL) ok++;
    if ((rule_25(L, C, R) & 0xFFULL) == 25ULL) ok++;
    if ((rule_26(L, C, R) & 0xFFULL) == 26ULL) ok++;
    if ((rule_27(L, C, R) & 0xFFULL) == 27ULL) ok++;
    if ((rule_28(L, C, R) & 0xFFULL) == 28ULL) ok++;
    if ((rule_29(L, C, R) & 0xFFULL) == 29ULL) ok++;
    if ((rule_30(L, C, R) & 0xFFULL) == 30ULL) ok++;
    if ((rule_31(L, C, R) & 0xFFULL) == 31ULL) ok++;
    if ((rule_32(L, C, R) & 0xFFULL) == 32ULL) ok++;
    if ((rule_33(L, C, R) & 0xFFULL) == 33ULL) ok++;
    if ((rule_34(L, C, R) & 0xFFULL) == 34ULL) ok++;
    if ((rule_35(L, C, R) & 0xFFULL) == 35ULL) ok++;
    if ((rule_36(L, C, R) & 0xFFULL) == 36ULL) ok++;
    if ((rule_37(L, C, R) & 0xFFULL) == 37ULL) ok++;
    if ((rule_38(L, C, R) & 0xFFULL) == 38ULL) ok++;
    if ((rule_39(L, C, R) & 0xFFULL) == 39ULL) ok++;
    if ((rule_40(L, C, R) & 0xFFULL) == 40ULL) ok++;
    if ((rule_41(L, C, R) & 0xFFULL) == 41ULL) ok++;
    if ((rule_42(L, C, R) & 0xFFULL) == 42ULL) ok++;
    if ((rule_43(L, C, R) & 0xFFULL) == 43ULL) ok++;
    if ((rule_44(L, C, R) & 0xFFULL) == 44ULL) ok++;
    if ((rule_45(L, C, R) & 0xFFULL) == 45ULL) ok++;
    if ((rule_46(L, C, R) & 0xFFULL) == 46ULL) ok++;
    if ((rule_47(L, C, R) & 0xFFULL) == 47ULL) ok++;
    if ((rule_48(L, C, R) & 0xFFULL) == 48ULL) ok++;
    if ((rule_49(L, C, R) & 0xFFULL) == 49ULL) ok++;
    if ((rule_50(L, C, R) & 0xFFULL) == 50ULL) ok++;
    if ((rule_51(L, C, R) & 0xFFULL) == 51ULL) ok++;
    if ((rule_52(L, C, R) & 0xFFULL) == 52ULL) ok++;
    if ((rule_53(L, C, R) & 0xFFULL) == 53ULL) ok++;
    if ((rule_54(L, C, R) & 0xFFULL) == 54ULL) ok++;
    if ((rule_55(L, C, R) & 0xFFULL) == 55ULL) ok++;
    if ((rule_56(L, C, R) & 0xFFULL) == 56ULL) ok++;
    if ((rule_57(L, C, R) & 0xFFULL) == 57ULL) ok++;
    if ((rule_58(L, C, R) & 0xFFULL) == 58ULL) ok++;
    if ((rule_59(L, C, R) & 0xFFULL) == 59ULL) ok++;
    if ((rule_60(L, C, R) & 0xFFULL) == 60ULL) ok++;
    if ((rule_61(L, C, R) & 0xFFULL) == 61ULL) ok++;
    if ((rule_62(L, C, R) & 0xFFULL) == 62ULL) ok++;
    if ((rule_63(L, C, R) & 0xFFULL) == 63ULL) ok++;
    if ((rule_64(L, C, R) & 0xFFULL) == 64ULL) ok++;
    if ((rule_65(L, C, R) & 0xFFULL) == 65ULL) ok++;
    if ((rule_66(L, C, R) & 0xFFULL) == 66ULL) ok++;
    if ((rule_67(L, C, R) & 0xFFULL) == 67ULL) ok++;
    if ((rule_68(L, C, R) & 0xFFULL) == 68ULL) ok++;
    if ((rule_69(L, C, R) & 0xFFULL) == 69ULL) ok++;
    if ((rule_70(L, C, R) & 0xFFULL) == 70ULL) ok++;
    if ((rule_71(L, C, R) & 0xFFULL) == 71ULL) ok++;
    if ((rule_72(L, C, R) & 0xFFULL) == 72ULL) ok++;
    if ((rule_73(L, C, R) & 0xFFULL) == 73ULL) ok++;
    if ((rule_74(L, C, R) & 0xFFULL) == 74ULL) ok++;
    if ((rule_75(L, C, R) & 0xFFULL) == 75ULL) ok++;
    if ((rule_76(L, C, R) & 0xFFULL) == 76ULL) ok++;
    if ((rule_77(L, C, R) & 0xFFULL) == 77ULL) ok++;
    if ((rule_78(L, C, R) & 0xFFULL) == 78ULL) ok++;
    if ((rule_79(L, C, R) & 0xFFULL) == 79ULL) ok++;
    if ((rule_80(L, C, R) & 0xFFULL) == 80ULL) ok++;
    if ((rule_81(L, C, R) & 0xFFULL) == 81ULL) ok++;
    if ((rule_82(L, C, R) & 0xFFULL) == 82ULL) ok++;
    if ((rule_83(L, C, R) & 0xFFULL) == 83ULL) ok++;
    if ((rule_84(L, C, R) & 0xFFULL) == 84ULL) ok++;
    if ((rule_85(L, C, R) & 0xFFULL) == 85ULL) ok++;
    if ((rule_86(L, C, R) & 0xFFULL) == 86ULL) ok++;
    if ((rule_87(L, C, R) & 0xFFULL) == 87ULL) ok++;
    if ((rule_88(L, C, R) & 0xFFULL) == 88ULL) ok++;
    if ((rule_89(L, C, R) & 0xFFULL) == 89ULL) ok++;
    if ((rule_90(L, C, R) & 0xFFULL) == 90ULL) ok++;
    if ((rule_91(L, C, R) & 0xFFULL) == 91ULL) ok++;
    if ((rule_92(L, C, R) & 0xFFULL) == 92ULL) ok++;
    if ((rule_93(L, C, R) & 0xFFULL) == 93ULL) ok++;
    if ((rule_94(L, C, R) & 0xFFULL) == 94ULL) ok++;
    if ((rule_95(L, C, R) & 0xFFULL) == 95ULL) ok++;
    if ((rule_96(L, C, R) & 0xFFULL) == 96ULL) ok++;
    if ((rule_97(L, C, R) & 0xFFULL) == 97ULL) ok++;
    if ((rule_98(L, C, R) & 0xFFULL) == 98ULL) ok++;
    if ((rule_99(L, C, R) & 0xFFULL) == 99ULL) ok++;
    if ((rule_100(L, C, R) & 0xFFULL) == 100ULL) ok++;
    if ((rule_101(L, C, R) & 0xFFULL) == 101ULL) ok++;
    if ((rule_102(L, C, R) & 0xFFULL) == 102ULL) ok++;
    if ((rule_103(L, C, R) & 0xFFULL) == 103ULL) ok++;
    if ((rule_104(L, C, R) & 0xFFULL) == 104ULL) ok++;
    if ((rule_105(L, C, R) & 0xFFULL) == 105ULL) ok++;
    if ((rule_106(L, C, R) & 0xFFULL) == 106ULL) ok++;
    if ((rule_107(L, C, R) & 0xFFULL) == 107ULL) ok++;
    if ((rule_108(L, C, R) & 0xFFULL) == 108ULL) ok++;
    if ((rule_109(L, C, R) & 0xFFULL) == 109ULL) ok++;
    if ((rule_110(L, C, R) & 0xFFULL) == 110ULL) ok++;
    if ((rule_111(L, C, R) & 0xFFULL) == 111ULL) ok++;
    if ((rule_112(L, C, R) & 0xFFULL) == 112ULL) ok++;
    if ((rule_113(L, C, R) & 0xFFULL) == 113ULL) ok++;
    if ((rule_114(L, C, R) & 0xFFULL) == 114ULL) ok++;
    if ((rule_115(L, C, R) & 0xFFULL) == 115ULL) ok++;
    if ((rule_116(L, C, R) & 0xFFULL) == 116ULL) ok++;
    if ((rule_117(L, C, R) & 0xFFULL) == 117ULL) ok++;
    if ((rule_118(L, C, R) & 0xFFULL) == 118ULL) ok++;
    if ((rule_119(L, C, R) & 0xFFULL) == 119ULL) ok++;
    if ((rule_120(L, C, R) & 0xFFULL) == 120ULL) ok++;
    if ((rule_121(L, C, R) & 0xFFULL) == 121ULL) ok++;
    if ((rule_122(L, C, R) & 0xFFULL) == 122ULL) ok++;
    if ((rule_123(L, C, R) & 0xFFULL) == 123ULL) ok++;
    if ((rule_124(L, C, R) & 0xFFULL) == 124ULL) ok++;
    if ((rule_125(L, C, R) & 0xFFULL) == 125ULL) ok++;
    if ((rule_126(L, C, R) & 0xFFULL) == 126ULL) ok++;
    if ((rule_127(L, C, R) & 0xFFULL) == 127ULL) ok++;
    if ((rule_128(L, C, R) & 0xFFULL) == 128ULL) ok++;
    if ((rule_129(L, C, R) & 0xFFULL) == 129ULL) ok++;
    if ((rule_130(L, C, R) & 0xFFULL) == 130ULL) ok++;
    if ((rule_131(L, C, R) & 0xFFULL) == 131ULL) ok++;
    if ((rule_132(L, C, R) & 0xFFULL) == 132ULL) ok++;
    if ((rule_133(L, C, R) & 0xFFULL) == 133ULL) ok++;
    if ((rule_134(L, C, R) & 0xFFULL) == 134ULL) ok++;
    if ((rule_135(L, C, R) & 0xFFULL) == 135ULL) ok++;
    if ((rule_136(L, C, R) & 0xFFULL) == 136ULL) ok++;
    if ((rule_137(L, C, R) & 0xFFULL) == 137ULL) ok++;
    if ((rule_138(L, C, R) & 0xFFULL) == 138ULL) ok++;
    if ((rule_139(L, C, R) & 0xFFULL) == 139ULL) ok++;
    if ((rule_140(L, C, R) & 0xFFULL) == 140ULL) ok++;
    if ((rule_141(L, C, R) & 0xFFULL) == 141ULL) ok++;
    if ((rule_142(L, C, R) & 0xFFULL) == 142ULL) ok++;
    if ((rule_143(L, C, R) & 0xFFULL) == 143ULL) ok++;
    if ((rule_144(L, C, R) & 0xFFULL) == 144ULL) ok++;
    if ((rule_145(L, C, R) & 0xFFULL) == 145ULL) ok++;
    if ((rule_146(L, C, R) & 0xFFULL) == 146ULL) ok++;
    if ((rule_147(L, C, R) & 0xFFULL) == 147ULL) ok++;
    if ((rule_148(L, C, R) & 0xFFULL) == 148ULL) ok++;
    if ((rule_149(L, C, R) & 0xFFULL) == 149ULL) ok++;
    if ((rule_150(L, C, R) & 0xFFULL) == 150ULL) ok++;
    if ((rule_151(L, C, R) & 0xFFULL) == 151ULL) ok++;
    if ((rule_152(L, C, R) & 0xFFULL) == 152ULL) ok++;
    if ((rule_153(L, C, R) & 0xFFULL) == 153ULL) ok++;
    if ((rule_154(L, C, R) & 0xFFULL) == 154ULL) ok++;
    if ((rule_155(L, C, R) & 0xFFULL) == 155ULL) ok++;
    if ((rule_156(L, C, R) & 0xFFULL) == 156ULL) ok++;
    if ((rule_157(L, C, R) & 0xFFULL) == 157ULL) ok++;
    if ((rule_158(L, C, R) & 0xFFULL) == 158ULL) ok++;
    if ((rule_159(L, C, R) & 0xFFULL) == 159ULL) ok++;
    if ((rule_160(L, C, R) & 0xFFULL) == 160ULL) ok++;
    if ((rule_161(L, C, R) & 0xFFULL) == 161ULL) ok++;
    if ((rule_162(L, C, R) & 0xFFULL) == 162ULL) ok++;
    if ((rule_163(L, C, R) & 0xFFULL) == 163ULL) ok++;
    if ((rule_164(L, C, R) & 0xFFULL) == 164ULL) ok++;
    if ((rule_165(L, C, R) & 0xFFULL) == 165ULL) ok++;
    if ((rule_166(L, C, R) & 0xFFULL) == 166ULL) ok++;
    if ((rule_167(L, C, R) & 0xFFULL) == 167ULL) ok++;
    if ((rule_168(L, C, R) & 0xFFULL) == 168ULL) ok++;
    if ((rule_169(L, C, R) & 0xFFULL) == 169ULL) ok++;
    if ((rule_170(L, C, R) & 0xFFULL) == 170ULL) ok++;
    if ((rule_171(L, C, R) & 0xFFULL) == 171ULL) ok++;
    if ((rule_172(L, C, R) & 0xFFULL) == 172ULL) ok++;
    if ((rule_173(L, C, R) & 0xFFULL) == 173ULL) ok++;
    if ((rule_174(L, C, R) & 0xFFULL) == 174ULL) ok++;
    if ((rule_175(L, C, R) & 0xFFULL) == 175ULL) ok++;
    if ((rule_176(L, C, R) & 0xFFULL) == 176ULL) ok++;
    if ((rule_177(L, C, R) & 0xFFULL) == 177ULL) ok++;
    if ((rule_178(L, C, R) & 0xFFULL) == 178ULL) ok++;
    if ((rule_179(L, C, R) & 0xFFULL) == 179ULL) ok++;
    if ((rule_180(L, C, R) & 0xFFULL) == 180ULL) ok++;
    if ((rule_181(L, C, R) & 0xFFULL) == 181ULL) ok++;
    if ((rule_182(L, C, R) & 0xFFULL) == 182ULL) ok++;
    if ((rule_183(L, C, R) & 0xFFULL) == 183ULL) ok++;
    if ((rule_184(L, C, R) & 0xFFULL) == 184ULL) ok++;
    if ((rule_185(L, C, R) & 0xFFULL) == 185ULL) ok++;
    if ((rule_186(L, C, R) & 0xFFULL) == 186ULL) ok++;
    if ((rule_187(L, C, R) & 0xFFULL) == 187ULL) ok++;
    if ((rule_188(L, C, R) & 0xFFULL) == 188ULL) ok++;
    if ((rule_189(L, C, R) & 0xFFULL) == 189ULL) ok++;
    if ((rule_190(L, C, R) & 0xFFULL) == 190ULL) ok++;
    if ((rule_191(L, C, R) & 0xFFULL) == 191ULL) ok++;
    if ((rule_192(L, C, R) & 0xFFULL) == 192ULL) ok++;
    if ((rule_193(L, C, R) & 0xFFULL) == 193ULL) ok++;
    if ((rule_194(L, C, R) & 0xFFULL) == 194ULL) ok++;
    if ((rule_195(L, C, R) & 0xFFULL) == 195ULL) ok++;
    if ((rule_196(L, C, R) & 0xFFULL) == 196ULL) ok++;
    if ((rule_197(L, C, R) & 0xFFULL) == 197ULL) ok++;
    if ((rule_198(L, C, R) & 0xFFULL) == 198ULL) ok++;
    if ((rule_199(L, C, R) & 0xFFULL) == 199ULL) ok++;
    if ((rule_200(L, C, R) & 0xFFULL) == 200ULL) ok++;
    if ((rule_201(L, C, R) & 0xFFULL) == 201ULL) ok++;
    if ((rule_202(L, C, R) & 0xFFULL) == 202ULL) ok++;
    if ((rule_203(L, C, R) & 0xFFULL) == 203ULL) ok++;
    if ((rule_204(L, C, R) & 0xFFULL) == 204ULL) ok++;
    if ((rule_205(L, C, R) & 0xFFULL) == 205ULL) ok++;
    if ((rule_206(L, C, R) & 0xFFULL) == 206ULL) ok++;
    if ((rule_207(L, C, R) & 0xFFULL) == 207ULL) ok++;
    if ((rule_208(L, C, R) & 0xFFULL) == 208ULL) ok++;
    if ((rule_209(L, C, R) & 0xFFULL) == 209ULL) ok++;
    if ((rule_210(L, C, R) & 0xFFULL) == 210ULL) ok++;
    if ((rule_211(L, C, R) & 0xFFULL) == 211ULL) ok++;
    if ((rule_212(L, C, R) & 0xFFULL) == 212ULL) ok++;
    if ((rule_213(L, C, R) & 0xFFULL) == 213ULL) ok++;
    if ((rule_214(L, C, R) & 0xFFULL) == 214ULL) ok++;
    if ((rule_215(L, C, R) & 0xFFULL) == 215ULL) ok++;
    if ((rule_216(L, C, R) & 0xFFULL) == 216ULL) ok++;
    if ((rule_217(L, C, R) & 0xFFULL) == 217ULL) ok++;
    if ((rule_218(L, C, R) & 0xFFULL) == 218ULL) ok++;
    if ((rule_219(L, C, R) & 0xFFULL) == 219ULL) ok++;
    if ((rule_220(L, C, R) & 0xFFULL) == 220ULL) ok++;
    if ((rule_221(L, C, R) & 0xFFULL) == 221ULL) ok++;
    if ((rule_222(L, C, R) & 0xFFULL) == 222ULL) ok++;
    if ((rule_223(L, C, R) & 0xFFULL) == 223ULL) ok++;
    if ((rule_224(L, C, R) & 0xFFULL) == 224ULL) ok++;
    if ((rule_225(L, C, R) & 0xFFULL) == 225ULL) ok++;
    if ((rule_226(L, C, R) & 0xFFULL) == 226ULL) ok++;
    if ((rule_227(L, C, R) & 0xFFULL) == 227ULL) ok++;
    if ((rule_228(L, C, R) & 0xFFULL) == 228ULL) ok++;
    if ((rule_229(L, C, R) & 0xFFULL) == 229ULL) ok++;
    if ((rule_230(L, C, R) & 0xFFULL) == 230ULL) ok++;
    if ((rule_231(L, C, R) & 0xFFULL) == 231ULL) ok++;
    if ((rule_232(L, C, R) & 0xFFULL) == 232ULL) ok++;
    if ((rule_233(L, C, R) & 0xFFULL) == 233ULL) ok++;
    if ((rule_234(L, C, R) & 0xFFULL) == 234ULL) ok++;
    if ((rule_235(L, C, R) & 0xFFULL) == 235ULL) ok++;
    if ((rule_236(L, C, R) & 0xFFULL) == 236ULL) ok++;
    if ((rule_237(L, C, R) & 0xFFULL) == 237ULL) ok++;
    if ((rule_238(L, C, R) & 0xFFULL) == 238ULL) ok++;
    if ((rule_239(L, C, R) & 0xFFULL) == 239ULL) ok++;
    if ((rule_240(L, C, R) & 0xFFULL) == 240ULL) ok++;
    if ((rule_241(L, C, R) & 0xFFULL) == 241ULL) ok++;
    if ((rule_242(L, C, R) & 0xFFULL) == 242ULL) ok++;
    if ((rule_243(L, C, R) & 0xFFULL) == 243ULL) ok++;
    if ((rule_244(L, C, R) & 0xFFULL) == 244ULL) ok++;
    if ((rule_245(L, C, R) & 0xFFULL) == 245ULL) ok++;
    if ((rule_246(L, C, R) & 0xFFULL) == 246ULL) ok++;
    if ((rule_247(L, C, R) & 0xFFULL) == 247ULL) ok++;
    if ((rule_248(L, C, R) & 0xFFULL) == 248ULL) ok++;
    if ((rule_249(L, C, R) & 0xFFULL) == 249ULL) ok++;
    if ((rule_250(L, C, R) & 0xFFULL) == 250ULL) ok++;
    if ((rule_251(L, C, R) & 0xFFULL) == 251ULL) ok++;
    if ((rule_252(L, C, R) & 0xFFULL) == 252ULL) ok++;
    if ((rule_253(L, C, R) & 0xFFULL) == 253ULL) ok++;
    if ((rule_254(L, C, R) & 0xFFULL) == 254ULL) ok++;
    if ((rule_255(L, C, R) & 0xFFULL) == 255ULL) ok++;
    return ok;
}

static uint64_t parse_n(int argc, char **argv) {
    uint64_t n = 100000ULL;
    if (argc >= 2 && argv[1][0] != '\0') {
        char *end = NULL;
        unsigned long long v = strtoull(argv[1], &end, 10);
        if (end != argv[1] && *end == '\0') {
            n = (uint64_t)v;
        }
    }
    if (n < 1ULL) n = 1ULL;
    if (n > 10000000ULL) n = 10000000ULL;
    return n;
}

int main(int argc, char **argv) {
    uint64_t n = parse_n(argc, argv);
    int verified = verify_all();
    if (verified != 256) {
        fprintf(stderr, "verification failed: %d/256\n", verified);
        return 1;
    }
    uint64_t l = 0x003779B97F4A7C15ULL;
    uint64_t c = 0x0058476D1CE4E5B9ULL;
    uint64_t r = 0x00D049BB133111EBULL;
    uint64_t chk = 0;
    for (uint64_t i = 0; i < n; i++) {
        l = xorshift56(l);
        c = xorshift56(c);
        r = xorshift56(r);
        uint64_t lo = eval_all_lo(l, c, r);
        uint64_t hi = eval_all_hi(l, c, r);
        chk = mix_acc(mix_acc(chk, lo), hi);
    }
    printf("futamura_256 n=%" PRIu64 " verified=%d chk=%016" PRIx64 "\n", n, verified, chk);
    return 0;
}
