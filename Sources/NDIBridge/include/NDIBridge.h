// What Amvon uses of the NDI library, written for this project. The library itself is not part of Amvon:
// it is found on the Mac and opened while the app runs. NDI® is a registered trademark of Vizrt NDI AB, https://ndi.video
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct { const char *name; const char *groups; bool clocksVideo; bool clocksAudio; } NDISenderSettings;
typedef struct { const char *name; const char *address; } NDISource;
typedef struct {
    int32_t width, height, format, rateN, rateD;
    float aspect;
    int32_t scan;        // 1: whole frames
    int64_t timecode;
    uint8_t *data;
    int32_t stride;
    const char *metadata;
    int64_t timestamp;
} NDIVideoFrame;
typedef struct {
    int32_t sampleRate, channels, samples;
    int64_t timecode;
    int32_t format;
    uint8_t *data;       // one channel after the other
    int32_t stride;
    const char *metadata;
    int64_t timestamp;
} NDIAudioFrame;
typedef struct { bool showsLocal; const char *groups; const char *addresses; } NDIFinderSettings;
typedef struct { NDISource source; int32_t color, bandwidth; bool allowsFields; const char *name; } NDIReceiverSettings;

#define NDI_CODE(a, b, c, d) ((int32_t)((uint32_t)(a) | (uint32_t)(b) << 8 | (uint32_t)(c) << 16 | (uint32_t)(d) << 24))
static const int32_t NDIFormatUYVY = NDI_CODE('U', 'Y', 'V', 'Y'), NDIFormatUYVA = NDI_CODE('U', 'Y', 'V', 'A'), NDIFormatBGRA = NDI_CODE('B', 'G', 'R', 'A'), NDIFormatFloat = NDI_CODE('F', 'L', 'T', 'p');
static const int64_t NDITimecodeAutomatic = INT64_MAX;

typedef bool (*NDIInitialize)(void);
typedef const char *(*NDIVersion)(void);
typedef void *(*NDISendCreate)(const NDISenderSettings *);
typedef void (*NDISendDestroy)(void *);
typedef void (*NDISendVideo)(void *, const NDIVideoFrame *);
typedef void (*NDISendAudio)(void *, const NDIAudioFrame *);
typedef int (*NDISendConnections)(void *, uint32_t timeoutMilliseconds);
typedef const NDISource *(*NDISendSource)(void *);
// Only the tests receive.
typedef void *(*NDIFindCreate)(const NDIFinderSettings *);
typedef void (*NDIFindDestroy)(void *);
typedef const NDISource *(*NDIFindSources)(void *, uint32_t *count);
typedef void *(*NDIReceiveCreate)(const NDIReceiverSettings *);
typedef void (*NDIReceiveDestroy)(void *);
typedef int32_t (*NDIReceiveCapture)(void *, NDIVideoFrame *, NDIAudioFrame *, void *, uint32_t timeoutMilliseconds);
typedef void (*NDIReceiveFreeVideo)(void *, const NDIVideoFrame *);
typedef void (*NDIReceiveFreeAudio)(void *, const NDIAudioFrame *);
