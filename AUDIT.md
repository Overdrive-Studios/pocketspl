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
