#pragma once
#include <cstdint>
#include <limits>

// What Amvon uses of the NDI library, written for this project. The library itself is not part of Amvon:
// it is found on the computer and opened while the program runs. NDI® is a registered trademark of Vizrt NDI AB, https://ndi.video
namespace amvon::ndi {

struct SenderSettings { const char *name; const char *groups; bool clocksVideo; bool clocksAudio; };
struct Source { const char *name; const char *address; };
struct VideoFrame {
    int32_t width, height, format, rateN, rateD;
    float aspect;
    int32_t scan;        // 1: whole frames
    int64_t timecode;
    uint8_t *data;
    int32_t stride;
    const char *metadata;
    int64_t timestamp;
};
struct AudioFrame {
    int32_t sampleRate, channels, samples;
    int64_t timecode;
    int32_t format;
    uint8_t *data;       // one channel after the other
    int32_t stride;
    const char *metadata;
    int64_t timestamp;
};
struct Tally { bool onProgram; bool onPreview; };
struct FinderSettings { bool showsLocal; const char *groups; const char *addresses; };
struct ReceiverSettings { Source source; int32_t color, bandwidth; bool allowsFields; const char *name; };

constexpr int32_t code(char a, char b, char c, char d) { return int32_t(uint32_t(uint8_t(a)) | uint32_t(uint8_t(b)) << 8 | uint32_t(uint8_t(c)) << 16 | uint32_t(uint8_t(d)) << 24); }
constexpr int32_t formatUYVY = code('U', 'Y', 'V', 'Y'), formatUYVA = code('U', 'Y', 'V', 'A'), formatBGRA = code('B', 'G', 'R', 'A'), formatFloat = code('F', 'L', 'T', 'p');
constexpr int64_t automaticTimecode = std::numeric_limits<int64_t>::max();

using Initialize = bool (*)();
using Version = const char *(*)();
using SendCreate = void *(*)(const SenderSettings *);
using SendDestroy = void (*)(void *);
using SendVideo = void (*)(void *, const VideoFrame *);
using SendAudio = void (*)(void *, const AudioFrame *);
using SendConnections = int (*)(void *, uint32_t timeoutMilliseconds);
using SendTally = bool (*)(void *, Tally *, uint32_t timeoutMilliseconds);
using SendSource = const Source *(*)(void *);
// Only the tests receive.
using FindCreate = void *(*)(const FinderSettings *);
using FindDestroy = void (*)(void *);
using FindSources = const Source *(*)(void *, uint32_t *count);
using ReceiveCreate = void *(*)(const ReceiverSettings *);
using ReceiveDestroy = void (*)(void *);
using ReceiveCapture = int32_t (*)(void *, VideoFrame *, AudioFrame *, void *, uint32_t timeoutMilliseconds);
using ReceiveFreeVideo = void (*)(void *, const VideoFrame *);
using ReceiveTally = bool (*)(void *, const Tally *);
using ReceiveFreeAudio = void (*)(void *, const AudioFrame *);

} // namespace amvon::ndi
