#pragma once
#include <TFT_eSPI.h>

enum KbResult { KB_NONE, KB_SEND, KB_CANCEL };

void kbOpen(TFT_eSPI &tft);
KbResult kbPress(TFT_eSPI &tft, int x, int y);   // finger down on (x,y)
void kbHold(TFT_eSPI &tft, int x, int y, uint32_t heldMs);
void kbRelease(TFT_eSPI &tft);
const String &kbText();
