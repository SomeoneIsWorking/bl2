# x86port has no SSE2 double-precision set

**Observed.** `tools/build.py --run` stops at the exe's first static initialisers:
`guest stopped at 0x00405129: unsupported instruction ... XORPD bytes 66 0f 57 c0`.

**Cause.** `Borderlands2.exe` is built for SSE2 and executes it without a CPUID check. x86port's
`cpuid.c` withholds the SSE2 bit because `simd_float.c` implements no double-precision operation;
some SSE2 integer forms exist.

**Scope.** A linear disassembly of the exe's code counts, besides moves: `cvtps2pd` 2099,
`cvtsd2ss` 1333, `cvtdq2ps` 1314, `cvtss2sd` 928, `mulsd` 794, `comisd` 591, `cvtpd2ps` 259,
`subsd` 148, `addsd` 126, `xorpd` 71, `divsd` 32, `sqrtsd` 19, `andpd` 21, `cvtsi2sd` 21,
`cvttsd2si` 15, `ucomisd` 8, `cvtdq2pd` 7, `orpd` 1, and the integer forms `pxor`, `punpckl*`,
`packssdw`, `packuswb`, `psrad`, `pslld`, `psrld`, `pshuflw`, `pshufhw`, `cvttps2dq`, `movdqa`,
`movdqu`, `movq`, `movd`. The shipped DLLs will add more.

**Fix.** Implement SSE2 in x86port: the double-precision arithmetic, compare, logic, move and
conversion forms in its semantics owner and interpreter, the x64 emitter for each, differential
tests against the host CPU, and the CPUID bit once the set is complete.
