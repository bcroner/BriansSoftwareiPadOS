#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace brians::ipados {

enum class Orientation {
    Landscape,
    Portrait
};

enum class InputSource {
    TouchFinger,
    ActiveStylus,
    TrackpadPointer,
    HardwareKeyboard
};

struct DisplayMetrics {
    uint32_t width_px = 2752;
    uint32_t height_px = 2064;
    float scale_factor = 2.0f;
    uint32_t refresh_hz = 120;
    Orientation orientation = Orientation::Landscape;
};

struct GestureEvent {
    InputSource source = InputSource::TouchFinger;
    uint8_t finger_count = 1;
    float x = 0.0f;
    float y = 0.0f;
    float dx = 0.0f;
    float dy = 0.0f;
    float pressure = 1.0f;
    float tilt_altitude = 1.57f;
    float tilt_azimuth = 0.0f;
};

} // namespace brians::ipados
