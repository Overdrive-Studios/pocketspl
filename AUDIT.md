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
| Feather 8 MB | 1,896,079 | −152 | 161,184 | −1,024 | 1,896,336 | 1,446,000 |
| Feather 4 MB | 1,898,553 | −120 | 161,272 | −1,024 | 1,898,800 | 67,280 |
| Stage sign | 1,290,293 | +696 | 85,840 | −3,048 | 1,290,448 | 806,704 |

Static RAM excludes task stacks, dynamic allocations and peak TLS use. No measured CPU, fragmentation or free-heap improvement is claimed. The 4 MB target is the limiting image.

### Reproduction and results

- Run `python3 tests/regression.py` with Python 3, Node and C++17 with AddressSanitizer and UndefinedBehaviorSanitizer. Passed. Exercises extracted firmware helpers and stubs, including every truncated length of a one-record, one-marker archive, trailing data, excessive count, marker termination, tag boundaries, OSC, failed session transitions and sign HTML. At 48 kHz a 1 kHz sine after one second of settling measured −0.000002 dB A, −0.000009 dB C and +0.000008 dB mic EQ, each tested separately. This checks digital normalization only.
- After compiling, run `python3 tests/build_check.py out8/PocketSPL.ino.bin out4/PocketSPL.ino.bin outS/PocketSPL-Sign.ino.bin` with jq. Passed image magic, capacity, presence and exclusion of target tags and archive path fixtures. Both Python checks are wired into test builds.
- Run `node tests/mobile.cjs out8/PocketSPL.ino.bin` with Chrome and playwright-core 1.66.0. Meter, stage, venue and help loaded offline at 320, 390 and 768 CSS pixels with no uncaught page exceptions or horizontal overflow. All external requests were blocked. Live responses, iOS Safari, Web Serial, downloads and touch workflows remain unverified.

### Open release gates

1. **High, signing and authorization.** Manual OTA still checks identifiers, sizes and access controls without verifying publisher signatures. Automatic OTA retains signed metadata and digest checks. A mandatory signed manual format needs compatible artifacts and a migration decision for existing unsigned files. Validate with known-good signed fixtures, rejected signatures, wrong hardware and replay cases. Decide which public controls and reads must remain available while locked. Browser headers do not authenticate a LAN client.
2. **High, recovery.** Test real LittleFS write, close, rename and mount errors and cuts between data and name operations. Separate name and data files are not a single transaction. Check retention, erased NVS, boot retries, full storage, logo replacement and manual reboot paths with expendable fixtures. Do not use customer logs for destructive testing.
3. **High, system behavior.** Validate calibrated acoustic sweeps, overload, microphone stall/recovery, duration and dose against a reference. Exercise simultaneous Wi-Fi reconnect, AP fallback, web clients, TLS, logging, alert and sign updates on all boards. Record minimum internal heap, largest block, task stack high-water marks and missed audio deadlines.
4. **High, integrations.** Verify gain restoration and reconnection with Yamaha MTX, X32/X-Air, SQ, Qu, dLive and Q-SYS. Exercise pending configuration changes, plugin licensing, alert delivery and scheduled wake/standby. Host parser coverage does not establish end-to-end desk or licensing behavior.

### Follow-up verification, 2026-12-17

Medium severity, fixed in 6ec1b6e. Scheduled standby announced success before the archive completed and retried forced filesystem writes every second on persistent failure. It now reports failure, stays awake and waits 30 seconds between forced attempts. Normal periodic logging is unchanged. The host regression simulates a failed rename and successful retry across millis rollover and checks that no forced retry occurs at 29,999 ms.

The remote branch still pointed to 536f753 at recheck. Recompiled all three targets locally with the existing build cache and rebuilt both meters again after the fix. The table above reflects the final builds. Rechecked both meter binaries at all three mobile widths, image identities, archive guard, host sanitizers, workflow syntax and bundle integrity. Release gates above remain open.
