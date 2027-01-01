# Third-party dependencies

| Package | Pin | Licence | Use | Linked | SHA256 |
|---|---|---|---|---|---|
| nlohmann/json | tag `v3.11.3` | MIT | Configuration parsing and serialisation | yes (`ofdm_core`, public) | `0d8ef5af7f9794e3263480193c491549b2ba6cc74bb018906202ada498a79406` |
| PocketFFT | branch `cpp`, commit `2b80f5e8f323e5c5f5aa8f4f579265d9c364728d` | BSD-3-Clause | Unitary FFT back end | yes (`ofdm_core`, private) | `32c7add122bd69bfa6d748e324a6fd4c011742c2b79cc07cb7ac27c3d8ae2e16` |
| CLI11 | tag `v2.4.2` | BSD-3-Clause | Command-line parsing | yes (`ofdm_sim` only) | `f2d893a65c3b1324c50d4e682c0cdc021dd0477ae2c048544f39eed6654b699a` |
| GoogleTest | tag `v1.15.2` | BSD-3-Clause | Unit tests | tests only | `7b42b4d6ed48810c5362c265a17faebe90dc2373c885e5216439d37927f02926` |

Tarball URLs are listed in `cmake/Dependencies.cmake` and every download is verified against the
SHA256 hash above.

FFTW (GPL-2.0-or-later) is **not** used by this project.

Python packages, only for figures and validation, not part of the C++ program and not distributed with it:
NumPy (BSD-3-Clause), SciPy (BSD-3-Clause) and Matplotlib (Matplotlib licence, based on the PSF licence).
The versions are fixed in `python/requirements.txt`.
