# Build and release checklist

## Identify the target

Record the product, board, serial, firmware family and version. For a PS-1S record both controllers. If family is absent, check the original build record and display input. Stop if the board or product is uncertain. A USB port identifies a transport, not the customer model.

| Target | Application limit | Public manifest | Approval |
|---|---:|---|---|
| meter8 | 3342336 | latest.json | auto branch, auto.json, 8 |
| sign | 2097152 | sign-latest.json | auto branch, auto.json, s |
| integrated-meter | 3342336 | ps1s/latest.json | auto branch, ps1s/auto.json, 8 |
| integrated-display | 2097152 | ps1s/sign-latest.json | auto branch, ps1s/auto.json, s |
| recovery4 | 1966080 | manifest-4mb.json, USB recovery only | none |

A download, an approval and a verified installation are three separate events. A Wi-Fi or USB update uses the application image. Full recovery uses the complete manifest for the correct board and partition layout. Never write an application file at offset zero.

## Build

1. Start at the current main commit. Update the relevant draft versions in models.json and the matching conditional definitions. Add only the current change to the top of NOTES.txt or SIGN_NOTES.txt for standard releases. The integrated pair has separate release notes in its manifest files.
2. Use ESP32 core 3.3.13 with the same Adafruit libraries as CI. Run bash tests/audit.sh and python3 tools/check_models.py. Run the Mac harness with (cd ps1s && bash test.sh). It mocks flash and approval results.
3. Compile standard targets with the commands in .github/workflows/test-build.yml. With CLI pointing to arduino-cli, run bash ps1s/build.sh. Generated files stay in build/integrated. Do not hand-edit generated sketches.
4. Run python3 tools/check_models.py with the four application paths in order meter8, sign, integrated-meter, integrated-display. Run tests/build_check.py on the standard images and validate the recovery checksums. Test the actual embedded web pages from both new meter binaries.
5. Keep each release in a folder named for its channel, component, version and source commit. Record SHA-256 for every file. Never use a preview, demo, test build or old ZIP as a production source because the version looks right.

## Release and verify

1. Complete bench tests in AUDIT.md. Back up the configuration and logs before service. Use the updated Workshop for both channels. Older Workshop versions can replace the entire approval tree.
2. The release workflow builds the standard pair and the PS-1S pair. For a dedicated release, bump the integrated version(s) in models.json and the matching conditional definitions, and add a line to ps1s/notes.json. The release build publishes the new PS-1S files from its own build (tools/ps1s_publish.py writes the files, both JSON manifests, the service page and SHA256SUMS). Do not stage binaries by hand. Already released PS-1S versions stay in web/ps1s byte for byte. Do not put them in the root catalogue. For a dedicated-only update, preserve the previous standard build byte for byte. If a rebuild differs, stop and use a separate reviewed deployment with the original artifact or a newly tested, versioned standard pair.
3. The workflow checks all four feeds. It fails on a downgrade, changed bytes under a current version, or unreadable previous metadata. Archive history and signed files still need independent verification.
4. Publish downloads only after review. Fetch the live files, compare every hash to the approved build record and use the verified files in Workshop. Use separate approval actions for standard and PS-1S. Validate the auto branch using node tests/signed-images.cjs COMMIT and, once provisioned, node tests/signed-images.cjs COMMIT ps1s.
5. Test a supervised unit first. Confirm both reported versions after restarting, retained serial and calibration, stable readings, and reconnect. If a board fails, stop rollout and identify which component completed. Never assume both updated. Retain the last known good service package. Older signed versions may be refused by the installed firmware.

## Legacy integrated installations

Existing shared firmware reads the standard feed. Adding ps1s/ to the site cannot switch those devices to the dedicated channel. Plan a supervised migration of both controllers, using matching approved application files and the original installation record. Confirm internal communication and the USB service handshake before closing the unit. Do not offer dedicated firmware to all standard devices to migrate one unit.
