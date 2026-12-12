# Validation

[Documentation](README.md)

## BLE connection settings on Waveshare — 2026-12-12

Both ESP32-S3 targets built and relinked in Linux. All 33 Linux tests passed,
including the new simulated radio checks. The 12 selected Windows checks
passed, including the 23 desktop tests. CPack verified the packed applications.
The offline image contract suite passed all 12 tests.

The registered Waveshare received one working-tree update from 0.7.3.
The installed application matched the saved release image. The maintenance
descriptor, handler, registration and compatible rollback were checked before
writing. Independent physical BOOT/RESET recovery had previously been verified
on this unit. All four segments verified. The maintenance HID responded after
restart and Windows reported a healthy HID UPS. The board reconnected to the
same R2500 V2. All 2,876 overlapping archive records matched byte for byte
as four new records rotated into the full 2,880-record history.

Over 100 one-second USB samples, the controller reported +18 dBm, a 10 s
supervision timeout and Coded PHY in both directions. The valid frame count
increased by 224. No disconnects, invalid frames or HID send errors occurred
during this observation, which included a brief obstruction. Sampled main
and settings ages peaked at 1.5 s. RSSI also varied outside the obstruction
window. The run did not isolate the effect of any single setting or measure
radiated power, long-term reliability or recovery from a real disconnect.
Pocket was not flashed.

## Focused Windows identity builds — 2026-11-03

The identity regression previously built the desktop test executables as part of
the root product's default target, although it ran only the Monitor and Widget
checks. `ALLPOWERS_DESKTOP_TESTS_IN_ALL=OFF` now leaves all 23 desktop CTest
registrations intact and omits those unused binaries from this regression's
default builds. Normal builds retain the default `ON`; the explicit
`desktop-test-binaries` target also remains available in the focused build.
Clean, dirty, reverted, driver-payload and child-CMake scenarios are unchanged.

The first local comparison was 300.81 s before and 286.76 s after (4.7% shorter)
for the complete identity regression. This is a single-run measurement, not a
guaranteed CI speedup. Evidence is outside Git in
`build/windows-build-speed-20261103/`; CI timings are recorded by the existing
per-phase diagnostics.

## Windows standalone startup bounds — 2026-11-03

GitHub run `41704548256` on `96768ed` failed only the root `single-exe` and
`widget-single-exe` checks: both initial system-language processes exceeded the
20-second process timeout without producing a JSON report. Concurrent build
contracts were still compiling. The nested checks of the same product EXEs
later passed (14.27 s and 5.35 s), as did all 23 nested Qt tests and the clean,
dirty and reverted identity builds. The saved log does not identify a blocked
application function or prove a deadlock. The external deadline included process
and Qt initialization as well as the application's own readiness check, while
the smoke processes were scheduled alongside build contracts.

Root and standalone-app isolated EXE tests now use CTest `RUN_SERIAL` so their
startup does not compete with other tests in the same scheduler. The bounded
process allowance is 60 seconds; the application's ten-second readiness check
and its failure conditions are unchanged. The outer test limit is 360 seconds
for all five languages and the remaining license/service/payload checks.
Failures are never retried or accepted. Each launch records elapsed time,
deadline, exit result, stdout and forced Qt stderr in the existing CI artifacts.

A synthetic process with a 21-second startup reproduces the old policy's false
timeout and succeeds with the new production helper. Negative controls still
reject a nonzero exit, an explicit FAIL report and a hung process; they verify
that a previous PASS report is removed and fresh diagnostics survive failure.
This is a controlled timing regression, not a reproduction of the original
runner's unknown internal stall. Evidence is kept outside Git in
`build/windows-smoke-20261103/`.

## Ten-hour fuzz campaign and corpus refresh — 2026-11-03

Commit `2b3061fe60841c0b1ed1381dc8c2f6f005432bf3` completed ten one-hour
rounds of five parallel Clang 18 fuzzers with fatal ASan/UBSan: **50/50 checks
passed, 36,934,478,934 inputs, no sanitizer errors, crashes or timeouts**.
Saved SHA-256 checks passed for the frozen binaries, test plan and source
archive; all 1,364 archived source files matched Git and the campaign source.
No device access was involved. Raw evidence and all 2,103 original corpus files
remain in `build/fuzz-soak-20261103-2b3061f/` outside Git.

Incremental comparison found two additional synthetic archive inputs (480
decoded bytes). Archive execution features increased from 1,255 to 1,257;
no new coverage edges were found. These inputs extend test coverage, not
reproduce a discovered defect. No product-code change was needed.

The final corpus also incorporates `REDUCE`: merging shorter candidates from
the union of old seeds and the full campaign replaced/removed 218 previous files,
added 152 files and kept 730 unchanged. Generated examples are preserved. The
retained corpus decreased from 948 files / 130,618 decoded bytes to **882 files /
117,380 bytes (10.13% fewer bytes)**, including both new archive discoveries.
See [target counts and provenance](../tests/fuzz/corpus/README.md#ten-hour-refresh--2026-11-03).

Replay with identical LLVM coverage binaries from the campaign snapshot reached
454/576 mapped lines (78.82%) and 526/550 branch outcomes for old seeds, full
candidate union and final retained inputs. Source-coverage comparison restored
one HID wire and seven archive inputs omitted by the initial reduction. Direct
replay additionally restored one four-byte HID server input to retain its 869
features (867 without it), although merge alone reported no missing features.
No covered lines or branch outcomes were lost. Fresh staging from repository text
passed ASan/UBSan replay for all five targets, and a second merge of the old/new
union added zero features or edges. Audit, manifests and selection logs are in
`build/fuzz-refresh-20261103-2b3061f/`; final HTML/JSON coverage is in its
`reduction-coverage/` subdirectory. Raw reports and original inputs stay outside Git.

**No vulnerabilities were detected by this campaign; their absence is not
proven.** Coverage is limited to portable headers mapped into these harnesses,
not the whole repository. Windows UI/transports, device SDK behavior,
concurrency and uncalled code require separate verification.

## Firmware host test split — 2026-11-02

The former `firmware_test` is split into eight Linux-only executables: controls,
history, graph snapshots, graph projection, frame rasterization, graph rendering,
display frames and display tiles. All original assertions, template instances and
exhaustive loops remain. CTest, Mull and static analysis include the new targets;
Windows still builds only portable native tests. The firmware include allowlist
is explicit and its contract rejects unregistered native test sources.

The measured product-line set is unchanged: 1,399/1,399 lines (637 core and 762
host-tested firmware). The mutant identity set is also unchanged at 1,096:
1,004 killed, 21 timed out, 71 accepted survivors and zero uncovered or unreviewed
mutants. The accepted baseline was not changed. Three formerly timed-out catalog
mutants now fail assertions. Direct buffer guards and wrapped-ring checks retain
detection of five bounds mutations previously caught through later heap use in
the combined executable.

On this local WSL host, summed Mull execution time for the firmware tests fell
from 135.8 s to 91.9 s (32%); all Mull runs fell from 147.0 s to 102.9 s (30%).
These timings exclude compilation and are not a GitHub runner benchmark.
Comparison data and raw reports remain in the ignored
`build/firmware-test-split-20261102/` directory.

## v0.7.3 eight-hour fuzz campaign and corpus refresh — 2026-11-01

Commit `e1b0979fe2c6ec11cced3defe4ec7c3c4900a0d5` completed eight one-hour
rounds of five parallel fuzzers under ASan/UBSan, using 946 retained inputs plus
generated seeds. All 40 checks passed: 30,282,636,187 inputs, no sanitizer errors,
crashes or timeouts. Exact binaries, source snapshot, raw logs and all original
corpus files remain in `build/fuzz-soak-20261101-e1b0979/`.

Of 939 new corpus files, coverage-preserving selection kept two additional
synthetic sequences (780 decoded bytes): HID server and archive. These preserve
new libFuzzer execution features, bringing the retained set to 948 inputs.
See [provenance and counts](../tests/fuzz/corpus/README.md#v073-refresh--2026-11-01).

LLVM replay on identical binaries of this exact source revision reached
454/576 mapped lines (78.82%) and 526/550 branch outcomes with the previous
seeds, full campaign and final retained set alike. No mapped line or branch
outcome growth was observed in this run, and minimization lost none. These
are mapped portable-header counts, not whole-product coverage; they must not
be compared directly with percentages using another source revision's maps.
Fresh repository staging passed sanitizer replay and a second merge added zero
libFuzzer features or edges. The HTML/JSON report and selection evidence are in
`build/fuzz-refresh-20261101-e1b0979/`.

## Eight-hour fuzz campaign and corpus refresh — 2026-11-01

Commit `80458d29a3c8c27285b794d2a31b1b611fde4231` (`v0.7.1`) completed eight
one-hour rounds of all five fuzzers under ASan/UBSan: 40/40 checks passed,
29,427,724,473 inputs, no sanitizer errors, crashes or timeouts. No hardware
access was involved. The finished campaign and original corpora are preserved.

Coverage-preserving minimization retained 702 additional synthetic inputs
(113,825 decoded bytes), including the first retained Archive and Telemetry
corpora. All 946 retained files are hash-named text inputs, staged by CMake and
included in the reviewed source inventory. See [provenance and target counts](../tests/fuzz/corpus/README.md).

An isolated snapshot of the campaign commit was replayed with Clang 18 LLVM
coverage instrumentation. Old seeds reached 443/565 mapped lines and 503/556
branch outcomes; the full campaign and final repository seeds both reached
449/565 lines (79.47%) and 532/556 outcomes. Eight archive inputs were added
after source-coverage comparison to retain outcomes missed by the initial
libFuzzer merge. Fresh repository staging passed sanitizer replay and a second
merge added no libFuzzer features or edges for any target.

This denominator covers only portable headers mapped into the five harnesses,
not all project code or Windows/device behavior. Unrelated working-tree changes
are not part of this measurement. HTML, JSON, merge logs and replay evidence:
`build/fuzz-refresh-20261101/`; original campaign: `build/fuzz-soak-20261101/`.

## Graph coordinate reuse hardware check — 2026-11-01

The registered Waveshare received one diagnostic update reusing exact graph
heights and age-column intervals within each draw. Five alternating pairs used
the preceding renderer and the new path on identical snapshots of 2,278–2,282
points: 8.3132 / 7.5258 ms (9.47% less elapsed time), with matching canvas CRCs.
Host checks compare against the independent original renderer and exhaust the
cursor's age domain in ascending, descending and shuffled order. The
[profiling record](profiling.md#reusing-exact-graph-coordinates--2026-11-01)
separates paired results from ordinary windows with different live-ring sizes.

The exact preceding package was preserved externally and installed ROM MD5
matched. Before writing, candidate source/image/partition/history contracts,
compiled maintenance descriptor, handlers/registration and compatible rollback
were checked. Independent physical BOOT/RESET recovery was previously verified
on this unit. All four written segments verified; NVS/history were retained and
no eFuse written. Pocket was not flashed.

All 2,257 initial records survived byte-identically in four new snapshots.
Two simultaneous readers validated 2,263 records each in 7.082 / 7.180 s;
50 maintenance probes passed (maximum 0.434 ms). Fresh Central/GATT, UPS and
maintenance remained available with zero send/history errors. Minimum free
stack was 1,620 bytes in the main loop, 7,352 in the BLE worker, 4,316 in history,
1,928 in NimBLE and 3,008 in USB. The main page was restored by USB without
button events or station changes. Exact images and raw reports remain external;
this bounded run does not cover extended or failure-path scenarios.

Release regression work added exact-capacity/equal-time snapshot cases,
inclusive horizon and excluded-record graph checks, single-trace changes,
high-byte panel addresses, stripe batching and SPI wire-cost boundaries. These
checks killed 24 additional mutations in the same 1,096-mutant set. The remaining
32 new survivors were individually reviewed: 30 preserve output/wire-cost
semantics, and two introduce undefined reads confirmed by isolated Clang
ASan/UBSan replays (`memcmp` beyond the stripe and `firstAge[248]`). The original
full firmware-host control passed the same sanitizer build. Those two are
classified as sanitizer-confirmed defects, not equivalences. The measured score
was 93.52%, with 1,001 killed, 24 timeouts, 71 reviewed survivors and no uncovered
mutations. Acceptance preserves statuses and does not change the score.

## History snapshot and remote page hardware check — 2026-11-01

The registered Waveshare received one update combining snapshot copying, ages
and gap flags in one reverse pass, plus profiling-only USB page selection. The
exact preceding image was preserved externally and its installed ROM MD5
matched. Candidate image/source/partition/history contracts, compiled maintenance
descriptor, handlers/registration and compatible rollback were checked before
writing. Independent physical BOOT/RESET recovery was previously verified on
this unit. All four written segments verified; NVS/history were retained and no
eFuse written. The ordinary images omit the page command; USB contracts remain
unchanged.

Five pairs on one frozen 2,314-point input averaged 8.7946 ms reference /
6.7790 ms fused (1.30×); record/age/flag digests and counts agreed. Ordinary
snapshot time averaged 12.372 / 7.113 ms and full draws 37.944 / 29.050 ms, with
different live-ring sizes after reboot. The new mutex region averaged 7.099 ms;
the old lock duration was not measured. See [method and tradeoffs](profiling.md#history-snapshot-and-diagnostic-page-control--2026-11-01).

USB selected pages 0 → 1 → 2 → 0 and 2 → 0, without button events, station
changes or restart. The main page was restored. All 2,238 initial records survived
byte-identically in four snapshots. Two readers validated 2,252 records each;
50 concurrent maintenance probes passed (maximum 0.423 ms). Fresh Central/GATT,
UPS and maintenance remained available, with zero send/history errors. Minimum
free stack was 1,556 bytes in the main loop and 1,928 in NimBLE.

Independent host tests cover wrapped/full rings, overlap filtering, age/clock
boundaries, gaps and invalid inputs. Coverage was 100% (core 636/636, firmware
738/738). Both targets built on Linux with profiling enabled/disabled; Linux
runtime/contracts, Windows Qt 23/23, core/contracts 8/8 and CPack/UPX passed.
Pocket was not flashed. Raw reports and exact images are external; Waveshare
remains on the diagnostic image. Physical recovery, LCD readback and extended
failure-path tests were not repeated in this iteration.

## Dirty rectangle/SPI-window hardware check — 2026-11-01

The registered Waveshare received one update using small dirty rectangles and
one selected SPI transaction per window/payload, at the previous 20 MHz. Exact
previous images were preserved externally and installed ROM MD5 matched. Before
writing, candidate source/image/partition/history contracts, compiled maintenance
descriptor, handlers/registration and compatible rollback were checked. The
independent physical BOOT/RESET path was verified previously on this unit. All
four written segments verified; NVS/history were preserved and no eFuse written.

Five paired real SPI updates from identical old shadows/new framebuffers averaged
18.652 ms old / 7.659 ms new (2.44×), with equal encoded-shadow CRCs. Pixel payload
fell 95.92%, or 95.10% including address bytes. The user confirmed normal physical
image, colors and line updates. Full ordinary graph draws averaged 48.265 /
31.152 ms, but live history differed after reboot. The [profiling record](profiling.md#dirty-rectangles-and-spi-windows--2026-11-01)
separates paired measurements, ordinary windows and verification limits.

All 2,211 initial records remained byte-identical in four checked new snapshots.
Two simultaneous readers obtained valid 2,224-record archives; 50 maintenance
probes passed (maximum 0.798 ms). Fresh Central/GATT, UPS and maintenance remained
available; response/UPS/vendor/history errors and observed restarts were zero.
Main-loop free-stack watermark was 1,556 bytes in the diagnostic image.

Independent host checks reconstruct patches, command addresses, colors and
rotation for both boards, including allocation fallback and dense-row encoding.
Host coverage was 100% (core 636/636, firmware 648/648). Both targets built and
relinked on Linux with profiling enabled/disabled; Linux runtime/contracts,
Windows Qt/core and CPack/UPX passed. Pocket was not flashed. The Waveshare stays
on the diagnostic image; raw reports and exact packages remain external. No LCD
RAM readback, long soak, USB suspend/unplug or battery/BLE failure test was done.

## Graph projection/raster hardware check — 2026-11-01

The registered Waveshare received one update adding an exact cached age
projection, direct line spans and conservative coalescing of repeated curve
pixels. The exact preceding package was preserved externally and its ROM MD5
matched. Candidate source/image/partition/history contracts, compiled maintenance
descriptor, handlers/registration and compatible rollback were checked before
writing. Independent BOOT/RESET recovery was previously verified on this unit.
All four written segments verified; NVS/history were preserved, with no eFuse
operation. Pocket was built, not flashed.

Five paired curve raster tests on identical board point snapshots averaged
13.534 ms old / 8.502 ms optimized (1.59×), with matching canvas CRCs. Ordinary
graph refresh averaged 59.036 ms before / 45.783 ms after, but the live history
differed after reboot. The user confirmed normal image, colors and labels. The
[profiling record](profiling.md#exact-graph-projection-and-raster-work--2026-11-01)
separates these comparisons and their limitations.

All initial 2,191 records remained byte-identical in four checked new snapshots.
Two simultaneous readers obtained full valid 2,201-record archives and 50/50
maintenance probes passed during load (maximum 0.425 ms). Fresh Central/GATT,
UPS and maintenance survived; response/UPS/vendor and history errors were zero.
Main-loop minimum free stack remained 1,723 bytes in the diagnostic image.

Independent host tests checked the full integer-age domain, line clipping and
both plot layouts, including overlaps, gaps and source overlays. Host coverage
was 100% (core 636/636, firmware 542/542). Both targets built/relinked on Linux
with profiling enabled/disabled; Linux runtime/contracts, Windows Qt 23/23,
core/contracts 8/8 and CPack/UPX passed. Raw data and exact packages remain
external. Waveshare stays on the diagnostic image; no long soak, suspend/unplug
or battery/reconnect failure test was performed.

## Stack watermark and repeat profiling check — 2026-11-01

The registered Waveshare received one diagnostic update that samples current-task
stack watermarks. The exact preceding package was preserved externally and its
ROM MD5 matched. Candidate source hashes, compiled maintenance descriptor and
handlers/registration, partition/history/image contracts and compatible rollback
were checked; the previously verified independent physical BOOT/RESET recovery
record applies. All four written segments verified; no eFuse or NVS/history erase
was performed. The first host probe ran before USB enumeration completed; the
collector then used a bounded enumeration wait and normal interface checks passed.

Under three minutes of two-client archive traffic, diagnostic/maintenance reads,
normal BLE and history writes, all three display pages were exercised. Fifty
archives validated 108,774 records, and 2,887/2,887 maintenance probes succeeded.
Observed minimum free stack in bytes: loop 1,723/8,192, BLE worker 7,312/10,240,
history 4,312/6,144, NimBLE host 1,920/5,120, USB 3,032/4,096. No restart or
send/history failure was observed. These watermarks include instrumentation and
do not prove the worst case for unexercised paths or interrupt stacks.

Repeat profiling found HID send/wait/pacing dominant during archives. Page-zero
drawing remained about 12 ms; graph drawing averaged about 44 ms in eight draws.
CRC remained small; occasional history-write latency reached 12.124 ms. The
[measurement record](profiling.md#stack-watermarks-and-repeat-profile--2026-11-01)
contains exact timings, sample counts and comparison limits, including the
overlapping pre/post archive ranges rather than a claim of no regression.

All initial 2,170 records remained byte-identical in 54 checked snapshots. Saved
station, fresh Central/GATT telemetry, USB maintenance and UPS reporting survived;
Windows battery was OK at 100%. Both targets built/relinked on Linux with the
sampler enabled/disabled; Linux runtime/contracts 10/10, Windows Qt 23/23 and
core/contracts 8/8, and CPack/UPX checks passed. Pocket was not flashed. The board
remains on the diagnostic image; private identities, raw reports and images are
external. No long soak, USB suspend/unplug, battery-transition or BLE reconnect
test was performed.

## Changed display row hardware check — 2026-11-01

The registered Waveshare was updated once from the bounded-HID diagnostic image
to the image that skips unchanged physical display rows. The exact old package
was preserved externally and its installed ROM MD5 matched. Candidate source
hashes, image/partition/history contracts, compiled update descriptor and
maintenance handlers/registration were checked before writing. The independent
physical BOOT/RESET path was previously verified on this unit. All four written
segments verified; NVS/history were preserved and no eFuse was written.

Dashboard page zero mean draw elapsed time improved from 55.164 to 11.816 ms
in two 20-second windows (20 draws each); 94.5% of rows were skipped in the new
window. The user confirmed normal image/colors and changed pages. Full redraws
remain synchronous. The [profiling record](profiling.md#changed-display-rows--2026-11-01)
also records the archive timings without claiming an archive speed improvement.

All initial 2,148 records survived byte-for-byte in the checked snapshots. Two
simultaneous readers each obtained a valid 2,157-record archive; 50 maintenance
probes passed during that load (maximum 0.390 ms). Saved station, fresh BLE/GATT,
USB maintenance and UPS reporting were retained; Windows battery remained OK at
100%. Response/UPS/vendor send failures and history errors were zero.

Both targets built and relinked on Linux with profiling enabled and disabled.
Linux runtime/contracts, Windows Qt/core tests and CPack/UPX passed. Measured
host line coverage was 100% (core 636/636, firmware 437/437). Pocket was not
flashed. Raw reports, exact images and identities remain external; the Waveshare
remains on the diagnostic working-tree image. Long soak, battery transitions,
USB suspend/unplug and physical Pocket display behavior were not checked.

## Bounded HID batch hardware check — 2026-11-01

The same Waveshare was updated once from the ROM-profiling image to a diagnostic
working-tree image with bounded HID batches. The exact preceding package was
preserved externally and matched the installed application's ROM MD5. Candidate
source/image/partition/history contracts, the compiled maintenance descriptor,
handler and registration were checked before writing; the previously verified
physical recovery record still applies. All four written segments were verified,
with no eFuse operation or second write. Pocket images were built, not written.

| Check | Observed result |
| --- | --- |
| Single-reader archive | Before: 2,125 records in 19.380 s. After: three 2,136-record reads in 3.880/4.313/4.322 s; median improvement 4.49× |
| Concurrent independent readers | Two complete 2,138-record snapshots in 6.079/6.158 s, all record CRCs and archive digests valid |
| Maintenance under concurrent load | 50/50 valid Feature probes; median 0.288 ms, maximum 0.422 ms; no reboot requested |
| Preservation | Every initial 2,125 record retained byte-for-byte; saved station unchanged |
| Runtime | Fresh BLE/GATT, UPS and vendor HID active; Windows battery `OK`, 100%; zero response/UPS/vendor send failures and history errors |

The [profiling record](profiling.md#bounded-hid-batches--2026-11-01) explains
the soft budget and measurements. Both profiles built with instrumentation on
and off. Linux runtime/contracts passed and measured host coverage stayed 100%
(core 636/636, firmware 409/409). Windows Qt/core checks and CPack/UPX passed.
The board remains on the working diagnostic image. Raw data, exact packages and
private identities stay outside Git. This does not verify battery transitions,
USB suspend/unplug behavior or a long soak.

## Working-tree ROM CRC and Waveshare profiling — 2026-11-01

The registered Waveshare 1.47 was updated once from release `0.7.0` to the
`0.7.2-dirty` diagnostic working-tree image. The candidate's compiled maintenance
descriptor, handler/registration, ROM CRC symbol, source hashes, partition/image
and AHP3 contracts were checked before writing. Independent physical BOOT/RESET
recovery had been verified previously on this unit; it was not repeated here.
The installed application's ROM MD5 matched the downloaded `0.7.0` package, whose
complete checked copy was preserved externally alongside the registered
compatible rollback. Writing verified all four segment digests and preserved
NVS/history; no second write or eFuse operation was performed.

After boot, maintenance Feature access, telemetry HID and UPS HID were available.
The board reconnected by BLE/GATT with fresh 100% telemetry, and Windows reported
the UPS `OK`, 100%, on mains. All 2,095 pre-update archive records remained
byte-for-byte identical, the selected station was unchanged, and no history
errors appeared. New normal records were appended. Display initialization and
draw calls were observed through diagnostics, not a new visual inspection.

At 240 MHz, ROM CRC agreed with the table/independent bitwise implementation in
all 12 length/backend cases. Three checked archive reads of 2,103–2,104 records
took 18.221–19.516 s with Windows viewers active. The
[on-board profiling record](profiling.md#on-board-rom-crc-and-runtime-measurements--2026-11-01)
describes timing scope, CRC results and transport limits. The board was left
working on the diagnostic image; its bounded CRC comparison had completed.
Raw reports, device identities, exact images and recovery material remain outside Git.

Both board profiles built with profiling enabled and disabled. Linux passed 11
selected runtime/build-contract tests; portable host line coverage remained
100% (core 636/636, measured firmware 402/402). Windows passed 23 Qt tests and
eight selected core/contract tests; CPack/UPX and packed application checks passed.
Pocket was built but not written. Battery transitions, shutdown policy and a
long soak were not verified by this run.

## Released v0.7.0 on both adapters — 2026-10-31

Hardware checks used the published [v0.7.0 release](https://github.com/borro/allpowers-bridge/releases/tag/v0.7.0),
commit `3259fb70a85e6594ab6cacb266e80b5aa978a068`. Downloaded firmware archives
and the Windows Widget matched the release SHA256 sums. Firmware manifests,
source hashes, service HID descriptors/handler/registration, partition boundaries
and history compatibility were checked before writing. Each board was explicitly
selected and matched to its private registered identity; physical ROM recovery
had been verified previously, not repeated during this session.

| Check | Waveshare 1.47 | Pocket 0.96 |
| --- | --- | --- |
| Release installation | Two writes, each with all four segment digests verified; the second entered ROM through the first release boot's service HID | One write, with all four segment digests verified; no second write |
| Runtime | Firmware reports `0.7.0`; service, telemetry and UPS HID available | Firmware reports `0.7.0`; display, service and telemetry HID available; UPS HID appeared after station connection |
| Saved state | All 577 pre-update archive records retained byte-for-byte; archive grew to 581 after the two writes. NVS station settings retained; only the boot counter changed in the compared NVS snapshots | Saved station matched the pre-write NVS record. The new-format archive initialized empty without errors; old-format record retention is not claimed |
| Epochs | Persistent epoch advanced from 4 to 5 to 6 across the two writes | First release boot used epoch 1; the automatic restart that enabled UPS after connection used epoch 2 |
| Native release Widget | Visible desktop frame, fresh readings, complete archive import and no history errors | Visible desktop frame, fresh readings, complete archive import and no history errors |
| Independent HID reader alongside Widget | Complete checked archive read succeeded | Complete five-record archive, including two dated records, passed record CRC and whole-archive digest checks |
| Windows UPS | Healthy, 100% charge, on mains | Healthy, 100% charge, on mains while Waveshare was paused |

Pocket initially searched for the same saved station already used by Waveshare.
Waveshare was temporarily placed in ROM through its service HID, without writing
flash. Pocket then established the BLE connection and produced fresh telemetry:
the direct probe observed 52 valid frames with a 222 ms main-frame age. Its
20-second Widget check passed with zero USB failures, zero UPS send failures,
78 UPS sends and a 49 ms snapshot age. Widget and the independent archive reader
used separate HID handles; this session did not run Monitor alongside Widget on
Pocket. These observations do not establish a general station connection limit.

After checking Pocket, its service HID successfully entered ROM to release the
station. Waveshare was reset back into the application and reconnected; Pocket
was then returned to application mode. The Widget was switched back to Waveshare
and passed a 15-second check with a complete 851-point archive import, zero USB
or UPS send failures, and a 50 ms snapshot age. The normal release Widget was
left running on Waveshare. These temporary pauses/resets made no firmware writes.

The Waveshare second write above is historical evidence from before the rule
change, not a requirement for future updates. Current rules require checking the
candidate's update path and independent physical recovery **before the first
write**, then checking service HID and normal operation after boot. Routine
updates write once: a second write cannot prevent loss of access on the first.

Battery discharge/charge transitions, Windows shutdown policy, USB unplug/replug,
sleep/resume and a sustained load/soak test were not performed in this session.
Private identities, raw reports, settings, NVS/history readbacks and recovery
packages remain outside Git. The old Pocket application was not backed up for
this update, as requested by the owner. A validated copy of its installed release
package is registered privately for future recovery.

## Epoch chart follow-up — 2026-10-30

Monitor's epoch view replaces the undated-only graph. It combines dated and
undated archive rows, sorts numerically by boot epoch and uptime, and renders
separate equally sized sections. Within each section samples follow record
order; their original UTC values remain intact for CSV export. Tests cover mixed
records, numeric epoch ordering, gap/boot boundaries, empty/single/2880-record
views, many epochs, zoom persistence and restoring the selected view on restart.
Archive, desktop, Widget, languages and translation checks passed; CPack and
formatting checks passed. A real Waveshare import displayed 30 records in four
epochs with zero USB failures; Monitor was left running in that view. No firmware
was changed for this presentation update.

## Boot epochs and AHP3 — 2026-10-30

The new history revision uses AHP3 only and HID protocol 2. Previous validation
sections below are historical results for their stated implementations; the old
CDC harness, frozen transports and AHP1/AHP2 readers are no longer shipped.
Earlier coverage/mutation totals do not establish coverage of the new epoch code.

New regression tests exercise durable epoch reservation, persistence failures,
overflow refusal, one clock anchor per boot, invalid/stale time, reboot recovery,
late anchors after reopening SQLite, same-second distinct records, duplicate
imports, conflicting dates and the separate undated chart. The production HID
server/session/import path is tested together. HID wire fuzzing now includes
clock-anchor arithmetic. Both HID fuzz harnesses and their failure control passed
another 300-second campaign with fatal ASan/UBSan enabled.

Windows passed all 31 project checks, all 22 desktop tests and 74 maintenance
tests; Linux passed all six portable runtime tests. Both firmware profiles built,
formatting controls passed and CPack produced the checked Windows ZIP. Targeted
archive/chart/Widget tests passed again after the final display-only corrections.

The explicitly selected Waveshare was then transitioned to a compatible AHP3
recovery image and the main image. A real second write of the main image entered
ROM through that image's maintenance HID and verified every segment. ROM NVS
readbacks proved persistent epochs 1, 2 and 3 and unchanged station settings;
the final inspection reset started epoch 4. The first main-boot archive's three
records survived the next write byte-for-byte, including its dated anchor and
undated records. Incompatible AHP1/AHP2 statistics were intentionally discarded;
pre-transition NVS/history, desktop databases and recovery images remain private.

Monitor and Widget then ran together against the real board, imported complete
independent archives with zero corrupt records or USB failures, and synchronized
epoch 4 automatically. Both SQLite databases retained epoch 1 without invented
dates and reconstructed dates for epochs 2/3/4 from their own anchors. Monitor's
separate record-order view displayed the remaining undated point. Widget stayed
fresh after Monitor exited. Windows reported the UPS healthy, 100% and on mains;
firmware UPS sends advanced with zero failures. The compatible tested rollback is
pinned in the private maintenance profile.

Pocket was built but not flashed. Battery transitions, Windows shutdown policy,
USB unplug and sleep/resume are not established by this run.

## HID hardware maintenance — 2026-10-30

The explicitly selected Waveshare was updated with the HID image after identity,
physical recovery, compatible rollback and USB/partition contract checks. Private
pre-write application, NVS/history and desktop backups are stored outside Git.
Both actual writes verified all four segment digests; the second write entered
ROM through the first new image's preserved maintenance HID. ROM readbacks after
each write retained all 2880 previous archive records byte-for-byte and the
station target. Only the SDK's `phy:cal_data` logical NVS value changed.

Windows enumerated maintenance, UPS and telemetry HID collections, with no
application CDC port. Maintenance Feature access and CRC-checked live telemetry
remained available during concurrent native Widget and Monitor operation.
Both clients received complete independent 2880-record snapshots with zero bad
records or USB failures. Of these, 2877 records lacked a usable wall-clock date;
three were imported as dated points, and existing local history was retained.
Monitor collected 268 fresh snapshots in 90 seconds; Widget remained fresh after
Monitor closed and passed its 100-second desktop visibility/report check.
The rebuilt Widget was then restarted normally with its existing settings.

Windows reported the HID UPS battery present and healthy, at 100% on mains.
Firmware UPS report counters advanced with zero send failures during the load.
This does not verify battery transitions, Windows shutdown policy, USB unplug,
sleep/resume or absent-station recovery. Pocket hardware remains untested for
this migration. Identifying reports and recovery images are private.

## HID host verification — 2026-10-30

Local results for the uncommitted HID implementation based on `e1f81da`:

| Check | Result |
| --- | --- |
| libFuzzer + fatal ASan/UBSan, 300-second budget per harness | BLE 233,720,430 inputs; legacy CDC 1,413,715; HID wire 49,668; HID archive server 6,052,713. No failures; deliberate-error control passed. |
| Mull | 921 mutations: 859 killed, 3 timeouts, 59 reviewed survivors, zero uncovered or unreviewed. HID specifically: 115 killed, 3 equivalent minimum-boundary mutations. |
| Linux line coverage | Core 307/307; host firmware 996/996. |
| Windows line coverage | Core 320/320; host firmware 1041/1052 (98.95%); applications 5769/6305 (91.50%). All existing thresholds passed. |
| ASan/UBSan and Valgrind | Seven sanitizer tests including the deliberate-error control; six Memcheck tests; no unexpected errors or leaks. |
| Static analysis | MSVC 29/29 units, Clang-Tidy 7/7, Cppcheck 7/7; no findings. Analyzer failure controls and actionlint/ShellCheck passed. |
| Maintenance tooling | 74 tests passed. Public-source, formatting and secret audits passed. |

Added two HID fuzz harnesses and synthetic seeds for valid requests, malformed
reports, fragment damage, two snapshots, a busy third reader, retries and expiry.
The accumulated HID corpora and additional seeds were replayed successfully.
The previously missing HID target is now included in the Mull run manifest and
portable static analysis. Expanded tests cover both halves of boot identities,
boundary values, exact expiry, final pages, metadata errors, Windows discovery,
shared handles, cancellation, I/O failures and reopening. Native Windows tests
replace device APIs with a closed fake boundary and do not enumerate real boards.

Generated evidence is in `build/verify/wsl/{fuzz-linux,mutation-linux,coverage-linux,
sanitizers-linux,valgrind-linux,static-analysis-linux}` and
`build/verify/{coverage-windows,analysis}`. Coverage measures only product lines
present in host binaries; it does not measure device-only firmware. No board was
flashed or station connection changed. Real Windows HID fan-out, UPS reporting,
sleep/resume and maintenance HID availability remain separate hardware
acceptance steps; the earlier CDC-era hardware results below do not verify HID.

Review follow-up: periodic Metadata originally republished legacy STATUS telemetry
after Live, temporarily losing generic-model runtime and firmware ages. The HID
session now filters those legacy live rows after the first Feature snapshot while
preserving metadata updates and initial verification. An integration regression
uses the production `serializeStatus` through `HidSession` and `UsbTransport` for
Old10, Legacy16 and R2500: all three failed before the fix and pass afterwards.
It checks runtime, known fields, independent ages/seen flags, metadata refresh and
station changes. The Windows coverage suite passed again, and independent Sol
review found no new regression in the fix. No device interaction was performed.

Station-name follow-up: Live formatted station addresses in uppercase, while
Metadata could contain lowercase hex digits. The case-sensitive comparison
incorrectly cleared the name and made Widget fall back to its saved USB serial
label. Address comparison is now case-insensitive. The production integration
regression uses mixed-case addresses for all three models, verifies name retention
across Live/Metadata updates and name clearing on a real station change. All three
cases failed before the fix; the HID session/native, USB transport, Widget and
desktop suites passed afterwards.

## BLE disconnect diagnostics — 2026-10-28

The firmware retains eight established-link disconnections in RAM across
reconnections. Host checks exercise both raw-event/callback orders, peer and
connection matching, duplicate events, local-close intent, missing reasons,
NimBLE HCI versus host error domains, ring eviction and bounded serialization.
The production serializer also passes through the actual Qt USB parser into
the existing diagnostic rows. USB descriptors, STATUS framing, update commands,
partitions and reconnect policy are unchanged.

- Linux GCC 13.3: 16/16 CTest checks passed; both firmware boards compiled and
  relinked with the pinned SDK.
- Windows MSVC: 20/20 native/build-contract checks and 16/16 standalone Qt checks
  passed; both firmware boards compiled/relinked; the CPack runtime ZIP passed.
- Maintenance tooling: 54/54 offline tests passed without USB access.
- Registered Waveshare hardware: the same diagnostic image was actually written
  twice, with four segment digests verified after each write. The first new boot
  exposed vendor HID maintenance and entered ROM for the second write. Both boots
  produced a real GATT connection and fresh station telemetry.
- ROM readback after both writes retained all 2880 previous history records
  byte-for-byte and added three valid records. The station-target blob and all
  other logical NVS values were preserved except the SDK's `phy:cal_data` cache;
  this is not a claim that the physical NVS bytes stayed identical. Pre-write
  application, NVS and history copies remain in external private recovery storage.
- A 180-second passive observation had fresh telemetry and no natural disconnect.
  Actual reason capture on a physical disconnect is therefore still unobserved;
  no forced station switch or disconnect was used to manufacture that evidence.
  The previous Widget was restored and current fresh history writes confirmed.

Coverage follow-up: the initial hosted Linux report for `e00b897` measured the
new logger at 50/62 lines (80.64%), with twelve diagnostic naming paths missed.
The native suite now runs 150 recording-to-DIAG scenarios: 25 raw stack reasons,
three application-close intents and both callback orders, retaining each event
across reconnection. These include unknown/zero reasons, host/HCI numeric
collisions and the NimBLE HCI range boundaries. Fresh local GCC coverage measures
the logger at 63/63 lines and the complete portable host scope at 1167/1167,
up from 1155/1167 with identical settings. MSVC/OpenCppCoverage measures the
logger at 68/68 lines; all five native Windows tests pass. Compiler-dependent
line totals differ from the hosted report. No coverage filters, thresholds,
product code or on-device firmware changed for this follow-up.

Mutation follow-up: hosted run `40593165686` for `e00b897` reported five new
survivors in the logger. The reason-domain/output scenarios above already kill
three. A new inconsistent-count test requires output to remain exactly the
eight retained records for count bytes 9 and 255, detecting the missing array
bound. The remaining zero-length-format mutation was equivalent for the fixed,
nonempty format; one unsigned length comparison now handles formatting failure
and truncation without that redundant branch. The targeted Mull run detects
all 32 remaining logger mutations. The complete seven-target run reports
744 killed, three timeouts, 56 previously reviewed survivors, zero uncovered,
and zero new/unreviewed results (747/803, 93.03%). `accepted.json` is unchanged.
ASan/UBSan runtime checks pass 6/6, Windows native checks 5/5 and the Qt desktop
parser suite passes. Both board images compile/relink on Linux, and measured
portable line coverage remains 1167/1167; MSVC logger coverage remains 68/68.
This follow-up did not open a device or replace the running diagnostic image.

## License export latency under Windows coverage — 2026-10-28

Run [40585431988](https://github.com/borro/allpowers-bridge/actions/runs/40585431988)
failed only in `coverage-windows`: the `licenses` CLI child exceeded 25 seconds,
then `cli-contract` exceeded 120 seconds. Ordinary Windows tests and all static
analyzers passed; the validated Cppcheck tool cache was saved successfully.

Local unmodified exports passed on a fast disk. A local-only link probe counted
210 `FlushFileBuffers` calls, one per `QSaveFile::commit()`. Adding 150 ms to each
call reproduced the same child timeout under OpenCppCoverage (25.50 s, failure).
This confirms sensitivity to synchronous storage latency; the failed hosted
process did not provide a stack trace proving exactly where it was waiting.

License export now writes and flushes a sibling temporary file to the OS, closes
its native handle and atomically replaces the destination. Reconstructible
license exports no longer force each file to durable storage. Existing settings
and history persistence are unaffected. Under the same slow-sync probe, license
CLI/export/dialog/failure checks passed in 2.30 s with zero disk-sync calls.
Timeouts remain unchanged. Regression checks compare every exported resource,
replace an existing file, exercise a Unicode directory, and verify that failed
replacement preserves the destination and removes the staged file.

Without the probe, the complete parallel Qt coverage suite passed 13/13 in
64.86 s; `commands(licenses)` took 0.782 s and the export/dialog check 0.649 s.
MSVC `/analyze` passed all six `monitor_lib` units. The real Monitor and Widget
executables each exported 210 files matching their resource inputs byte for byte.
The fix has not yet been exercised on a GitHub runner.

## Static analysis rollout — 2026-10-28

Local validation on Windows 11 / MSVC 19.51 and WSL Ubuntu, with the existing
static Qt SDK. These are local measurements. The subsequent hosted run above
passed workflow lint, clang-tidy (4.4 s), Cppcheck (6.2 s) and MSVC (26/26 units),
all without product findings; its coverage timeout is tracked separately above.

| Check | Result |
| --- | --- |
| clang-tidy 18.1.3 | 6/6 host translation units, no product findings; repeated runs about 2–3 s |
| Cppcheck 2.22.0 | 6/6 units, no product findings; repeated runs about 3–5 s |
| MSVC `/analyze` | 26/26 product units, no findings; separate SARIF per target/unit |
| actionlint 1.7.12 + ShellCheck 0.11.0 | All workflows passed; about 0.2 s excluding installation and controls |
| Analyzer controls | Passing C++, null dereference, invalid workflow dependency and unsafe Bash substitution; missing tools/reports, stale source hashes, truncated SARIF, rule changes and parallel report writes |
| Maintenance tooling | 54 tests passed, including CI policy and bounded failure summaries |
| Runtime/build contracts | Linux native 5/5; Windows root 25/25, including the nested 16-test desktop suite and identity rebuilds |
| Firmware and packaging | Both boards built/relinked offline; Windows CPack ZIP and both packed EXE smoke checks passed |
| Mutation regression | 771 mutations; 56 reviewed survivors, no unreviewed survivors/uncovered mutations or inactive acceptance entries |
| Dependency caches | Analyzer version changes left Qt/Arduino/WDK fingerprints unchanged |

One paired local Windows product rebuild with the same ready Qt SDK took 56.27 s
with analysis OFF and 125.54 s with it ON (about 69 s additional). This includes
compilation/linking and nested product builds, not a second Qt build. It is one
local sample, not a hosted-runner estimate. CI records the combined Windows build
duration; first-time Cppcheck installation is also outside the per-analyzer times.

The first pass prompted explicit Windows module/process-handle checks, guarded
service-handle use and default initialization of graph sample records. Windows
failure paths have regression tests with fake platform calls. Five Cppcheck
cross-caller bounds false positives have local, rule-specific explanations;
there is no broad static-analysis baseline. Existing mutation acceptance was
remapped only to identical code lines after comments moved their locations.
Neither the firmware builds nor tests accessed hardware.

## Client-restart operation collision follow-up: R3 — 2026-10-25

Baseline and fetched remote branch: `17794dc4eff416e162152fcb3020c93a55be2424`,
`codex/review-followup`. Earlier R1/dispatcher fixes remain in place. The missing
case was independent delivery in the two serial directions: a fresh client
reused request 1 while an old begin/complete from the same board boot and archive
generation was still queued. Old begin followed by new begin caused an error;
an old complete footer could instead falsely complete the old snapshot.

Before the production change, `restartedClientDoesNotAcceptBufferedPreviousOperation`
compiled and failed functionally in all six initial FIFO traces. They included
both the wrong-begin error and stale `complete`, not a compiler/API failure. The
other 14 archive tests still passed. The source records had valid magic/CRC and
the board session/generation deliberately stayed unchanged.

The fix adds `history_nonce_bits:128` to v3 capability negotiation and echoes a
per-operation `operation_nonce` in every archive frame. The desktop compares it
before interpreting metadata or errors. Windows CNG supplies 16 fresh bytes per
operation, including after an executable restart; errors fail before sending an
export. Numeric-only v3 compatibility uses a fresh random nonzero 32-bit request.
The exact probability assumptions, weaker fallback and collision behavior are
documented in [USB operation identity](usb-monitor.md#operation-identity-across-client-restarts).
No AHP1/AHP2 storage, partition, rollback or physical maintenance format changed.

| Regression / production path | Local observation |
| --- | --- |
| `restartedClientDoesNotAcceptBufferedPreviousOperation` | 13 deterministic queue traces: new real UsbTransport, 500 ms closed channel, fresh actual STATUS, old bytes admitted before dispatching the new command, numeric request 1 in both client instances; strong tokens A/B are deliberately injected, not lucky random IDs |
| Same test, changed snapshot and identical-archive controls | FIFO host→device and device→host queues advance independently; old begin/records/complete or abandoned prefix are delivered before the new operation. Exact new tick/SOC set and no completion before the new snapshot closes prevent a false pass on equal counts/data |
| Pre-update numeric-v3 and empty-archive rows | Actual numeric commands and extended commands use OutputController::command and the production exporter/serializer; no fabricated JSON, direct writer.start, reordered bytes or already-delivered frame replay in these traces |
| `rapidRestartsReleaseEveryReplacedSnapshot` | Multiple restarts/replacements retain at most one snapshot and release every replaced/final snapshot |
| `realOpenFailureFooterIsCorrelatedBeforeMetadata` | Real exporter open-error footers with zero session/generation: foreign strong/numeric errors do not abort the current operation; own errors remain errors |
| `strongNonceRequirementSurvivesStatusChanges` | Removed/unsupported capability in later STATUS cannot downgrade an active nonce operation |
| `matchingNonceCorruptionRemainsStrict` | Matching-operation wrong begin metadata, record CRC and footer count/digest/error retain strict failure results |
| `history-operation-process` | Separate QtCore+bcrypt-only executables invoke the same production CNG helper; 32-hex shape, distinct first values and fallback little-endian/nonzero contracts pass. This tests real process restarts without claiming mathematical uniqueness |
| Native `HistoryOperationTests` in `firmware-host` | Shared real CDC collector discards overflow/NUL through newline; malformed tokens cannot cancel an active snapshot; numeric response bytes remain unchanged; extended begin/record/error/footer echo and buffer bounds pass |

The updated archive suite passed 40/40 and monitor suite 61/61 locally. These are
host/fake-clock/channel results. The single-writer firmware cannot physically
emit an old operation after a replacement begin: bytes accepted before replacement
precede it in FIFO order and replacement closes the old snapshot. Retained
post-begin stale-frame parser tests therefore remain explicitly adversarial
replay tests, separate from the new physically ordered restart regressions.

Two process-probe outputs being different does not prove all future values
unique. With healthy uniform CNG, the per-stale-value bound is `1/2^128` in nonce
mode and `1/(2^32-1)` in numeric fallback. Exact full-identity collisions remain
indistinguishable; no absolute guarantee or authentication is claimed.

The working tree based on `17794dc`, built as `0.5.2-9-g17794dc-dirty`, passed:

| Environment / offline gate | Actual result |
| --- | --- |
| Windows 11, MSVC 19.51.36260, static Qt 6.12, /MT, WinRT | Products build; root CTest 20/20 in 337.61 s; nested app CTest 8/8 in 38.26 s, including 40 archive cases and 61 monitor cases |
| Windows identity graph | Root and standalone CLI, PE VERSIONINFO and isolated EXEs pass clean → source-only dirty → clean revert without manual configure; wrong expected identity rejected |
| Ubuntu WSL, GCC 13.3 | Full native CTest 14/14 in 6.78 s |
| Ubuntu WSL, fatal ASan/UBSan | Full CTest 15/15 in 7.30 s, including sanitizer-policy and firmware-host; ASAN/UBSAN/LSAN option variables unset |
| Standard-library maintenance | 11/11; no device discovery or USB backend dependencies |
| Both firmware targets, Windows and Linux | Actual compilation and offline relink passed; Linux strict image validation, artifact hashes and all 36 current firmware/core source hashes matched |
| Windows packaging | Driver/INF/catalog build checks; CPack runtime/source ZIP and SHA256; extracted source kit without .git rebuilt and passed native 16/16 and supported desktop 6/6, including archive-transport and history-operation-process |
| Publication checks | Staged index, worktree and reachable-history audits, gitleaks, actionlint and local documentation link targets passed |

The ordinary Windows CTest and extracted-source-kit check both run the new
regression. CI uses these same gates; portable firmware-host covers the command
collector and extended serializer in normal and fatal-sanitizer jobs.

Implementation and regression commit:
[`a6beb6bc580d40021e77d6227401a108c126c96a`](https://github.com/borro/allpowers-bridge/commit/a6beb6bc580d40021e77d6227401a108c126c96a).
[Hosted run 40227626329](https://github.com/borro/allpowers-bridge/actions/runs/40227626329)
completed successfully on 2026-10-25: audit, maintenance, normal/fatal-sanitizer
portable tests and both Linux/Windows products all passed. Release publication
was skipped on this working branch.

The Windows hosted log confirms root CTest 20/20 in 750.13 s, nested app CTest
8/8 in 36.61 s, archive-transport 40/40 in 0.84 s and the independent-process
CNG test in 0.07 s. The identity graph took 651.06 s of the root total. Packaging
also rebuilt the extracted source kit without .git: native 16/16 in 56.98 s and
supported desktop 6/6 in 32.05 s, including archive-transport and the process
test again. These are hosted/offline results for that exact implementation
commit, separate from the local observations above.

No image activation, live BLE/USB exchange, service/driver installation or kernel
runtime experiment was performed for this follow-up. Prior hardware evidence and
hosted runs below retain their historical scope.

## Serial output lifecycle follow-up: R1/R3 — 2026-10-25

Baseline: `9e043226d5c2f7694e20665e49c2211390506b6e` on
`codex/review-followup`. Its successful CI did not exercise a full legacy dump
against the released transport watchdog, or send an early retry through the
firmware command dispatcher. The earlier direct `ExportSession::start` retry
test bypassed the active-export guard in that dispatcher.

An offline MSVC probe of the exact baseline exporter, using 2880 mixed AHP1/AHP2
records, a fully accepting sink and the production 5 ms pump cadence, sent only
600 records by 6005 ms and finished at 28820 ms. The production dispatcher
extraction retaining the original behavior emitted no STATUS during the dump
and no begin for an early replacement request. The frozen `b989bd1` transport
then reproduced a first watchdog close at 6500 ms and zero imported records.
The current desktop's early-error/retry test sent request 2 through the real
dispatcher while request 1 was still active; no second snapshot opened and the
retry remained in `reading`. Both new integration regressions failed with that
baseline behavior. These are host/fake-channel observations, not a hardware
test. The previous CI and hardware journals below retain their original scope;
they do not establish these missing lifecycle properties.

The production fix uses `OutputController::command` in the actual `.ino`, a
single line-aware byte-stream owner and shared `StatusWire.h` serializers.
Implementation and regressions: [5ba366ae4771995d470381248fb9a763002509d8](https://github.com/borro/allpowers-bridge/commit/5ba366ae4771995d470381248fb9a763002509d8).
STATUS continues during legacy and v3 exports; a busy history-status lock omits
inventory/time-anchor claims instead of fabricating unavailable storage. New
read commands replace the active export and release its snapshot. Framing
barriers do not acknowledge records. Valid foreign v3 transactions are ignored;
the current transaction still requires its complete count/cursor/digest footer.

| Host/fake-channel regression | Observed result |
| --- | --- |
| `releasedTransportReceivesFullMixedArchiveWithWatchdog` | Exact frozen `b989bd1` transport/parser/watchdog imports all 2880 mixed records: 31.295 s, zero port closes, maximum accepted STATUS gap 1.025 s |
| Same test, short writes and a 2 s stall | 2880/2880 imported in 33.735 s, zero closes, maximum STATUS gap 2.680 s; complete JSON lines |
| `currentV3ReceivesFullMixedArchiveThroughProductionScheduler` | Complete original 2880-record frozen set despite live append/retention and history-status Busy; 31.300 s normally, 49.355 s with short writes/stall |
| `earlyDesktopErrorCanReplaceActiveFirmwareRequest` | Real current desktop rejects request 1 metadata, immediately sends request 2 through the production dispatcher while request 1 has a partial row; complete in 1.660 s, two snapshots opened sequentially |
| `repeatedReplacementIgnoresCapturedOldFramesBeforeAuthoritativeBegin`, `staleFramesAfterAuthoritativeBeginDoNotDamageCurrentImport`, `previousBootFramesWithRecycledRequestAreIgnoredAfterBegin` | Rapid replacements and attributable old request/session begin/record/done frames do not complete or damage the current operation; at most one snapshot active, all released |
| `stalledOutputReleasesSnapshotAndRetryWorks`, native `OutputTests::selfTest` in `firmware-host` | Blocked ordinary output/barrier pauses within its deadline, releases the archive and preserves framing; explicit retry recovers; STATUS/barrier never advances ACK |
| `reopenedTransportGetsStatusAndFreshOperation` | Same-object reopen and a new transport reusing request 1 obtain STATUS and import the newly changed archive, not the old snapshot |
| `frozenParserAndLifecycleMatchHistoricalSource` | Reverse only documented namespace/include/clock-access adaptations and reproduce all four original source SHA256 values |

The new Windows Qt integration suite passed 14 cases with no skips using fake
channels and clocks. These elapsed values are simulated device-loop time, not
wall-clock USB measurements. No new image was activated and no live BLE/USB,
service/driver installation or kernel-runtime test was performed.

The complete local working tree based on `9e04322`, identified as
`0.5.2-6-g9e04322-dirty`, also passed the following gates:

| Environment / standard gate | Result |
| --- | --- |
| Windows 11, MSVC 19.51.36260, static Qt 6.12, /MT, WinRT | Integrated products build and root CTest 20/20; standalone app CTest 7/7, including archive-transport, native UI checks and isolated EXEs |
| Ubuntu WSL, GCC 13.3 | Both actual firmware builds and relinks; full native CTest 14/14 |
| Ubuntu WSL, fatal ASan/UBSan | Full CTest 15/15, including the production output controller in firmware-host; no ASAN/UBSAN/LSAN suppression variables |
| Stdlib maintenance, Windows and Linux | 11/11; no device discovery or backend dependencies |
| Windows driver and packaging | Driver/INF/catalog checks and CPack runtime/source ZIP with SHA256; extracted source kit without .git rebuilt and passed native 16/16 and supported desktop 5/5, including archive-transport |
| Strict offline firmware package validation | Both Linux packages accepted; artifact hashes and all 35 source hashes matched the tested working tree; history reader [1,2], writer 2 and 32-byte records unchanged |

CI coverage uses the ordinary Windows app CTest and extracted-source-kit check
for `archive-transport`; portable `OutputTests::selfTest` runs in both normal
and fatal sanitizer `firmware-host` jobs. The earlier hosted runs below are
historical evidence for their named commits, not executions of these new tests.

### Hosted Qt hang and diagnostic bounds

[Run 40216333239](https://github.com/borro/allpowers-bridge/actions/runs/40216333239)
for `ba7cffd7321863b77dffb01ca2f4dc097c293b56` reached an
`archive-transport` timeout after 1500 seconds inside `windows-unit`; the other
six nested Qt/EXE tests passed. The run was then cancelled. It is not successful
CI evidence. Its text-file-only Qt logger did not reveal the stalled method.

The new test target had missed the existing explicit static-plugin policy and
automatically imported the Windows NLM, Schannel and ODBC plugins. It now uses
the same `NO_DEFAULT` allowlist as the other Qt targets. The generated link edge
was checked to contain only the four selected platform/image/SQLite plugin
initializers, and the archive suite passed locally again with all 14 cases.
The old log does not prove which plugin or method caused the timeout.

CI now streams verbose outer/nested CTest output. The archive suite additionally
flushes stderr markers before QCoreApplication and at every case boundary;
JUnit reports are retained on failure or cancellation. Its timeout is 60 seconds,
the other six app suites have 120-second limits, and the parent has a 900-second
limit. Fail-fast returns failure immediately instead of spending time on later
integration rebuilds. No dataset or assertion was removed or relaxed. The seven
app suites passed locally again in 34.86 seconds with these bounds.

## Follow-up review: R1–R8 — 2026-10-25

Baseline: `b989bd1bc970ce9e5af39d5838413a204b20f64d`, including fixes in
`82bde93be836607f5d7b9c2fdb68689d71d1e9ed` after the original review of
`79b017332a11f78be632e33885d91c2ea0d66f0a`. The follow-up uses working branch
`codex/review-followup`. All new checks are offline or hosted CI: no physical
flashing, live BLE/USB, service/driver installation or security-setting changes.
Historical hardware observations below do not validate these new images.

### R1–R8 implementation and regression matrix

| ID | Production change | Regression / observable result | Limit |
| --- | --- | --- | --- |
| R1 | `HistoryWire.h` legacy projection plus `OutputController.h`/`StatusWire.h` periodic real STATUS and separate versioned export | `usbLegacyProjectionAcceptedByFrozenOldParser`: AHP1-only, mixed and AHP2-only, unchanged flash; `releasedTransportReceivesFullMixedArchiveWithWatchdog`: actual released transport imports 2880 mixed records over >6 s with short writes/stall and no disconnect | Old wire format cannot carry known/model; unknown-output projections clear Fresh and old graphs may omit them |
| R2 | `HistoryCompatibility.h`, build/package metadata, `history_contract`/`rollback_check` before ROM access | `history-rollback`: original Ring demonstrates old erase; compatible rollback preserves all records through upgrade/write/upgrade. Stdlib maintenance tests bind app/hash/manifest/marker and reject unsafe combinations before device access | Supported rollback keeps an AHP1/AHP2 reader/writer; AHP1-only downgrade is refused |
| R3 | `HistoryExport.h` frozen snapshot/typed reads/ACK and `OutputController::command` latest-request replacement; one output owner, bounded ordinary writes/barriers; strict current-transaction footer and foreign-frame filtering | `earlyDesktopErrorCanReplaceActiveFirmwareRequest`, rapid replacement/reopen/stale-frame tests and native `OutputTests::selfTest`, plus retained export/parser fault tests: real dispatcher retry, partial STATUS/archive rows, Busy, timeout, count/cursor/digest, append/retention | Complete means all valid wire records received; unusable dates are counted separately. v2 completion stays partial; prolonged blocked writes require a new explicit STATUS/read after bounded pause |
| R4 | `UsbTransport::nextLegacyPage`, bounded 5888-position search, frozen inventory/final recheck | `usbLegacyPaginationRecoversRetainedRecords`, bounds/inventory tests: `{1,3…2882}`, `{1,3}`, wrap, three pages including RAM span beyond physical slots, deduplication, changed inventory | Legacy mutation/unconfirmed count/deadline yields partial; max 2880 positions/request, 2880 retained records, 120 s total |
| R5 | Sorted relative generated firmware inventory is a real command dependency; staging mirror retained | `firmware-graph`: ordinary build of both targets with all byproducts present; unchanged/add/rename/deletion-only while identity stays dirty; source kit without .git and no-op | Only supported inventory/staging directories participate |
| R6 | Isolated EXE tests read authoritative generated identity at execution | `windows-identity-graph`: actual root/standalone Monitor+Widget CLI and PE versions, clean → dirty → revert without configure; wrong expected identity fails; tag/INF and package guards retained | Windows MSVC/Qt integration test |
| R7 | `ALLPOWERS_SANITIZERS` adds fatal UBSan and ASan | `sanitizer-policy`: signed-overflow control diagnoses UB and exits nonzero with production flags; normal native suites pass; recoverable contrast exits zero | GCC/Clang instrumentation; no suppressions or forced LSan disable |
| R8 | Separate stdlib-only maintenance CI job gates product builds/publication on branch push, PR and tag | `python3 -I -S -B -m unittest discover -s tests/maintenance -v`: hash-consistent malformed images, all segment bounds, full partition schema/MD5, compatibility and pre-device refusal | Independent of Python-free CMake product build; no USB backend installed |

### Original F01–F16 traceability

| ID | Production change retained / completed | Confirming check |
| --- | --- | --- |
| F01 | Shared decoder/reducer sets and clears MainsSource truthfully | `ups-state`: fixture bytes → C ABI → mapper/cache; mains/battery/unknown/stale/reset/missing groups |
| F02 | Full partition schema/checksum and sector-safe write plan | `partitions` plus stdlib image/rollback tests; invalid packages rejected before ROM access |
| F03 | Real-record export and multi-page legacy import | R3/R4 tests recover interrupted-write gaps and compare the final record set |
| F04 | Explicit reconnect target admitted to a full BLE catalog | `firmware-host`, `StationPicker::selfTest` saturation cases |
| F05 | Full usable telemetry controls recovery rather than any valid packet | Real `BleTransport`/channel/fake-clock test: healthy → either group missing → freshness expiry → fail/retry/reconnect; no first snapshot and GATT deadline |
| F06 | One running history sample plus one coalesced latest sample | Real WidgetController/QThread/SQLite tests with held worker and 1000 submissions, station/session change, invalid DB and controlled shutdown |
| F07 | Firmware snapshots/atomic flags and synchronized history publication | Source synchronization audit; both board compilers and portable firmware tests; hardware task interleavings not exercised |
| F08 | Exact staging mirror plus membership dependency | `firmware-staging` and R5 real `firmware-graph` |
| F09 | Build-time identity includes tracked/untracked dirtiness and checks parent commit | `build-identity` and R6 graph: current header/CLI/PE/CTest expectation through source-only changes |
| F10 | Selected root tag/commit forwarded to desktop and driver | `build-identity`, release tag tests and driver INF checks with competing tags |
| F11 | Physical AHP2 carries CRC-protected known/model; AHP1 read conservatively | Actual decode → HistorySample → Ring → serializer → USB parser for Old10/Legacy16/R2500, unknown/OFF/ON; R1 legacy limits and R2 rollback policy |
| F12 | Direct verification acquires lease and rejects installed service before transport creation | Real CLI parser BUSY cases; fake service and held test lease produce zero constructed transports/discovery/connect |
| F13 | Invalid demo/self-test temporary directory fails before opening user data | Actual subprocess demo/self-test isolation failure test |
| F14 | Session activity counters survive stop/transport changes and reach the timed report | Real `--test-seconds` parser/finish with fake transport; stopped connection still reports Bluetooth activity |
| F15 | Shared current-power formatter checks fresh/known | `firmware-host`, `telemetryLabelsSelfTest` plus both display builds |
| F16 | Atomic QSaveFile export checks final flush and commit | Same existing good destination survives injected flush failure and actual Windows commit sharing-denial; probe confirms open/write succeeded |

The additional F05/F06/F12/F14/F16 tests strengthen evidence for retained fixes;
they are not claimed as newly reproduced baseline defects. The new production
seams inject clocks/channels/workers/transactions into the real paths. They do
not enable native I/O in automated tests. Console service-mode refusal (1063)
and embedded-driver extraction inspect offline behavior/files; they do not
install or start a Windows service or kernel driver.

### Follow-up evidence

Local source validation covered the working tree based on `b989bd1` through
the retry-framing follow-up based on `5884b23` (`0.5.2-4-g5884b23-dirty`).
The complete implementation, including retry framing, is confirmed by the
successful hosted run for `b944a304f1007f58a6588825b986230ac809b890` below.
This evidence update changes documentation only; the old baseline's hosted
result is listed separately.

| Environment / check | Result | Scope |
| --- | --- | --- |
| Windows 11, MSVC 19.51.36260, Qt 6.12 static, /MT, WinRT | Root CTest 20/20 passed again at clean `b944a304f1007f58a6588825b986230ac809b890` | Both firmware builds/relinks; real build graphs, core/ABI/UPS, portable firmware, rollback, Qt, isolated EXEs, driver INF/catalog/build checks |
| Windows extracted source kit, without .git/Python product build | Native 16/16 and supported desktop 4/4 passed; CPack runtime/source ZIP + SHA256 passed | Rebuilt again after retry framing; actual source archive includes invalid/empty inventory and exporter/parser restart tests |
| Ubuntu WSL, GCC 13.3 | Full native CTest 14/14 passed after retry framing | Both actual board compiles, USB/partition/maintenance checks and object-kit relink; strict offline image validation and all source/artifact hashes matched |
| Ubuntu WSL, fatal ASan/UBSan | Full CTest 15/15 passed after retry framing | No ASAN/UBSAN/LSAN suppression variables; recoverable control exits zero, production-policy UB control diagnoses and exits nonzero |
| Python standard library, Windows and Linux | 11/11 passed | No USB/serial/esptool packages imported; synthetic malformed images and supported/unsupported rollback before device boundary |
| Workflow / publication source audit | Actionlint, source inventory, local doc links and diff checks passed | No private hardware identities, images, reports or absolute user paths in public files |
| Hosted follow-up CI, `b944a304f1007f58a6588825b986230ac809b890` | [Run 40206524419 succeeded](https://github.com/borro/allpowers-bridge/actions/runs/40206524419), attempt 1, completed 2026-10-25 | All six checking jobs passed: audit, stdlib maintenance, portable normal/fatal sanitizer, Linux products and Windows products including CPack/source-kit rebuild. Release job skipped for this branch push; no release published |
| Historical baseline hosted CI, `b989bd1bc970ce9e5af39d5838413a204b20f64d` | [main run 40199484506 succeeded](https://github.com/borro/allpowers-bridge/actions/runs/40199484506) | Baseline only; not evidence for R1–R8 |

Kernel runtime, live station transitions and the next physical write of these
new images remain separate, unperformed stages. The archive gate requires a
compatible complete rollback package; it deliberately does not provide an
AHP1-only downgrade/migration path.

## Review-fix evidence — 2026-10-25

The review fixes were validated before committing, in a working tree based on
`79b0173`, identified as `0.5.1-3-g79b0173-dirty`. The offline results below
record that source validation; later tagged builds and deployment are separate checks.
Hardware and hosted CI rows describe earlier evidence, not a rerun of the changes.
Local build/test evidence remains in ignored storage and is not distributed in Git.

| Component | Revision / date | Environment and result | Evidence / remaining limit |
| --- | --- | --- | --- |
| Core, C ABI, UPS mapper, firmware RAM logic, build regressions | Review working tree / 2026-10-25 | Linux GCC 13.3: CTest 12/12; Windows MSVC 19.51: CTest 14/14 passed | Local `/tmp/allpowers-review-integrated-native` and `build/review-integrated-native`; real fixture bytes through C ABI to UPS cache, gaps/known metadata and staging/version/partition cases; no hardware |
| Memory/undefined-behavior checks | Same working tree / 2026-10-25 | Linux ASan + UBSan: models, ABI, UPS state and firmware host 4/4 passed | Local `/tmp/allpowers-review-sanitizers`; default sanitizer options; no hardware |
| Monitor and Widget | Same working tree / 2026-10-25 | Windows MSVC 19.51, static Qt 6.12, /MT, WinRT: Qt CTest 6/6 passed | Local `build/review-windows`; desktop 46 cases; native UI/DPI and isolated EXEs; no BLE/USB |
| Firmware and relink kits | Same working tree / 2026-10-25 | Both board targets compile, partition/USB contracts and object-kit relinking pass on Windows and Linux | Local `build/review-integrated-native` and `/tmp/allpowers-review-integrated-native`; both resulting Windows image packages pass offline maintenance validation; no activation or second-write test of these images |
| Maintenance image guards | Same working tree / 2026-10-25 | Offline Python tests 6/6 passed; existing firmware package accepted | `tests/maintenance/test_image_contract.py`; synthetic hash-consistent invalid images rejected before device access |
| Driver and release package | Same working tree / 2026-10-25 | Windows driver/INF/catalog and CPack runtime/source ZIP passed; extracted source kit rebuilt/tested without .git | Local `build/review-integrated-windows`; extracted core CTest 14/14 and desktop suites 4/4; kernel runtime remains unverified |
| Hosted product checks | `da1415b`, before review fixes / 2026-10-25 | Previously recorded hosted MSVC 19.51, Ubuntu, CTest and CPack success | Toolchain-upgrade journal below; these working-tree changes have not run on hosted CI |
| Waveshare + R2500 V2 | Firmware before review fixes; exact hardware-test revision not recorded / 2026-10-25 | Previously recorded BLE Central/GATT, fresh telemetry and physical HID UPS success | Hardware journal below; no claim of transitions, Pocket hardware or native Windows driver readiness |

Regression tests cover data validity, archive recovery, bounded work, failure
paths and build contracts. Firmware synchronization and direct-verification
ownership were also reviewed in code. The packet decoder/reducer, full-snapshot recovery deadline and
bounded history queue are shared logic. Archive AHP2 adds CRC-covered known/model
metadata without moving partitions or changing slot sizes; old AHP1 remains
readable with conservative output validity. New cursor export is additive;
legacy HISTORY-READ retains its original meaning. Firmware STATUS exposes the
product identity independently of the unchanged USB protocol version.

Driver VM lifecycle/IOCTL, LocalSystem BLE, sleep/resume and real Windows power
actions remain pending. Firmware compilation and offline contracts do not prove
an actual next write. No device was opened or flashed while applying these fixes.

The sections below are a dated journal; superseded observations are historical.

Configure/build with CMake Presets and run ctest --preset windows or native.
C++ tests exercise the actual shared C ABI, model decoding, recorded packets,
freshness, malformed data, timer wrap and bounds. QtTest covers session generations,
controls, bounded compatible history, immediate-close settings persistence,
source transitions, graph interactions and rendering.
Dropdown regression tests cover row geometry, keyboard selection/cancel and list
stability during discovery updates. Live-log tests cover tail following, paused
scrolling/selection and preservation of visible entries as the 2000-line buffer
rotates. These UI tests run offline, including at 150% display scale.
The native Windows popup regression waits beyond the animation interval and
checks the actual two-option history selector at 150%, including reopening and
the last selected item. Component geometry was also checked at 125% and 200%.
This catches Qt's delayed scroll effect restoring a popup height that omits our
layout margins; the offscreen backend alone cannot reproduce that effect.

Firmware targets check USB descriptors, partition offsets, ABI/updater/startup
contracts and source/artifact hashes. Publication audits check private identities,
absolute user paths, unexpected files, staged/working contents and reachable Git
history. Gitleaks checks credentials in history and changes. Regression tests use
temporary repositories to verify rejection of ignored-but-force-staged outputs,
unreviewed files, staged keys and secrets deleted in a later commit. CI builds
Windows and Ubuntu, fetches tags and packages Windows. CI never opens USB or BLE.

CTest and the release target run the Windows external project's tests. Single-EXE tests
inspect PE imports, reject Qt/shared CRT DLLs and run only the EXE in an isolated
folder with a system-only PATH. Embedded LGPL notices and SQLite/UI startup are
also checked. CPack release builds additionally extract their source archive and
rebuild/test the portable core without .git or Python, checking its saved version.

## Tag-driven release publication — 2026-10-25

Windows and Ubuntu checks cover exact lightweight/annotated tags, multiple tags
on one commit, the triggering Git object, invalid versions, dirty/staged/untracked
sources and attempts to publish a source archive as a Git checkout. Windows tests
compile the actual VERSIONINFO template, then reject wrong/missing EXE versions,
stale source/firmware versions and tampered package files. SemVer build metadata
is preserved inside EXEs and encoded safely in uploaded filenames.

The publisher is exercised with a mock CLI only: successful draft publication,
draft resume, interrupted/partial uploads, wrong server hashes, a moved remote
tag, a forbidden lookup, foreign/old drafts and matching/mismatching published
releases. Failure cases never publish or replace a published release.
Local Windows CTest, Linux portable checks, Actionlint and the source-kit rebuild
pass. A live GitHub Release from a new tag has not been created by these tests.

## Toolchain upgrade — 2026-10-25

Qt is pinned to 6.12.0, MSVC CI to toolset 14.51, CMake to 4.4.4 and Ninja to
1.13.2. Product targets use C++23; MSVC uses its dedicated `/std:c++23preview`
mode rather than draft-standard `/std:c++latest`. C ABI v1 is unchanged.

The Windows publication run failed with Qt 6.8.3 and the hosted runner's newer
compiler: Qt's C++17 WinRT probe selected the removed experimental coroutine
header and silently disabled Qt Core's WinRT feature. Bluetooth then failed on
the missing private factory-cache header. The new build explicitly requires
Qt Core C++/WinRT and the Bluetooth WinRT backend and configures Qt with C++23.

- Ubuntu WSL / GCC 13.3: core, both firmware profiles and all six CTest checks pass.
- Windows / locally installed MSVC 19.44: both firmware profiles and all eight
  root CTest checks pass, including the six nested Qt/UI/isolated-EXE suites.
- A clean Qt 6.12.0 static bootstrap passed the required C++/WinRT and Bluetooth
  WinRT probes. CPack and the source-kit rebuild/test without Git metadata pass.
  The hosted MSVC 19.51 build, CTest, CPack/source-kit rebuild and publication
  audits also passed on GitHub Actions (commit `da1415b`).
- USB descriptor, partition and maintenance contracts pass without changing fixtures.

These results do not replace the driver VM/runtime checks below.

## Waveshare hardware check — 2026-10-25

The user authorized flashing Waveshare 1.47 only. Its registered identity,
existing external rollback image and prior physical ROM-entry verification were
checked before writing. An attempted full flash read through the RAM stub failed;
it is not a new full backup. ROM reads of the initial region and NVS succeeded.
The existing verified external factory/rollback copies remain the recovery copies.

Two actual writes of the C++23 firmware were completed using `--rom-only`, with
all four written segments verified. The second write was entered through the
new firmware's HID maintenance command. NVS and history partitions were not
erased; the saved target loaded and the historical record count continued rising.
Real BLE Central/GATT notifications, fresh decoded telemetry, dynamic/static USB
HID UPS reports and Windows power status agreed on full charge and mains power.
Display/graph/history self-tests passed, with no HID-send or history errors.
The user confirmed live screen updates, green RGB and BOOT page switching.

The Qt 6.12 widget was restarted in its saved USB mode and passed a real native
desktop check: board archive points were imported into the combined graph,
history opened without error and the computer's BLE transport stayed unused.
The downloaded CI artifact and its runtime ZIP were checksum-verified. Both
MSVC 19.51-built EXEs passed a further real USB telemetry/archive check; the
updated widget was left running.
Pocket was compiled but not flashed. Mains/battery transitions, physical ROM
entry and factory rollback were not exercised again in this session.

## Local checks — 2026-10-24

| Check | Result |
| --- | --- |
| New CMake native core / C ABI / fixtures on Windows 11, MSVC 19.44 | Passed |
| New CMake native core / C ABI / fixtures on Ubuntu WSL, GCC 13.3 | Passed |
| Waveshare/Pocket firmware compilation and USB/partition checks through CMake on Windows | Passed |
| Static Qt UI/history/graph tests, isolated EXE, CPack/source-kit rebuild | Passed |
| Clean Qt 6.8.3 static MSVC/WinRT bootstrap, then monitor/widget tests | Passed |
| Header-only incremental rebuild and unchanged no-op build, MSVC/Ninja and GCC/Ninja | Passed |
| Separate source/binary directories, Windows `BUILD_TESTING=OFF`, source-kit packaging outside the checkout | Passed |
| Deleted firmware byproduct restored by the next Linux build | Passed |
| New CMake Linux firmware orchestration, both boards | Passed; official SHA256-verified SDK archives were downloaded through Windows because WSL could not reach the ESP32 index |
| Reachable Git history and current public sources, Gitleaks 8.30.1 | No leaks detected |
| GitHub workflow, Actionlint 1.7.12 | Passed; remote execution was pending at this stage (subsequent hosted evidence above) |

## USB monitor — 2026-10-24

USB tests cover both profiles with fake channels/sanitized records: fragmentation,
malformed/oversize lines, known-field/source mapping, stale counters, CRC rejection,
unknown dates, archive deduplication and separate station/archive retention.
UI tests cover live recording, archive selection, USB/Bluetooth choice and driver
management being located only in Diagnostics.

An earlier manual Waveshare USB-only test verified fresh telemetry and archive
import, with invalid/undated records skipped and no USB/CRC errors. Pocket's
hardware path remains unverified beyond protocol tests. Publication preparation
uses only offline tests and compilation, without contacting either board.

## Experimental Windows UPS work — offline boundary

The new UPS mapper and the exact kernel state validator/cache are tested on
synthetic snapshots for 100/50/5/0%, missing required fields, unknown runtime,
15-second expiry, replay rejection and connection-generation/tag changes.
QtTest exercises the service host with an offline BLE transport, real named pipes
and SQLite: multiple viewers, data recording after closing a window, invalid IPC,
and legacy/service history merging. No CTest test connects a station.

The x64 KMDF driver compiles and its INF/catalog pass WDK tools; PE imports and
embedded package hashes are checked. This is build validation, **not kernel runtime
validation**. VM provisioning was deferred by the user. No ALLPOWERS service/driver
has been installed on the host; Secure Boot, BCD and host certificates are unchanged.
SCM lifecycle, installation/update/rollback/removal, Battery Class IOCTL behavior,
Driver Verifier, Windows shutdown/hibernate policy and real BLE from LocalSystem
before login are **unverified** until guest tests. Hyper-V raw Bluetooth passthrough
is not assumed. See [the lab procedure](windows-ups.md).

Both firmware targets now pass the CMake build/contract path on Linux. This does
not verify WSL's failed network/index-update path: the pinned SDK was installed
from verified cached downloads. At this earlier stage Windows and Ubuntu CI
jobs had not run remotely; subsequent hosted results are recorded above.

An earlier authorized manual WinRT test verified a real Central/GATT connection,
subscription and fresh R2500 V2 telemetry. That result is separate from BLE
observation, hardware USB UPS reporting and the unverified kernel-driver path.

An offscreen software-rendering benchmark used 6,480 history samples in a
1,120 × 820 window: full plot redraws were about 20–30 ms; cached redraws about
0.03–0.1 ms on the development machine. These are local measurements, not an FPS
guarantee. SQLite, CSV, logs and settings writes run outside the UI thread.

Original research/Git history, factory material and verified application rollback
images remain privately preserved. Existing user history/settings were retained.
The Pocket has no complete factory backup; partial reads are not called backups.
