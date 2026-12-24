#pragma once
// Boot hardware self-check: probes each module (connected/disconnected) and
// draws a progress screen with a % bar. Call after display + storage init,
// while LVGL is paused (TFT-direct).
void willyRunSelfCheck();
