#pragma once

#include <windows.h>
#include <cstdint>
#include <vector>

namespace padsdinput {

struct Sample {
    uint16_t buttons = 0;
    uint16_t pressed = 0;
};

size_t Start(HWND window);
std::vector<Sample> Poll();
void Stop();

} // namespace padsdinput
