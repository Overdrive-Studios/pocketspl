# PocketSPL release review

**Hold deployment until bench verification.** This review covers the public firmware and web project at 942ce17 and private Workshop at 15788c1. The fixes are local. The published software and installed units have not changed.

## Which file belongs to which product?

| Product | Last observed distribution | Local candidate | Decision |
|---|---|---|---|
| PS-1 battery and PS-1W install | Signed meter 2.1.8 | 2.1.10 | Same 8 MB file, separate product settings |
| PS-SIGN standalone | Signed display 2.1.13 | 2.1.15 | Network pairing |
| PS-1S integrated LED meter | 2.1.9 meter and 2.1.14 display available for download only | 2.2.0 on both boards | One product, two distinct files, dedicated approval required |
| Personal 4 MB Feather | USB recovery 2.1.2 | None for release | Preserve the exact recovery file |

A version number alone cannot identify a file. Check the board, role, family and digest against the approved record. Use the model map in models.json. The PS-1S feed had no signed approval at review time. A unit still on shared firmware needs supervised migration. Selecting a model does not perform that migration.

## Findings and changes

1. **Approval could erase a second channel.** Workshop replaced the whole approval tree on each update. It now preserves the existing tree and rejects conflicting writes. Replace older publishing clients before enabling the second channel. An older client can still undo this protection.
2. **Similar boards could receive the wrong file.** The updated installer and application routes check identity, including the integrated marker. The firmware distinguishes the actual build family from the configured model. Older devices may omit identity fields. Verify those units against their service record before flashing. Blank boards still depend on operator identification.
3. **Builds could drift apart.** The integrated generator depended on text substitutions. Explicit build flags now select dedicated code, including USB forwarding. Shared firmware retains legacy integrated Wi-Fi support. Release checks compare the previous version and digest to block accidental downgrades and replacement under the same version.
4. **Old copies are ambiguous.** The sampled inventory found 87 entries representing 57 unique application images. Sixteen family/version groups had different bytes, including five meter images labelled 2.1.8. Differences can result from rebuilding. Preserve originals and keep unverified copies out of production. The historical OneDrive 1.1.0 sketch and previous PS-1S staging scripts are archival.
5. **The 4 MB target has little room.** The experimental application left 19,552 bytes in its slot. Keep this board on its frozen USB path.
6. **Instructions crossed generations.** The revised help and four handouts separate the integrated setup from standalone pairing. Use the printed steps until revised web help goes live. The V2E assembly sheet incorrectly specified a V2C front. The V2C, V2D and V2E rear 3MF files match byte for byte.

## Evidence and limits

Local compilation covered standard and integrated meter and display builds plus the 4 MB experiment. Checks covered 1,824 routing cases, all 20 wrong target combinations, 22 historical releases, both current standard signatures and the recovery checksum. Host simulations covered audio processing, logging, plugin behaviour, pairing and removal, wired service interruption, and update guards. Browser tests exercised mobile layouts, setup, Wi-Fi and updates. Private Workshop simulations covered approvals, preserved files and conflicts.

These are focused software checks. They do not certify measured SPL accuracy, physical fit, power integrity, venue mixer behaviour, real USB or Wi-Fi recovery, Mac signing, dependency security or hosted CI. The file inventory covers identified project locations and archives. It is not an exhaustive device or cloud backup.

## Before release

- [ ] Build and test the replacement Workshop app on a clean Mac. Review signing and packaging. Retire older publishing clients. Run hosted checks in isolation from production.
- [ ] Record model, serial, calibration and firmware before each trial. Check battery sleep and wake on PS-1 and unattended reboot on PS-1W.
- [ ] Pair two standalone signs to separate meters on one network. Exercise removal, network dropout and restart. Check for crossed readings.
- [ ] Test one legacy PS-1S migration and one fresh unit. Confirm readings continue without Wi-Fi. Exercise both update paths and recovery from interrupted transfers on a service unit. Verify both versions, retained settings and display stability.
- [ ] Check the mic seat, solder clearance and retention on a physical print. Verify the power arrangement separately. Compare readings against a calibrated reference and validate MTX behaviour with applause and sustained music.
- [ ] Recheck signed manifests, download hashes and QR destinations after staging. Confirm both approval channels survive independent updates before any wider rollout.

See docs/RELEASE.md for the operating procedure. The earlier report is preserved in docs/legacy-audit-2.1.1.md.

## PS-1S Feather 2.2.1 with display 2.2.0

Medium service limitation: an assembled unit previously required direct Feather access for factory calibration. Added signed measurement and explicit factory save through the display bridge, with expiry, offset checks and preferences readback. The existing 94 dB measurement routine is unchanged. Standard application downloads remain pinned to their existing hashes.

Local checks passed: model validation, audit.sh, PS-1S service harness, catalogue digests and all 11 Workshop suites including simulated USB disconnect. Integrated Feather compile used 1,949,759 bytes flash and 162,152 bytes static RAM. Display compile used 1,331,469 and 92,416 respectively. No compile warnings. Display release remains unchanged. Physical USB, reference level, reboot persistence and display tracking remain to be verified.
