# Personal 4 MB meter

This board is paused at 2.1.2. The USB repair manifest points at its pinned application, bootloader, partitions and selector. Do not erase the device during recovery. This is the existing stock repair flow. Back up first. Never load an 8 MB image on this board.

For private builds use Actions → Test build (no release) → Run workflow → personal_4mb. Standard releases build the 8 MB Feather and MatrixPortal S3 only. The shared sketch retains ADA5477, BOARD_FLASH and dynamic Wi-Fi support.

To resume delivery, use the release configuration at 6f94f50 as a reference. Reintroduce the separate min_spiffs build and capacity check, latest.json url_4mb/size_4mb and corresponding Workshop catalogue url4/size4. Treat archive rows made during the pause as 8 MB only. Only expose 4 MB for versions with a matching built and validated application. Update the frozen repair manifest only after bench validation. Restore optional signing for matching images in PocketSPL--Workshop using 1fbdf26 as reference. Check signed updates against the right version, size, board and digest. Issue a fresh approval when ready. Never copy old signatures to newer builds.

The automatic branch changed only auto.json in 1fe4c8b. Its parent 942333d retains the original signed set. Do not reset that branch over newer approvals.
