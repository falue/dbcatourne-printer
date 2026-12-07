#pragma once

// Installs firmware.bin from the repo on GitHub and restarts, if it changed there since the last check.
// A build flashed over USB stays until the next change on GitHub.
void checkForUpdate();
