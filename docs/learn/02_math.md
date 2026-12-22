# 02 — Phase 1 Mathematics, Step by Step, Connected to the Code

This chapter builds all the mathematics of Phase 1 from first principles. Each section ends with **"→ in the code"** pointing to the exact function and lines. Every numerical example uses the **default profile** (`configs/default.json`: `N=256`, `K=200`, `N_CP=18`, `N_sym=14`, `D_f=8`, `Δf=15 kHz`) unless stated otherwise. Numbers come from running `ofdm_sim`/the tests or from a computation cross-checked against the tests.

> **C++ note — `std::complex<double>`:** the C++ standard-library complex number type. It supports `+ - * /` and functions `std::abs(z)` (magnitude $|z|$), `std::norm(z)` (squared magnitude $|z|^2$, no square root), and `std::conj(z)`. This repo aliases it as `cf64` (`include/ofdm/core/types.hpp:11`). Example: `docs/learn/examples/ex01_complex.cpp`.

> **C++ note — `std::span`:** a non-owning view (pointer + length) over contiguous memory. It does not copy or own data; it only says which sequence of elements is accessible. Why is it better than `pointer + size`? The length travels with the pointer, reducing overflow and forgotten-length bugs. Example: `ex02_span.cpp`.

---

## 1. Complex baseband signals

In digital communications, the complex baseband signal $x[n] = x_I[n] + j\,x_Q[n]$ is the **complex envelope** of a bandpass signal: the real (I) and imaginary (Q) parts ride two orthogonal carriers. A QPSK symbol is a point in the complex plane, for example $(1+j)/\sqrt2$, carrying both phase and amplitude.

- **Magnitude:** $|x| = \sqrt{x_I^2+x_Q^2}$; **instantaneous power:** $|x|^2 = x_I^2 + x_Q^2$ (in code: `std::norm`).
- **Symbol energy:** $E_s = \mathbb{E}|X|^2$; conventions C3/C4 require $E|X|^2=1$ for both data and pilot symbols.

**→ In the code:** `include/ofdm/core/types.hpp:11-14` (`cf64`, `CVec`, `RVec`, `Bits`); `include/ofdm/core/conventions.hpp:13-25` (power and noise conventions).

---

## 2. DFT and IDFT with unitary scaling $1/\sqrt N$

### Definitions

For a sequence $x[0..N-1]$, the **unitary** discrete Fourier transform (convention C2) is:

$$X[k] = \frac{1}{\sqrt N}\sum_{n=0}^{N-1} x[n]\,e^{-j2\pi kn/N},\qquad
x[n] = \frac{1}{\sqrt N}\sum_{k=0}^{N-1} X[k]\,e^{+j2\pi kn/N}.$$

The common non-unitary convention is $X_{\text{std}}[k]=\sum_n x[n]e^{-j2\pi kn/N}$ and $x[n]=\frac1N\sum_k X_{\text{std}}[k]e^{+j2\pi kn/N}$. The difference is only how the factor $N$ is **distributed** between the two directions. In the unitary case both directions carry $\frac1{\sqrt N}$ (instead of one having $1$ and the other $1/N$).

### Parseval's theorem — a two-line proof

$$\sum_{k=0}^{N-1}|X[k]|^2
=\frac1N\sum_{k}\sum_n\sum_m x[n]x^*[m]\,e^{-j2\pi k(n-m)/N}
=\frac1N\sum_{n,m}x[n]x^*[m]\cdot N\,\delta_{nm}
=\sum_{n=0}^{N-1}|x[n]|^2.$$

The last step uses $\sum_{k=0}^{N-1}e^{-j2\pi k(n-m)/N}=N\delta_{nm}$. Energy is therefore **the same in both domains**. This is the main reason for choosing C2:

- If white noise has variance $\sigma^2$ per time sample, a unitary transform preserves variance $\sigma^2$ per frequency subcarrier. Hence $\sigma^2=10^{-\text{SNR}_{dB}/10}$ applies in both time and frequency with no correction factor.
- Under the non-unitary convention, time and frequency noise variances differ: $X_{\text{std}}$ has variance $N\sigma^2$, while $x=\frac1N\sum X$ restores $\sigma^2$; you would have to move factors of $\sqrt N$ or $N$ around by hand.

### Numerical comparison with the non-unitary convention

For $x=\delta[n]$ (a one at $n=0$):
- Unitary: $X[k]=1/\sqrt{256}=0.0625$ for every $k$ (test `Fft.DeltaTransformsToConstant`; for $N=8$, `ex04_fft8` prints `0.353553`).
- Non-unitary: $X_{\text{std}}[k]=1$. If someone puts the scale in the wrong direction (say only $1/N$ in the forward transform), Parseval breaks by a factor $N$, frequency-domain noise variance becomes $\sigma^2/N$, and SNR is shifted by the wrong $10\log_{10}N=24.08$ dB.

**→ In the code:**
- Formulas: comments in `include/ofdm/dsp/ifft_engine.hpp:10-12`.
- Implementation: `src/dsp/pocketfft_engine.cpp:14-16` (constructs `scale_ = 1/sqrt(n)`), `:25-27` (`fct = 1/sqrt(N)` in both directions), `:39-43` (`makeFftEngine`).
- Convention: `include/ofdm/core/conventions.hpp:18-19` (`unitaryScale`).
- Tests: `tests/test_fft.cpp:46-70` (round trip and Parseval for $N\in\{64,100,256,1024\}$), `:72-110` (comparison against the definition), `:160-172` (delta).
- Executed example: `ex04_fft8.cpp` (real output: `X[k]=(0.353553, 0)` for eight values, round-trip error `0.000000`).

---

## 3. Circular convolution theorem and why $Y = H_{\text{plain}}\cdot X$

A multipath channel with discrete impulse response $h[l]$ (taps at delays $d_l$ with gains $h_l$) acts on an $N$-sample block as **circular convolution** (provided the CP covers the delay spread, see section 4):

$$y[n]=\sum_{l} h_l\,x[(n-l)\bmod N].$$

Take the unitary DFT:

$$Y[k]=\frac1{\sqrt N}\sum_n\sum_l h_l x[n-l]e^{-j2\pi kn/N}.$$

Change variables $m=n-l$ (everything is modulo $N$):

$$Y[k]=\left(\sum_l h_l e^{-j2\pi kl/N}\right)\cdot\left(\frac1{\sqrt N}\sum_m x[m]e^{-j2\pi km/N}\right).$$

The first parenthesis is the **plain (non-unitary) DFT of the taps**:

$$H_{\text{plain}}[k]=\sum_l h_l e^{-j2\pi k d_l/N},$$

and the second parenthesis is the unitary $X[k]$. Therefore:

$$\boxed{Y[k]=H_{\text{plain}}[k]\cdot X[k]}$$

The subtle point (a real bug hit in `test_fft` during Phase 1): if you also compute $H$ with a unitary FFT, an extra $1/\sqrt N$ appears and $Y \ne H_{\text{unitary}}X$. In the derivation above, $x$ is transformed with the $1/\sqrt N$ factor while $h$ enters as convolution coefficients; hence $H$ must be **plain**. The channel interface documents this explicitly: `frequencyResponse`: "plain, non-unitary DFT of the taps" (`include/ofdm/channel/ichannel.hpp:17-18`).

**→ In the code:** test `tests/test_fft.cpp:127-158` builds exactly this: direct circular convolution, then `H` by a plain sum, checking `Y[k] == H*X[k]` to tolerance $10^{-12}$. The actual channel implementation is Phase 2 (`IChannel`).

---

## 4. OFDM symbol, subcarrier spacing, CP, and rule V10

### Timing parameters

With $N$ subcarriers and spacing $\Delta f=15$ kHz:

| Quantity | Formula | Default ($N=256$) | Demo ($N=64$) |
|---|---|---|---|
| Sampling rate $F_s$ | $N\Delta f$ | $256\cdot15\text{k}=3.84$ MHz | $64\cdot15\text{k}=0.96$ MHz |
| Sample period $T_s$ | $1/F_s$ | 260.42 ns | 1041.67 ns |
| Useful part $T_u$ | $N T_s = 1/\Delta f$ | 66.67 µs | 66.67 µs |
| CP length $T_{CP}$ | $N_{CP}T_s$ | $18\cdot260.42\text{ns}=4.69$ µs | $16\cdot1041.67\text{ns}=16.67$ µs |
| Symbol length $T_{sym}$ | $(N+N_{CP})T_s$ | 71.35 µs | 83.33 µs |
| Frame duration $T_{frame}$ | $N_{sym}T_{sym}$ | $14\cdot71.35=0.9990$ ms | $14\cdot83.33=1.1667$ ms |

Convention C3 defines SNR as $E_s/N_0$ per data subcarrier and uses $F_s$; all of these are computed in `derive` (`src/core/config.cpp:372-378`).

### Why the CP works

A linear channel with delays $d_l$ (in samples) performs **linear**, not circular, convolution. If we copy the first $N_{CP}$ samples of every OFDM symbol to its end (the cyclic prefix), then for each $n$ in the FFT window the "earlier" samples the channel needs are exactly the CP extension, and the result is **circular** convolution over the $N$ samples — provided the longest channel delay does not exceed the CP:

$$N_{CP}\ge L-1 = d_{\max}.$$

This is rule **V10** (`src/core/config.cpp:283-289`), which raises `ConfigError("[V10] cyclic prefix too short: ...")` when violated. For example, ETU at $3.84$ MHz has $d_{\max}=19$ samples and the default CP is $18$, so ETU is rejected with `[V10] cyclic prefix too short: N_CP = 18 < L - 1 = 19` (real output of `ex11_config_error` and CLI test `cli_reject_bad_cp`). The escape hatch is reserved for negative tests only: `allow_isi: true` (`:286`).

**→ In the code:** `src/core/config.cpp:283-289`, `:360-366` (`maxDelaySamples`), `include/ofdm/channel/pdp.hpp:15-18`; CP timing in `derive`: `:374-377`.

---

## 5. Resource grid: logical index $\ell$, FFT bin, DC, pilots

For $N$ and even $K$, the logical indices of active subcarriers are:

$$\ell \in \{-K/2,\ldots,-1\}\cup\{1,\ldots,K/2\}, \qquad \ell=0\ \text{(DC) is never active.}$$

The corresponding FFT bin is:

$$b=(\ell \bmod N + N)\bmod N.$$

For $N=256, K=200$: $\ell$ runs from $-100$ to $100$ excluding zero. Hence $b(-100)=156,\ldots,b(-1)=255,b(1)=1,\ldots,b(100)=100$. Real output of `ex05_bins`:

```text
first 5 logical l : -100 -99 -98 -97 -96
last  5 logical l : 96 97 98 99 100
first 5 FFT bins  : 156 157 158 159 160
last  5 FFT bins  : 96 97 98 99 100
```

The ordering is **ascending in $\ell$** (not in $b$): first $\ell=-100..-1$ (bins 156..255), then $\ell=1..100$ (bins 1..100). All later arrays (pilot/data/channel) are indexed by **position $a \in \{0,\ldots,K-1\}$ in this list**, not by $b$ or $\ell$. This is the trap emphasised by the `IChannelEstimator` comment: "linear interpolation over the frequency index l (NOT the active position)" (`include/ofdm/rx/ichannel_estimator.hpp:13`).

### Comb pilots and data ([GRID-2])

$$\text{pilots: } a\in\{0,D_f,2D_f,\ldots\}\cap[0,K),\qquad \text{data: the remaining } a.$$

For $K=200, D_f=8$: pilot count $\lceil K/D_f\rceil=\lceil25\rceil=25$, data $175$. Vector `logicalIndex` has length 200, `pilotPositions` = {0,8,...,192}, and `dataPositions` = the rest (first: 1,2,3,4,5,6,7,9,10). `nullBins` is every inactive bin in $[0,N)$ in ascending order: 0 (DC) and 101..155 (total 56 = 256−200).

**→ In the code:** `src/phy/frame_layout.cpp:10-38` (construction of `logical_`, `activeBins_`, `pilotPos_`, `dataPos_`, `nullBins_`, `pilots_`); declarations `include/ofdm/phy/frame_layout.hpp:10-40`; tests `tests/test_frame_layout.cpp:36-117`; example `ex05_bins.cpp`.

---

## 6. PN9 sequence as a linear feedback shift register (LFSR)

Rule `[PN-1]` is a 9-stage LFSR with feedback from stages 5 and 0:

$$s[i+9] = s[i+5] \oplus s[i],\qquad s[0..8]=1,$$

with output $pn[n]=s[n+9]$ for $n\ge0$ (code: `src/phy/frame_layout.cpp:40-53`). Because the characteristic polynomial $x^9+x^5+1$ is primitive over $GF(2)$, the output has maximal period $2^9-1=511$; in each period there are exactly 256 ones and 255 zeros (the initial state $s[0..8]$ is all ones and is counted in the period). Tests `Pn9.GoldenSequence` (first 64 bits) and `Pn9.PeriodAndWeight` (length 511, 256 ones) lock this in.

First 64 bits (real output of `ex07_pn9`):

```text
0000111101110000101100110110111101000011100110000100100010101110
```

### QPSK pilot mapping ([PN-2])

Pilot $j$ is formed from bits $pn[2j]$ and $pn[2j+1]$:

$$c_j = \frac{(1-2\,pn[2j]) + j\,(1-2\,pn[2j+1])}{\sqrt2}.$$

Since each parenthesis is $\pm1$, $|c_j|^2=(1^2+1^2)/2=1$ exactly — convention C4. First 8 pilots (output of `ex07_pn9`, rounded): $(1+j)/\sqrt2, (1+j)/\sqrt2, -(1+j)/\sqrt2, -(1+j)/\sqrt2, (1-j)/\sqrt2, -(1+j)/\sqrt2, (1+j)/\sqrt2, (1+j)/\sqrt2$. Test `Pilots.GoldenFirstEight` checks `real*sqrt(2)` and `imag*sqrt(2)` to tolerance $10^{-12}$ and `std::norm(c)=1` to $10^{-15}$.

**→ In the code:** `src/phy/frame_layout.cpp:40-68` (`pn9`, `pilotSequence`); the `FrameLayout` constructor at `:37` builds pilots for `pilotPos_.size()`; tests `tests/test_frame_layout.cpp:119-146`; example `ex07_pn9.cpp`.

---

## 7. Overhead and efficiency η, packets, padding, goodput, and SE

In each symbol, out of $K$ active subcarriers, $n_{\text{pilot}}=\lceil K/D_f\rceil$ are pilots and $n_{\text{data}}=K-n_{\text{pilot}}$ carry data. Out of $N$ time samples, $N_{CP}$ are spent on the CP. The efficiency (useful data resources over total resources) is:

$$\eta=\frac{n_{\text{data}}}{K}\cdot\frac{N}{N+N_{CP}}.$$

For the default profile: $\eta=\frac{175}{200}\cdot\frac{256}{274}=0.875\cdot0.9343066=0.8175182\approx0.8175$ (output of `ex08_derived` and `ofdm_sim`). Definition in `src/core/config.cpp:380-386`.

### Packets per frame and padding

Each packet carries $1024$ payload bits plus a 16-bit CRC (`packetBits()`, `config.hpp:24-28`), i.e. 1040 bits. Per frame:

$$b_{\text{frame}}=\text{dataRePerFrame}\cdot\log_2 M,\quad \text{dataRePerFrame}=N_{sym}\cdot n_{\text{data}}.$$

Number of complete packets: $P=\lfloor b_{\text{frame}}/1040\rfloor$; leftover bits: $\text{pad}=b_{\text{frame}}-1040P$. Peak goodput (all packets delivered correctly) is $P\cdot1024/T_{frame}$, and spectral efficiency is goodput divided by the occupied bandwidth $B_{\text{occ}}=K\Delta f$ (`src/core/config.cpp:391-403`).

Full default-profile table ($T_{frame}=0.998958$ ms, $B=3$ MHz, `dataRePerFrame=2450`):

| Modulation | b/frame | pkts | pad | peak goodput (Mb/s) | peak SE |
|---|---|---|---|---|---|
| QPSK (2 b/sym) | 4900 | $\lfloor4900/1040\rfloor=4$ | 4900−4160=740 | $4\cdot1024/9.9896e-4=4.1003$ | 4.1003/3=1.3668 |
| 16-QAM (4) | 9800 | 9 | 440 | 9.2256 | 3.0752 |
| 64-QAM (6) | 14700 | 14 | 140 | 14.3509 | 4.7836 |

> All these numbers are locked by `tests/test_config.cpp:54-67` (default) and `:111-122` (demo). `ofdm_sim --describe` prints the same values rounded to three decimals: `4.100 / 9.226 / 14.351` and `1.367 / 3.075 / 4.784`.

---

## 8. SNR, $\sigma^2$, complex Gaussian noise, and $E_b/N_0$

### Definitions

- **$E_s/N_0$ per data subcarrier:** ratio of data-symbol energy to noise spectral density. Since $E|X|^2=1$ (C3/C4), $E_s=1$ and $\sigma^2=N_0$ (in the discrete normalisation $\Delta f=1$). Therefore:

$$\sigma^2 = 10^{-\text{SNR}_{dB}/10}.$$

Code: `include/ofdm/core/conventions.hpp:13-14` (`noiseVarianceFromSnrDb`) — 10 dB gives 0.1, 0 dB gives 1.

- **Circularly symmetric complex Gaussian noise (C5):** $w\sim\mathcal{CN}(0,\sigma^2)$ means real and imaginary parts are independent, each $\mathcal N(0,\sigma^2/2)$. Hence $\mathbb E|w|^2=\sigma^2/2+\sigma^2/2=\sigma^2$. Code in `include/ofdm/core/rng.hpp:39-46`: `s = sqrt(variance/2)` and two independent normal draws for re and im. Why $\sigma^2/2$? The total power must be $\sigma^2$ and the two orthogonal components share it equally; if each had variance $\sigma^2$, total power would be $2\sigma^2$ and SNR would be off by 3 dB.

- **Relation to time-domain SNR:** only $K$ of the $N$ subcarriers carry energy. By Parseval, the total symbol energy is $K E_s$, spread over $N$ time samples, so the signal variance per time sample is $\frac{K}{N}E_s$. If time-domain noise variance is also $\sigma^2$ (thanks to the unitary FFT), time-domain SNR is $(K/N)E_s/N_0$. For the default $K/N=200/256=0.78125$, i.e. about $-1.07$ dB below the per-subcarrier SNR.

- **Relation to $E_b/N_0$:** each data symbol carries $\log_2 M$ bits, so $E_b=E_s/\log_2 M$ and $(E_b/N_0)_{dB}=(E_s/N_0)_{dB}-10\log_{10}(\log_2M)$: 3 dB lower for QPSK, 6 dB for 16-QAM, and about 7.78 dB for 64-QAM. (Important: this relation applies only to data subcarriers; CP and pilot overhead is captured in $\eta$, not in SNR.)

**→ In the code:** `conventions.hpp:13-16`; `rng.hpp:39-46`; statistical test `tests/test_rng.cpp:16-43` (mean $|v|^2\approx\sigma^2$ to 1%, re/im variance each $\sigma^2/2$ to 1.5%, and $|\mathbb E[v^2]|<0.0025$ checking circular symmetry).

---

## 9. Power-delay profiles (PDP): EPA/EVA/ETU and sampling

The 3GPP tables in `src/channel/pdp.cpp:21-34` store delay (ns) and power (dB). Algorithm `[CH-1]` (`src/channel/pdp.cpp:38-70`) has four steps:

1. **Delay to sample index:** $d=\mathrm{lround}(\tau\cdot F_s)$, round half away from zero (C9).
2. **dB to linear power:** $p=10^{P_{dB}/10}$.
3. **Merge co-delayed taps:** several delays may round to the same $d$; powers are summed in a `std::map<int,double>` (`merged[d] += p`).
4. **Normalise:** divide by the sum so $\sum P_l=1$.

### Full calculation for EPA at $F_s=3.84$ MHz

| $\tau$ (ns) | $\tau F_s$ (samples) | $d$ | $P_{dB}$ | $p=10^{P/10}$ |
|---|---|---|---|---|
| 0 | 0 | 0 | 0 | 1.000000 |
| 30 | 0.1152 | 0 | −1.0 | 0.794328 |
| 70 | 0.2688 | 0 | −2.0 | 0.630957 |
| 90 | 0.3456 | 0 | −3.0 | 0.501187 |
| 110 | 0.4224 | 0 | −8.0 | 0.158489 |
| 190 | 0.7296 | 1 | −17.2 | 0.019055 |
| 410 | 1.5744 | 2 | −20.8 | 0.008318 |

Merging: $d=0$: sum of first five $=3.084962$; $d=1$: $0.019055$; $d=2$: $0.008318$; total $=3.112334$. Normalised:

$$P_0=0.9912052364639174,\quad P_1=0.006122287926592284,\quad P_2=0.0026724756094903507.$$

These exact values are locked in `tests/test_pdp.cpp:29-32` with tolerance $10^{-14}$ and printed by `ex06_pdp`. For demo `EXP`, taps are $p_l=e^{-l/1.5}$ for $l=0..4$ and normalised: `0.504583, 0.259062, 0.133007, 0.068288, 0.035060` (`tests/test_pdp.cpp:46-60`). Thus `maxDelay` is 4 in demo and 2 for EPA.

Sampling caveat: because $d=\mathrm{lround}(\tau F_s)$, two nearby delays can become one tap, and a weak tap is not dropped but merged. The alternative (not implemented) is fractional-delay interpolation, which is more complex and would affect V10 and V11.

**→ In the code:** `include/ofdm/channel/pdp.hpp:9-18`; `src/channel/pdp.cpp:21-34` (tables), `:38-70` (`samplePdp3gpp`), `:72-84` (`exponentialPdp`); tests `tests/test_pdp.cpp:29-60`.

---

## 10. Doppler model and the Bessel function $J_0$

The Jakes model says the temporal correlation of taps between frames separated by $T_{frame}$ is:

$$\rho = J_0(2\pi f_D T_{frame}),$$

where $J_0$ is the zero-order Bessel function of the first kind. For $f_D=70$ Hz and $T_{frame}=0.998958$ ms, the argument is $x=2\pi\cdot70\cdot0.000998958=0.43936$ and $\rho=0.9523187909404301$ (test `Bessel.DopplerCorrelation`, `tests/test_pdp.cpp:69-74`). Three reference values: `rho(5 Hz)=0.9997537888205759`, `rho(70 Hz)=0.9523187909404301`, `rho(300 Hz)=0.2917059672777706` (real output of `ex06_pdp`).

### Computing $J_0$ without a Bessel library

Integral representation:

$$J_0(x)=\frac1\pi\int_0^\pi \cos(x\sin\theta)\,d\theta.$$

The implementation (`src/channel/pdp.cpp:86-96`) uses the **midpoint rule** with $n=32+\lceil|x|\rceil$ points:

$$J_0(x)\approx\frac1n\sum_{i=0}^{n-1}\cos\!\big(x\sin\theta_i\big),\qquad \theta_i=\frac{(i+\tfrac12)\pi}{n}.$$

Because $\cos(x\sin\theta)$ is smooth (analytic) and $2\pi$-periodic in $\theta$, the midpoint/trapezoidal rule over one period converges **spectrally**: error falls faster than any power of $n$. With $n\approx33$ for $x=0.439$, the error is around $10^{-13}$. Test `Bessel.ReferenceValues` (`tests/test_pdp.cpp:62-67`) checks $J_0(0)=1$, $J_0(2.404825557695773)=0$ (first Bessel zero), $J_0(1)=0.7651976865579666$, and $J_0(10)=-0.2459357644513483$ to tolerance $10^{-13}$. Why this method? To avoid depending on `std::cyl_bessel_j`, which is unavailable/inconsistent on some toolchains; hence "portable J0" in `pdp.hpp:17`.

**→ In the code:** `src/channel/pdp.cpp:86-100`; `src/core/config.cpp:388` (`rho` from `channel.rho` or `rhoFromDoppler`); tests `tests/test_pdp.cpp:62-74`; example `ex06_pdp.cpp`.

---

## 11. Frequency-domain sampling theorem behind V11

The channel frequency response at logical index $\ell$ is:

$$H(\ell)=\sum_{l=0}^{d_{\max}} h_l\,e^{-j2\pi \ell d_l/N}.$$

As a function of $\ell$, this is a trigonometric polynomial with maximum "frequency" $d_{\max}$ cycles per $N$ frequency samples. To reconstruct $H(\ell)$ from samples spaced by $D_f$ (the comb pilots), the Nyquist condition is that the sampling interval be at most half the period of the fastest component:

$$D_f \le \frac{N}{d_{\max}+1}\quad\Longleftrightarrow\quad D_f\,(d_{\max}+1)\le N.$$

This is **V11** (`src/core/config.cpp:290-294`). In the default profile, $d_{\max}=2$, so $8\cdot3=24\le256$ holds. Test `V11_sampling` (`tests/test_config.cpp:171`): EVA ($d_{\max}=10$ at $3.84$ MHz) with `pilot_spacing=32` gives $32\cdot11=352>256$ and must report `[V11]`. Exception: when `estimator == "perfect"`, we have the true channel and sampling is unnecessary.

---

## 12. Random streams: why every `(seed, SNR point)` gets its own stream

### The `seed + index` problem

Suppose stream $k$ were constructed from `seed + k`: `(baseSeed, pointIndex)` becomes `baseSeed + pointIndex`. In a sweep where `k` runs from 0 to 30 and the next sweep reuses the same seed at a higher SNR, `baseSeed+1` in the second sweep is exactly the seed of the first stream in the first sweep. The random samples **overlap completely**, badly corrupting the BER estimate variance and correlating results across sweeps. Test `Rng.NoSeedPointCollision` (`tests/test_rng.cpp:64-68`) checks exactly this: `drawBits(1,1,256) != drawBits(2,0,256)`.

### Solution: `std::seed_seq` with four words

```cpp
std::seed_seq seq{uint32(baseSeed), uint32(baseSeed>>32), uint32(streamId), uint32(streamId>>32)};
eng_.seed(seq);
```

(`include/ofdm/core/rng.hpp:27-31`). `std::seed_seq` is a standard seeding utility that distributes several input words well across the internal state of `std::mt19937_64`, so distinct `(baseSeed, streamId)` pairs produce independent-looking streams. In Phase 2 each SNR point must use its own `(seed, pointIndex)` stream (C10 in `docs/assumptions.md:18`). Tests `Rng.Determinism` (same input → same output) and `Rng.StreamIndependence` (streams 3 and 4 with the same seed differ) in `tests/test_rng.cpp:52-62`; output of `ex09_rng`: stream 3 `10101100111111000001000100100101` and stream 4 `00001011100111101010011111100000` (15 of 32 positions equal, i.e. chance-level agreement).

> **C++ note — evaluation order and the two `norm_(eng_)` calls:** `addCawgn` writes two separate statements (`const double re = norm_(eng_); const double im = norm_(eng_);`) because the call order inside a single expression like `cf64{norm_(eng_), norm_(eng_)}` may be reordered by the compiler (and was unspecified before C++17). Two separate lines fix the order and keep output reproducible (`rng.hpp:39-45`).

---

## 13. Why each validation rule V1–V14 exists

All are in `src/core/config.cpp:218-342` and tested in `tests/test_config.cpp:157-175` (parameterised test). Each rule catches a physical/implementation failure before simulation starts:

| Rule | Condition | Why? |
|---|---|---|
| V1 | $N\ge16$ | Tiny FFTs are meaningless and PocketFFT/array conventions do not work below 16 |
| V2 | $K$ even and $2\le K\le N-2$ | Symmetric indices $\pm K/2$, no DC, at least two grid bins |
| V3 | $0\le N_{CP}\le N$ | Negative CP is meaningless; CP longer than the symbol makes symbol length invalid |
| V4 | $N_{sym}\ge1$ | A frame without symbols is undefined |
| V5 | $D_f\ge1$ and $\lceil K/D_f\rceil\ge2$ | One pilot cannot track the channel in frequency |
| V6 | $\Delta f>0$ | $F_s=N\Delta f$ and all times are reciprocals; zero or negative divides by zero |
| V7 | payload positive and multiple of 8 | A packet needs at least one byte and byte alignment (CRC is 16 bits) |
| V8 | $2N_{sym}n_{\text{data}}\ge \text{payload}+16$ | At least one complete packet must fit in a frame using QPSK |
| V9 | valid channel type/pdp and parameters | Rejects unknown strings, `doppler<0`, `rho>1`, `exp_decay<=0` |
| V10 | $N_{CP}\ge d_{\max}$ (unless `allow_isi`) | Otherwise convolution is not circular and inter-symbol interference appears |
| V11 | $D_f(d_{\max}+1)\le N$ (unless `perfect`) | Nyquist sampling of the channel response (section 11) |
| V12 | valid estimator/equalizer/noise names and `zf_floor>0` | Rejects invalid strings and division by zero in ZF |
| V13 | valid policy, $0<\text{target\_per}<1$, `hysteresis≥0`, finite `margin`, `feedback_delay` in $[0,10]$ | Rejects meaningless adaptation-policy values |
| V14 | `snr_db` triple with step>0 and stop≥start, `min>0`, `max≥min` | Prevents meaningless sweeps or infinite loops (zero/negative count) |

Parameterised test `Rules/ConfigReject.ThrowsWithRuleId/*` covers 15 cases (some rules have two cases); `Config.AllowIsi` checks the V10 escape hatch (`:200-205`), and `Config.UnknownKey`, `Config.TypeError`, `Config.MissingFileAndMalformedJson` cover structural parser errors (`:177-198`).

**→ In the code:** `src/core/config.cpp:218-342`; rules are marked with comments `// V1` through `// V14`.
