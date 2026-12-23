# Task: implement activity 2.1 (bit source, packets, CRC-16)

**Repository:** `~/fara/ofdm-amc` (WSL Ubuntu 24.04, C++20)
**Roadmap:** Phase 2, WBS 2.1, 4 hours, Day 6
**Result:** the C++ code for activity 2.1, its unit tests, and a small program whose output is compared with an independent Python version.

Implement only activity 2.1. Do not start modulation, OFDM, the channel, estimation or an equaliser.

---

## 1. Rules

1. **Do not change the 20 public headers of Phase 1** in `include/ofdm/`. If the task cannot be done without that, stop and report why.
2. **These files are finished. Do not change them:**
   - `python/ofdmlab/` (the independent Python version)
   - `tests/golden/crc.json` (inputs and expected values)
   - `scripts/compare_2_1.sh` (the comparison)
3. **Do not open the files in `python/ofdmlab/` before the comparison passes.** The comparison is useful only if the C++ code is written from this document. If a value differs, look for the error in the C++ code first. If you believe that the reference is wrong, stop and report it with your reasoning.
4. Never write an expected value into the code only to make a test pass, and never relax a test.
5. No new library. No memory allocation in `fillFrame`, `attachCrc`, `countErrors` or in the functions of `Crc16`.
6. Work on the branch `feat/2.1-bit-source`. Do not merge, tag or push. Do not move existing tags. Do not use `git add -A`.

---

## 2. Before you start

```bash
cd ~/fara/ofdm-amc
git status --short
git describe --tags
git tag -l 'v0.1-*'
git diff --stat v0.1-plan -- include/ofdm      # must print nothing
ls python/ofdmlab/golden_2_1.py tests/golden/crc.json scripts/compare_2_1.sh
```

- The four new items (`python/`, `tests/golden/`, `scripts/compare_2_1.sh`, and this file in `docs/plan/`) may be untracked. If anything else is modified or untracked, stop and report it.
- If one of the three files in the last command is missing, stop and report it.
- If the tag `v0.1-phase1` is missing, mention it in the report and continue.

Then create the branch and commit the supplied files unchanged:

```bash
git switch -c feat/2.1-bit-source
```

Commit: `test: add Python reference and golden data for activity 2.1`

**Small preparation.** Add `-fno-sanitize-recover=all` to the compile and link options of the sanitizer presets, so that every UBSan finding stops the test. All 77 existing tests must still pass.
Commit: `build: make sanitizer findings fatal`

---

## 3. What to calculate

### 3.1 CRC-16/CCITT-FALSE [CRC-1]

Bits are stored one per byte (value 0 or 1), in the order of transmission. A 16-bit register `R` starts at `0xFFFF`. For each bit `b`:

1. compare `b` with the top bit (bit 15) of `R`;
2. shift `R` left by one bit and keep 16 bits;
3. if the two bits were different, combine `R` with `0x1021` by XOR.

The CRC is the final value of `R`. There is no reflection and no final XOR. The number of bits can be any value, not only a multiple of 8. For 0 bits the result is `0xFFFF`.

The CRC is sent after the payload, most significant bit first. The same calculation over payload and CRC together gives 0 if the packet is correct.

Use the constants `kCrcPoly`, `kCrcInit` and `kCrcBits` of `core/conventions.hpp`. Do not write the numbers again.

### 3.2 Packets and padding [PKT-1], [PKT-2]

With 1024 payload bits, one packet has `1024 + 16 = 1040` bits. For a frame of `B` bits:

- packets: `P = floor(B / 1040)`
- padding: `B - P * 1040`

The packets come first and the padding comes last. A packet never continues in the next frame.

| Modulation (default configuration) | Bits per frame | Packets | Padding |
|---|---|---|---|
| QPSK | 4900 | 4 | 740 |
| 16-QAM | 9800 | 9 | 440 |
| 64-QAM | 14700 | 14 | 140 |

### 3.3 Filling a frame

The order is part of the definition, because it decides which random numbers follow later:

1. draw **all** bits of the frame with **one** call of `Rng::bits`, including the positions of the CRC and the padding;
2. for each packet, calculate the CRC of its payload and overwrite its last 16 bits.

Do not draw the payload packet by packet.

### 3.4 Counting errors [MET-1]

Compare the sent and the received bits of the complete packets. Ignore the padding.

- `bits`: number of packets times packet length, **including** the CRC bits
- `bitErrors`: different bits in these packets
- `packets`, `packetErrors`: a packet is wrong if at least one of its bits, payload or CRC, is wrong
- `crcFailures`: received packets whose CRC calculation does not give 0
- `goodPayloadBits`: payload bits of the correct packets only
- `modulation`: the value passed to the function

`packetErrors` comes from the bit comparison and never from the CRC. A few error patterns are invisible to the CRC, and one of them is in the test data.

---

## 4. Files and public interface

Create exactly these two public headers. The signatures shall be used as written. You may add private members and comments.

**`include/ofdm/phy/crc16.hpp`**, with `src/phy/crc16.cpp`

```cpp
// CRC-16/CCITT-FALSE. Spec: C6, C7, [CRC-1].
class Crc16 {
public:
    /// CRC of a bit string, one bit per byte, first transmitted bit first.
    static std::uint16_t compute(std::span<const std::uint8_t> bits) noexcept;
    /// Writes the 16 CRC bits, most significant first. out.size() must be 16, else std::invalid_argument.
    static void write(std::uint16_t crc, std::span<std::uint8_t> out);
    /// True if payload and CRC together give 0.
    static bool check(std::span<const std::uint8_t> packet) noexcept;
};
```

**`include/ofdm/phy/bit_source.hpp`**, with `src/phy/bit_source.cpp`

```cpp
// Random bits, packets, padding and error counting. Spec: [PKT-1], [PKT-2], [MET-1], C10.
class BitSource {
public:
    explicit BitSource(const PacketParams& packet);

    std::size_t packetBits() const noexcept;                              // payload + 16
    std::size_t packetsPerFrame(std::size_t frameBits) const noexcept;    // [PKT-1]
    std::size_t paddingBits(std::size_t frameBits) const noexcept;        // [PKT-1]

    /// One call of rng.bits for the whole frame, then attachCrc.
    void fillFrame(Rng& rng, std::span<std::uint8_t> frame) const;
    /// Overwrites the last 16 bits of every packet with its CRC. Payload and padding are not changed.
    void attachCrc(std::span<std::uint8_t> frame) const;
    /// Errors of one frame. Different sizes raise std::invalid_argument.
    FrameResult countErrors(std::span<const std::uint8_t> sent, std::span<const std::uint8_t> received,
                            Modulation modulation) const;
};
```

- The constructor raises `std::invalid_argument` if the payload length is not positive.
- `PacketParams` is in `core/config.hpp`, and `FrameResult` in `sim/metrics.hpp`. The header `phy/bit_source.hpp` may include `sim/metrics.hpp`: it holds only plain counters and includes only `core/types.hpp`, so there is no include cycle. Mention this exception in a comment.

**`tests/tools/dump_2_1.cpp`**: the comparison program of Section 6.
**`tests/test_crc16.cpp`** and **`tests/test_bit_source.cpp`**: the unit tests of Section 5.

**CMake.** Add the two source files to `ofdm_core` and the two test files to `unit_tests`. Add an executable target named exactly `dump_2_1`, built only together with the tests, linked with `ofdm_core` and the project warnings. Its output file must be `build/<preset>/dump_2_1`. If the test files are collected with a pattern, make sure that `tests/tools/` is not part of `unit_tests`.

---

## 5. Unit tests

Write the tests first and see them fail. Then write the code. Use the names below, so that `ctest -R 'Crc16|BitSource'` finds all of them.

**`Crc16`**

| Test | Expected |
|---|---|
| `CheckValue` | text `"123456789"` as 72 bits gives `kCrcCheck` (`0x29B1`) |
| `KnownValues` | 1024 zeros: `0xF00A`; 1024 ones: `0x1DA3`; `pn9(1024)`: `0x1C02` |
| `EmptyInput` | `0xFFFF` |
| `AppendedCrcGivesZero` | for payloads of 1, 7, 16, 100 and 1024 random bits, `check` is true after the CRC is appended |
| `EverySingleErrorIsDetected` | each of the 1040 bits of a packet flipped alone: `check` is false |
| `EveryBurstUpTo16BitsIsDetected` | for each length from 2 to 16 and each start position in one packet, flip the first bit, the last bit and random bits between them: `check` is false |
| `WriteOrder` | `0x8001` gives `1`, fourteen times `0`, `1` |
| `WrongSizeThrows` | `write` with 15 or 17 places raises `std::invalid_argument` |

**`BitSource`**

| Test | Expected |
|---|---|
| `PacketsAndPadding` | the table of Section 3.2; the same numbers as `derive()` for both shipped configurations; 1040 bits: 1 packet, 0 padding; 1039 bits: 0 packets, 1039 padding |
| `FrameHasValidCrcs` | after `fillFrame`, every packet passes `Crc16::check`, for all three modulations |
| `PayloadAndPaddingAreTheRawRandomBits` | a second `Rng` with the same seed, used with one call of `bits`, gives the same payload and padding |
| `RandomStreamPosition` | after `fillFrame`, the next bits of the generator equal the bits that follow a single call of `bits` with the frame length |
| `SameSeedSameFrame` | same seed and stream: same frame; another stream: another frame |
| `NoErrors` | all error counters 0; `bits` 4160; `goodPayloadBits` 4096 |
| `PaddingErrorsAreIgnored` | errors only in the padding: no bit error and no packet error |
| `TwoErrorsInOnePacket` | 2 bit errors, 1 packet error, `goodPayloadBits` 3072 |
| `PacketBorder` | bits 1039 and 1040 wrong: 2 packet errors |
| `ErrorInvisibleToCrc` | bits 100, 104, 111, 116 wrong: 4 bit errors, 1 packet error, **0** CRC failures |
| `FrameShorterThanOnePacket` | 0 packets; nothing is counted; the bits stay unchanged |
| `WrongSizesThrow` | different sizes of sent and received raise `std::invalid_argument` |
| `GoldenData` | all entries of `tests/golden/crc.json`: `crc`, `packets`, `frames` (generated from seed and stream) and `counts` |

Find the golden file with the existing compile definition `OFDM_SOURCE_DIR`.

---

## 6. Comparison program `dump_2_1`

Usage: `dump_2_1 tests/golden/crc.json`. It reads the **inputs** from the JSON file, runs the C++ classes, and prints the results to `stdout`.

It must **not** read the expected values: `crc` inside the list `crc`; `packets` and `padding` inside the list `packets`; `tx` inside `frames`; and the six counters inside `counts`. Reading them would make the comparison worthless.

**Inputs in the file**

| List | Fields to read |
|---|---|
| `crc` | `name`, `bits` (text of `0` and `1`) |
| `packets` | `payload_bits`, `frame_bits` |
| `frames` | `name`, `seed`, `stream` (both unsigned 64-bit), `payload_bits`, `frame_bits` |
| `counts` | `name`, `frame` (name of an entry in `frames`), `flip` (bit positions to invert in the received frame) |

**Output.** One value per line, fields separated by one space, line end `\n`, no other text. The groups appear in this order, and inside each group the order of the file is kept:

```
crc <name> <number of bits> <CRC, 4 hex digits, upper case>
packets <payload_bits> <frame_bits> <packets> <padding>
frame_crc <frame name> <packet number from 0> <CRC read from the frame, 4 hex digits, upper case>
frame_bits <frame name> <position of the first bit> <up to 64 bits>
count <name> bits=<n> bit_errors=<n> packets=<n> packet_errors=<n> crc_failures=<n> good_payload_bits=<n>
```

For each frame, print all its `frame_crc` lines and then all its `frame_bits` lines, before the next frame. Example:

```
crc check_123456789 72 29B1
packets 1024 4900 4 740
```

Exit code 0 on success. On a wrong call or an unreadable file, print a message to `stderr` and return 2.

---

## 7. Checks

```bash
# 1. quick test while working
cmake --preset debug && cmake --build --preset debug
ctest --preset debug -R 'Crc16|BitSource' --output-on-failure

# 2. comparison of C++ and Python
scripts/compare_2_1.sh                 # must end with: ALL BLOCKS AGREE (673 lines compared)
scripts/compare_2_1.sh asan            # the same with the sanitizers

# 3. everything, all five presets, warnings as errors
scripts/check_all.sh                   # must end with: ALL GREEN

# 4. nothing frozen or supplied was changed
git diff --stat v0.1-plan -- include/ofdm      # only the two new headers
git status --short
```

**Check that the comparison can fail.** Change `0x1021` for a moment inside your CRC function, for example by XOR with 2, and run `scripts/compare_2_1.sh`. It must report `DIFFERENT` and exit code 1. Undo the change and run it again.

**Notes**

- All 77 tests of Phase 1 must still pass. The total number of tests grows.
- `verify_phase1.py` checks that there are exactly 20 headers. It will now report the two new ones as extra. This is expected; do not change the script and do not use it as a check in Phase 2.
- If `scripts/validate_tests.py` requires new tests to be listed in a document, add them there.

---

## 8. Commits

1. `test: add Python reference and golden data for activity 2.1` (supplied files, unchanged)
2. `build: make sanitizer findings fatal`
3. `feat(phy): add CRC-16/CCITT-FALSE [CRC-1]` (with its tests)
4. `feat(phy): add bit source, packets and error counting [PKT-1, PKT-2, MET-1]` (with its tests)
5. `test: add dump_2_1 for the comparison with Python`

Update `docs/README.md` if it lists source files or documents. The folder `results/` must not be committed.

---

## 9. Finished when

- [ ] the two headers have exactly the interface of Section 4 and name their equation tags
- [ ] all tests of Section 5 exist and pass
- [ ] `compare_2_1.sh` ends with `ALL BLOCKS AGREE (673 lines compared)` for `release` and `asan`
- [ ] the comparison was shown to fail with a wrong polynomial, and the change was undone
- [ ] `check_all.sh` ends with `ALL GREEN`, with no warning
- [ ] the 20 frozen headers and the supplied files are unchanged

---

## 10. Report to the owner

1. `git log --oneline` of the new commits and `git status --short`
2. the checklist of Section 9 with yes or no
3. the complete output of `scripts/compare_2_1.sh`
4. the last lines of `check_all.sh` and the new number of tests
5. the output of `git diff --stat v0.1-plan -- include/ofdm`
6. the time needed, and anything that was unclear or different from this document

Then stop. The owner decides about the merge and about activity 2.2.
