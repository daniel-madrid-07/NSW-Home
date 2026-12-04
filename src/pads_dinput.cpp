#define DIRECTINPUT_VERSION 0x0800
#include "pads_dinput.h"
#include <dinput.h>
#include <algorithm>
#include <vector>

namespace padsdinput {

namespace {

struct Device {
    GUID instance = {};
    IDirectInputDevice8W* input = nullptr;
    WORD previous = 0;
};

IDirectInput8W* directInput = nullptr;
HWND targetWindow = nullptr;
std::vector<Device> devices;
ULONGLONG lastScan = 0;

bool HasInstance(const GUID& guid) {
    return std::any_of(devices.begin(), devices.end(), [&](const Device& device) {
        return IsEqualGUID(device.instance, guid) != FALSE;
    });
}

BOOL CALLBACK AddDevice(const DIDEVICEINSTANCEW* instance, VOID* context) {
    auto* seen = static_cast<std::vector<GUID>*>(context);
    seen->push_back(instance->guidInstance);
    if (HasInstance(instance->guidInstance)) return DIENUM_CONTINUE;

    Device device;
    device.instance = instance->guidInstance;
    if (FAILED(directInput->CreateDevice(instance->guidInstance, &device.input, nullptr))) return DIENUM_CONTINUE;
    if (FAILED(device.input->SetDataFormat(&c_dfDIJoystick2)) ||
        FAILED(device.input->SetCooperativeLevel(targetWindow, DISCL_BACKGROUND | DISCL_NONEXCLUSIVE))) {
        device.input->Release();
        return DIENUM_CONTINUE;
    }
    device.input->Acquire();
    devices.push_back(device);
    return DIENUM_CONTINUE;
}

void Refresh() {
    if (!directInput) return;
    std::vector<GUID> seen;
    directInput->EnumDevices(DI8DEVCLASS_GAMECTRL, AddDevice, &seen, DIEDFL_ATTACHEDONLY);
    for (auto it = devices.begin(); it != devices.end();) {
        const bool present = std::any_of(seen.begin(), seen.end(), [&](const GUID& guid) {
            return IsEqualGUID(it->instance, guid) != FALSE;
        });
        if (present) {
            ++it;
        } else {
            it->input->Unacquire();
            it->input->Release();
            it = devices.erase(it);
        }
    }
}

WORD Buttons(const DIJOYSTATE2& state) {
    // XUSB controllers appear in DirectInput with the conventional button
    // order: A, B, X, Y, shoulders, Back, Start, stick clicks.
    static const WORD masks[] = {0x1000, 0x2000, 0x4000, 0x8000, 0x0100,
                                 0x0200, 0x0020, 0x0010, 0x0040, 0x0080};
    WORD buttons = 0;
    for (size_t i = 0; i < _countof(masks); ++i)
        if (state.rgbButtons[i] & 0x80) buttons |= masks[i];

    const DWORD pov = state.rgdwPOV[0];
    if (pov != 0xFFFFFFFF) {
        if (pov >= 31500 || pov <= 4500) buttons |= 0x0001;
        if (pov >= 4500 && pov <= 13500) buttons |= 0x0008;
        if (pov >= 13500 && pov <= 22500) buttons |= 0x0002;
        if (pov >= 22500 && pov <= 31500) buttons |= 0x0004;
    }
    return buttons;
}

} // namespace

size_t Start(HWND window) {
    targetWindow = window;
    if (FAILED(DirectInput8Create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8W,
                                  reinterpret_cast<void**>(&directInput), nullptr))) {
        directInput = nullptr;
        return 0;
    }
    Refresh();
    lastScan = GetTickCount64();
    return devices.size();
}

std::vector<Sample> Poll() {
    if (!directInput) return {};
    const ULONGLONG now = GetTickCount64();
    if (now - lastScan >= 2000) {
        Refresh();
        lastScan = now;
    }

    std::vector<Sample> samples;
    samples.reserve(devices.size());
    for (Device& device : devices) {
        HRESULT result = device.input->Poll();
        if (result == DIERR_INPUTLOST || result == DIERR_NOTACQUIRED) {
            result = device.input->Acquire();
            if (SUCCEEDED(result)) result = device.input->Poll();
        }

        DIJOYSTATE2 state = {};
        if (SUCCEEDED(result)) result = device.input->GetDeviceState(sizeof state, &state);
        if (FAILED(result)) {
            device.previous = 0;
            continue;
        }

        const WORD buttons = Buttons(state);
        samples.push_back({buttons, static_cast<WORD>(buttons & ~device.previous)});
        device.previous = buttons;
    }
    return samples;
}

void Stop() {
    for (Device& device : devices) {
        device.input->Unacquire();
        device.input->Release();
    }
    devices.clear();
    if (directInput) directInput->Release();
    directInput = nullptr;
    targetWindow = nullptr;
}

} // namespace padsdinput
