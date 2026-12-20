# Production hardening audit

Live baseline: v2.1.1. Development branch only; do not publish until validation.

| Finding | Evidence / commit | Verification |
|---|---|---|
| Alert allocation and AP shutdown | 35bedb8 | Build 19 passed |
| Audio read failure handling | c3c29d2 | Build 19 passed; unplug/stall test pending |
| Partial OTA and archive collisions | b94cd3e | Build 19 passed; interrupted upload and collision tests pending |
| Filesystem mount protection | 83a090d | Build 19 passed; corrupt FS and erased NVS tests pending |
| Log listing and JSON escaping | 21c5975 | Build 19 passed; malformed filename tests pending |
| Cross-site request guard | f3ed7c8 | Build 19 passed; browser/API tests pending; not authentication |
| OTA partition capacity | 8aeecd5 | Build 19 passed; oversized and wrong-board upload tests pending |
| Atomic gig naming, truncated archive rejection, logo preservation, OTA result reset | b585e58 | Compile and fault injection pending |
| Empty logo upload and aborted OTA state | cec5d7b | Compile and HTTP negative tests pending |

## Baseline build 19
8MB: flash 1896231/3342336, static RAM 162208/327680 bytes. 4MB: flash 1898673/1966080, static RAM 162296/327680. Sign: flash 1289597/2097152, static RAM 88888/327680. No warning/error lines in retrieved compiler logs.

## Release blockers
- Runtime tests on physical 8MB and 4MB hardware; sign regression.
- Manual OTA authenticity and API authorization review.
- Power interruption and full/corrupt filesystem tests; archive failure recovery.
- Heap minimum and fragmentation under WiFi, plugins, logging and web traffic.
- Flash optimization: embedded pages/fonts; RAM optimization: duplicate buffers and task stacks. No savings measured yet.
- Automated regression suite and remaining repository review.

Compilation is not runtime validation. No independent team or hardware fault injection has been performed.

## 2026-12-17 | Local review of test/production-hardening

**Release on hold.** Base 536f75314a1edf459f9c42ed2c14600f3b5282fc. Reviewed the 12 development commits after 287ff83, including the boot archive retry and erased-storage checks in 20b8f31 and marker and request changes in 536f753. The table above is historical. This pass covers both sketches, the embedded pages, installer, notes and build workflows to varying depth. Independent line-by-line verification and integrated runtime coverage remain incomplete. No version bump, deployment, physical flash or calibration change.

| Severity | Finding and change | Commit | Evidence and remaining exposure |
|---|---|---|---|
| High | Sign could finalize a short upload. Require decimal size and exact completion on both products. Bound binary tag scanning and shrink download buffers to 1 KiB. | bbe60fc | Both bundled clients send size. Unsized third-party requests now fail. Parser, chunk and binary checks passed. Actual boot selection after interruption remains untested. |
| High | Failed storage writes or renames could be followed by a destructive session reset. Gate reset and scheduled standby on success, propagate failure to the phone and keep boot archives pending. Skip auto-install after failed log save. | aabd001, 1a98430 | Stubbed save/rename failures preserve session. Storage failure can keep a meter awake. Test prolonged failure and recovery before release. |
| High | Mixed protected and public settings could partially apply before denial. Check permission first. Guard Wi-Fi scans and bound join fields. Escape apostrophes and add a per-boot setup form token on sign. | aabd001 | Host escaping test passed. Optional PIN, HTTP transport and open setup AP still require a trusted network. |
| High | Unbounded decoded HTTP bodies and mixer loops could exhaust heap or starve other work. Bound live and manifest data at 4095 bytes, limit receive work, reject malformed OSC levels and invalid MTX/Q-SYS numeric conversions. | aabd001, 1a98430, bf3fb72 | OSC truncation, type, range and nonfinite checks passed. Fixed Arduino declaration order in build iteration. Desk interoperability pending. |
| Medium | Scheduled markers could have stale times or torn text. Copy under audio lock, set seconds, reject misaligned I2S reads. Synchronize alert completion with atomic busy flag. | aabd001, 77b4484 | Marker time, capacity and DSP checks passed. No on-device scheduling or heap trace. |
| Medium | AP start failure left setup inaccessible or caused repeated immediate retries. Retry at five-second intervals and release sign scan results. | aabd001 | Compiled. RF loss and recovery testing pending. |
| Medium | Ambiguous log IDs could select another session. Bound names, preserve complete UTF-8 boundary characters, enforce canonical uint32 IDs. | 77b4484 | Invalid, overflow and boundary IDs checked. Corrupt archive length tests passed. |
| Medium | Release compilation pipelines masked failures and remote archive metadata supplied unchecked paths. Propagate failures and validate canonical paths before file operations. | bee6623, 0242e69 | Both YAML files parsed, shell syntax and jq fixtures passed. Release workflow never ran. |
| Low | Browser script indentation consumed flash. Move leading whitespace outside string literals, preserving multiline templates. | c83c9c4 | Script parse and mobile smoke checks passed. |

### Measured builds

Arduino CLI 1.6.0 on macOS ARM64, ESP32 3.3.13, SSD1351 1.3.4, Protomatter 1.7.1. Used test-build.yml board, partition and maximum size settings. All three final compiler logs contained zero warning and error lines with workflow defaults. No additional warning flags. Differences below use recorded Build 19 figures, so toolchain differences may contribute. Negative deltas mean fewer bytes.

| Target | Sketch flash | Change | Static RAM | Change | OTA binary bytes | OTA slot free |
|---|---:|---:|---:|---:|---:|---:|
| Feather 8 MB | 1,896,827 | +596 | 161,184 | −1,024 | 1,897,072 | 1,445,264 |
| Feather 4 MB | 1,899,305 | +632 | 161,272 | −1,024 | 1,899,552 | 66,528 |
| Stage sign | 1,290,293 | +696 | 85,840 | −3,048 | 1,290,448 | 806,704 |

Static RAM excludes task stacks, dynamic allocations and peak TLS use. No measured CPU, fragmentation or free-heap improvement is claimed. The 4 MB target is the limiting image.

### Reproduction and results

- Run `python3 tests/regression.py` with Python 3, Node and C++17 with AddressSanitizer and UndefinedBehaviorSanitizer. Passed. Exercises extracted firmware helpers and stubs, including every truncated length of a one-record, one-marker archive, trailing data, excessive count, marker termination, tag boundaries, OSC, failed session transitions and sign HTML. At 48 kHz a 1 kHz sine after one second of settling measured −0.000002 dB A, −0.000009 dB C and +0.000008 dB mic EQ, each tested separately. This checks digital normalization only.
- After compiling, run `python3 tests/build_check.py out8/PocketSPL.ino.bin out4/PocketSPL.ino.bin outS/PocketSPL-Sign.ino.bin` with jq. Passed image magic, capacity, presence and exclusion of target tags and archive path fixtures. Both Python checks are wired into test builds.
- Run `node tests/mobile.cjs out8/PocketSPL.ino.bin` with Chrome and playwright-core 1.66.0. Meter, stage, venue and help loaded offline at 320, 390 and 768 CSS pixels with no uncaught page exceptions or horizontal overflow. Requests were isolated from external networks. See the extended mock checks below. Live responses, iOS Safari, Web Serial, downloads and touch workflows remain unverified.

### Open release gates

1. **High, signing and authorization.** Manual OTA still checks identifiers, sizes and access controls without verifying publisher signatures. Automatic OTA retains signed metadata and digest checks. A mandatory signed manual format needs compatible artifacts and a migration decision for existing unsigned files. Historical images and altered signatures now have independent host checks. Validate device-side verification, wrong hardware and replay behavior. Decide which public controls and reads must remain available while locked. Browser headers do not authenticate a LAN client.
2. **High, recovery.** Test real LittleFS write, close, rename and mount errors and cuts between data and name operations. Separate name and data files are not a single transaction. Check retention, erased NVS, boot retries, full storage, logo replacement and manual reboot paths with expendable fixtures. Do not use customer logs for destructive testing.
3. **High, system behavior.** Validate calibrated acoustic sweeps, overload, microphone stall/recovery, duration and dose against a reference. Exercise simultaneous Wi-Fi reconnect, AP fallback, web clients, TLS, logging, alert and sign updates on all boards. Record minimum internal heap, largest block, task stack high-water marks and missed audio deadlines.
4. **High, integrations.** Verify gain restoration and reconnection with Yamaha MTX, X32/X-Air, SQ, Qu, dLive and Q-SYS. Exercise pending configuration changes, plugin licensing, alert delivery and scheduled wake/standby. Host parser coverage does not establish end-to-end desk or licensing behavior.

### Follow-up verification, 2026-12-17

Medium severity, fixed in 6ec1b6e. Scheduled standby announced success before the archive completed and retried forced filesystem writes every second on persistent failure. It now reports failure, stays awake and waits 30 seconds between forced attempts. Normal periodic logging is unchanged. The host regression simulates a failed rename and successful retry across millis rollover and checks that no forced retry occurs at 29,999 ms.

The remote branch still pointed to 536f753 at recheck. Recompiled all three targets locally with the existing build cache and rebuilt both meters again after the fix. The table above reflects the final builds. Rechecked both meter binaries at all three mobile widths, image identities, archive guard, host sanitizers, workflow syntax and bundle integrity. Release gates above remain open.

### Subsystem verification, 2026-12-17

**Decision: keep on the test branch.** Clean builds of all three targets passed. Both meters were rebuilt again after the OSC bounds change. The measured builds table above now reflects firmware through 1e562a8. The added safeguards cost flash on all three targets relative to Build 19. The static RAM savings remain. Compiler diagnostics use the workflow defaults. No physical devices, signing credentials or customer data were used.

| Area | Result | What the evidence covers |
|---|---|---|
| Snapshot integrity, high, d598f11 | Reproduced and fixed | The ESP32 filesystem wrapper discards the close result. Injected truncation and a same-size byte change at close previously allowed the new snapshot to replace the last good copy. The save path now reopens the temporary file and compares every byte before rename. A 256-byte local buffer and an extra read per save add stack and I/O cost. Measure both on target. |
| Overnight logging, high, d598f11 | Reproduced and fixed | The wired unscheduled path reset its minute guard on failure and retried on each loop. One hundred calls during the same failed minute now produce one forced save. The next minute retries successfully in the fixture. Scheduled standby retains its separate 30-second retry. |
| Log recovery and audio | Passed in host model | Simulated open, short write, save rename, archive rename and boot retry failures. Verified the previous record, collision avoidance and retry. One minute of constant energy and a flat minute test time, dose and fault exclusion. Fed 90,000 one-second records through rolling windows and checked the 24-hour ring boundary. No real flash, power cut, I2S or acoustic sweep. |
| MIDI, high, 71a098f | Reproduced and fixed | A clock byte interrupted controller parsing. Ignore real-time bytes, keep unrelated channels out of the selected controller state, clear running status across SysEx and reconnect. Test the configured SQ, Qu and dLive channels on desks before use. |
| OSC, high, 1e562a8 | Hardened and tested | The serializer relied on UI length validation that persisted settings do not guarantee. Verify destination capacity before copying and reject invalid addresses. Tested 80 address lengths against 65 capacities and checked untouched buffers on rejection. Round trips passed for 1,024 X32 codes and 127 nonzero Qu and dLive codes each. |
| Radio and settings, 734b128 | Passed in host model | AP failure and timed retry, both join-timeout paths, station loss and recovery, AP linger, PIN throttling across timer rollover and alert topic syntax. Radio calls and timestamps simulated. Seven plugin identifiers and decoder bounds checked separately. |
| OTA, 734b128 | Partial | Both upload handlers ran simulated success, denial, absent size, short, excessive, wrong image, cancellation, write error and retry sequences. The updater was stubbed. Node crypto independently verified the 2.0.1 meters and 2.0.0 sign at auto commit 942333d against public keys in the sketches. Changed signatures, digests and meter board labels were rejected. These checks do not sign the new builds, exercise target TLS or enforce manual publisher authentication. |
| Sign and browser, 734b128 | Passed in host model | Sign threshold, hold across rollover, fault, standby and null input. Both meter binaries passed 24 total Chrome page and width checks including help. Stage and venue fetched simulated live readings, displayed 101 in red, transitioned to fault and standby, then recovered to 87. Full phone settings and installer flows still need device testing. |

Run `python3 tests/scenarios.py` in addition to the earlier commands. The scenario suite compiles extracted sketch functions with simulated dependencies and sanitizers. It is included in the test workflow. Run `node tests/signed-images.cjs` in a full clone with the historical auto commit available. This independent test stays outside shallow CI checkouts. Both workflow files passed YAML and shell syntax checks. No hosted deployment ran.

The next decision should follow bench testing on sacrificial devices. Prioritize interrupted saves including the separate name file, then update rollback and authentication, calibrated audio under sustained network load, and gain restoration after real desk disconnects. The release gates above remain open.

## Candidate preparation — 17 December 2026

Local source archive base 7a8a3f9. Meter version changed to 2.1.2 (unreleased bench candidate), notes updated; sign unchanged. No W1 instrumentation or static Wi-Fi buffer selection found in meter source; existing join heap logging retained. Added explicit <cstdint> to scenarios.cpp generated by tests/scenarios.py after GCC 14 failed on missing fixed-width integer declarations. Both Python suites passed after correction and version change on Linux, including sanitizer-backed scenarios. Fresh ESP32 compilation blocked: Arduino CLI and core absent, download host DNS unavailable. No binary or release approval. No push, merge, flash or deployment. Prior physical and security gates remain open.

## Authorized public builds, 18 December 2026

The owner authorized main and Pages publication before physical testing. Earlier entries describe prior states. No device was flashed. The automatic channel requires separate Workshop signing and approval. Publishing latest.json and sign-latest.json makes the applications available through the Software page.

**Source.** Compared ZIP SHA-256 c836495aa480bc60249a4256e98cdd0b0eb01738bbb2feb2e1a832443881cffb against 7a8a3f9. Imported four differences in 1e6abd8 (version, notes, audit entry, Linux include), excluding generated evidence. The ZIP sign was 2.1.3 with E listed but only four active addresses. Implemented the requested panel changes and final release notes in 11de13d. No calibration, license, audio processing, NVS migration, radio configuration or partition changes in that commit.

|Local clean build, Arduino ESP32 3.3.13|Sketch bytes before → after|Static RAM bytes before → after|App file bytes|Slot spare bytes|
|---|---:|---:|---:|---:|
|8 MB Feather|1896827 → 1894999|161184 → 160160|1895248|1447088|
|4 MB Feather|1899305 → 1897425|161272 → 160248|1897680|68400|
|MatrixPortal S3|1290293 → 1292421|85840 → 86080|1292576|804576|

The input ZIP baseline matched 7a8a3f9. Both rounds used clean builds and reported zero warnings or errors under workflow flags. Static reports exclude heap. No measured runtime CPU, fragmentation or stack claim.

- High, automatic OTA. A dynamically allocated reason string could lose a rejection under memory pressure. Check digest operations, count, hash and both tags before finalization with a literal pointer. Reuse 1024 bytes of the disposable log snapshot during synchronous installation on the loop task. Do not move the installer to a separate task without isolating that buffer. Manual OTA still lacks publisher signature enforcement.
- High, data retention. Require exact nonzero delete IDs, propagate removal failures to UI, retain the name if data removal fails and stop space reclamation on deletion failure or invalid capacity. Avoid scans when space suffices. Reject wrapped archive minute counts. Separate name file operations remain non-atomic.
- Medium, memory. Remove embedded page indentation and reserve the frequent live JSON response once. Dynamic radio buffers remain selected by core default. No W1 commands. Earlier home Wi-Fi passed on the diagnostic build. Phone hotspot retry remains a limitation.
- High, sign scan. A–E on 45/36/48/35/21. Default 32 address states produce 64 logical rows. A clipped view writes directly to rows 0–31 and reverses 2048 indices for flip. Lower bank remains zero. Driver allocation or begin failure disables drawing without blocking USB recovery. Legacy 1/16 signs require USB command `scan 16` after upgrade. `scan 32` restores default. Do not broadly assign to older units without checking the panel. Driver source implies 8192 bytes RGB565 plus 24576 bytes double-buffered DMA at 6 planes, up 16384 combined before overhead. Confirm on hardware using startup heap report.
- Tests passed locally. Both sanitizer suites, embedded JavaScript syntax, retention failures, six OTA rejection paths, activation failure/success, mocked display failure and every visible pixel in both rotations and scan modes, historical signed images and tamper controls, binary identity/size and archive guard, three esptool 5.3.1 checksums and validation hashes, YAML and shell syntax, Chrome at 320/390/768 on four views per meter (24 cases). Historical signature tests do not sign the release. Hardware gates above remain outstanding, particularly scan wiring, refresh, calibration, retained data, real desks and power interruption.

## Sign 2.1.5 — 18 December 2026

Medium, visible flicker across lit pixels on the revised panel at multiple brightness levels, including Workshop test. Owner confirmed full-screen operation on 2.1.4. Changed only the revised panel from six to four colour planes, retaining double buffering, GPIO 21, the 64×32 view, rotation and six planes in legacy mode. Tradeoff is coarser colour steps. Protomatter's S3 minimum period of 344 ticks at 40 MHz yields nominal ceilings of 58 and 242 scans/s at 32 addresses (63 versus 15 weighted periods). USB status reports an approximate count of complete scans over at least two seconds. Actual refresh and visible improvement need hardware confirmation.

Clean sign build 1,292,697 sketch bytes and 86,088 static RAM bytes, no compiler warnings. Compared with local 2.1.4, +276 flash and +8 static RAM. Calculated scan allocation reduced by 8,192 bytes in 1/32 mode. Regression and sanitizer scenarios including every pixel, initialization failure, four distinct brightness steps for primary and grey channels and counter rollover passed. Historical signature tests, image identity, archive path guard and esptool validation passed. Check all four brightness settings, solid fills and labelled strips, live digits and alerts, flip, power stability and USB status after warmup.

## Personal 4 MB pause — 18 December 2026

Owner requested 8 MB focus. Removed 4 MB from normal release/test builds, latest.json and all Workshop catalogue rows. Preserved 2.1.2 stock USB repair with checksums and a manual non-publishing test build. See recovery/README.md for resumption. No meter or sign firmware source changes. Owner confirmed revised-panel flicker resolved with sign 2.1.5.

Automatic metadata 1fe4c8b keeps the prior 8 MB and sign signatures and drops the four 4 MB fields. Verified both retained signatures and negative controls. Workshop 3399cde removes the paired download dependency and retains board records and USB repair. Offline mocked approval passed with old and new catalogues and rejected a mismatched board. Host suites, historical signatures, archive migration including a simulated next release, frozen hashes, image and YAML/shell checks passed.
