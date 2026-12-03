/**********************************************************************************************
*
*   raudio_playstation2 - miniaudio custom backend for PlayStation 2 (audsrv)
*
*   The mixing done by miniaudio/raudio runs on the miniaudio audio thread, which
*   pushes 16 bit stereo PCM to the SPU2 through the audsrv IOP module.
*   audsrv_wait_audio() blocks until there is room in the audsrv ring buffer,
*   which paces the audio thread and lets the main thread run meanwhile.
*
*   NOTE: included by raudio.c after miniaudio.h when PLATFORM_PLAYSTATION2 is defined
*
*   DEPENDENCIES:
*       - ps2_drivers (ps2sdk-ports): loads libsd.irx and audsrv.irx
*       - libaudsrv
*
**********************************************************************************************/

#include <kernel.h>
#include <audsrv.h>

#include <ps2_audio_driver.h>     // ps2_drivers (ps2sdk-ports): libsd.irx + audsrv.irx

#define PS2_AUDIO_SAMPLE_RATE   48000   // SPU2 native rate, no resampling inside audsrv
#define PS2_AUDIO_CHANNELS      2
#define PS2_AUDIO_PERIOD_FRAMES 512     // ~10.7 ms per period
#define PS2_AUDIO_PERIODS       3

static int ps2MainThreadPriority = -1;   // priority of the thread that created the context
static int ps2AudioThreadId = -1;

// EE cycles spent by the audio thread mixing (miniaudio + raudio), between two
// audsrv writes. Not part of the raylib API: read by the PS2 benchmark
unsigned long long ps2AudioThreadBusyCycles = 0;
static unsigned int ps2AudioLastWriteEnd = 0;
static int ps2AudioBusyValid = 0;

static inline unsigned int ma_ps2_cycles(void)
{
    unsigned int count;
    __asm__ volatile("mfc0 %0, $9" : "=r"(count));    // COP0 Count: one tick per EE cycle
    return count;
}

static void ma_ps2_fill_device_info(ma_device_info *pInfo)
{
    MA_ZERO_OBJECT(pInfo);
    ma_strncpy_s(pInfo->name, sizeof(pInfo->name), "PlayStation 2 SPU2 (audsrv)", (size_t)-1);
    pInfo->isDefault = MA_TRUE;
    pInfo->nativeDataFormatCount = 1;
    pInfo->nativeDataFormats[0].format = ma_format_s16;
    pInfo->nativeDataFormats[0].channels = PS2_AUDIO_CHANNELS;
    pInfo->nativeDataFormats[0].sampleRate = PS2_AUDIO_SAMPLE_RATE;
}

static ma_result ma_context_enumerate_devices__ps2(ma_context *pContext, ma_enum_devices_callback_proc callback, void *pUserData)
{
    ma_device_info info;
    ma_ps2_fill_device_info(&info);
    callback(pContext, ma_device_type_playback, &info, pUserData);
    return MA_SUCCESS;
}

static ma_result ma_context_get_device_info__ps2(ma_context *pContext, ma_device_type deviceType, const ma_device_id *pDeviceID, ma_device_info *pDeviceInfo)
{
    (void)pContext;
    (void)pDeviceID;

    if (deviceType != ma_device_type_playback) return MA_NO_DEVICE;

    ma_ps2_fill_device_info(pDeviceInfo);
    return MA_SUCCESS;
}

static ma_result ma_device_init__ps2(ma_device *pDevice, const ma_device_config *pConfig, ma_device_descriptor *pDescriptorPlayback, ma_device_descriptor *pDescriptorCapture)
{
    (void)pDevice;
    (void)pDescriptorCapture;

    if (pConfig->deviceType != ma_device_type_playback) return MA_DEVICE_TYPE_NOT_SUPPORTED;

    struct audsrv_fmt_t format = { 0 };
    format.freq = PS2_AUDIO_SAMPLE_RATE;
    format.bits = 16;
    format.channels = PS2_AUDIO_CHANNELS;

    if (audsrv_set_format(&format) != AUDSRV_ERR_NOERROR)
    {
        ma_log_postf(ma_device_get_log(pDevice), MA_LOG_LEVEL_ERROR, "PS2: audsrv_set_format failed: %s", audsrv_get_error_string());
        return MA_FORMAT_NOT_SUPPORTED;
    }

    audsrv_set_volume(MAX_VOLUME);

    // miniaudio converts from the format requested by raylib (f32) to this one
    pDescriptorPlayback->format = ma_format_s16;
    pDescriptorPlayback->channels = PS2_AUDIO_CHANNELS;
    pDescriptorPlayback->sampleRate = PS2_AUDIO_SAMPLE_RATE;
    ma_channel_map_init_standard(ma_standard_channel_map_default, pDescriptorPlayback->channelMap, MA_MAX_CHANNELS, PS2_AUDIO_CHANNELS);
    pDescriptorPlayback->periodSizeInFrames = PS2_AUDIO_PERIOD_FRAMES;
    pDescriptorPlayback->periodCount = PS2_AUDIO_PERIODS;

    return MA_SUCCESS;
}

static ma_result ma_device_uninit__ps2(ma_device *pDevice)
{
    (void)pDevice;
    audsrv_stop_audio();
    return MA_SUCCESS;
}

static ma_result ma_device_start__ps2(ma_device *pDevice)
{
    (void)pDevice;
    return MA_SUCCESS;
}

static ma_result ma_device_stop__ps2(ma_device *pDevice)
{
    (void)pDevice;
    ps2AudioBusyValid = 0;
    audsrv_stop_audio();
    return MA_SUCCESS;
}

// Called from the miniaudio audio thread with interleaved s16 frames
static ma_result ma_device_write__ps2(ma_device *pDevice, const void *pFrames, ma_uint32 frameCount, ma_uint32 *pFramesWritten)
{
    (void)pDevice;

    // EE threads are not time sliced: a thread only runs when every thread with a higher
    // priority is blocked. The audio thread must have a higher priority than the main
    // thread, otherwise it starves while the game loop runs. It spends most of the time
    // blocked in audsrv_wait_audio(), so the main thread is not affected
    int threadId = GetThreadId();
    if ((threadId != ps2AudioThreadId) && (ps2MainThreadPriority > 0))
    {
        ChangeThreadPriority(threadId, ps2MainThreadPriority - 1);
        ps2AudioThreadId = threadId;
    }

    // Time since the previous write returned: what the audio thread spent mixing
    if (ps2AudioBusyValid) ps2AudioThreadBusyCycles += ma_ps2_cycles() - ps2AudioLastWriteEnd;

    int bytes = (int)(frameCount*PS2_AUDIO_CHANNELS*sizeof(ma_int16));

    // Blocks until audsrv has room for the whole chunk
    audsrv_wait_audio(bytes);
    int played = audsrv_play_audio((const char *)pFrames, bytes);

    ps2AudioLastWriteEnd = ma_ps2_cycles();
    ps2AudioBusyValid = 1;

    if (played < 0) return MA_ERROR;
    if (pFramesWritten != NULL) *pFramesWritten = (ma_uint32)played/(PS2_AUDIO_CHANNELS*sizeof(ma_int16));

    return MA_SUCCESS;
}

static ma_result ma_context_uninit__ps2(ma_context *pContext)
{
    (void)pContext;
    deinit_audio_driver();
    return MA_SUCCESS;
}

static ma_result ma_context_init__ps2(ma_context *pContext, const ma_context_config *pConfig, ma_backend_callbacks *pCallbacks)
{
    (void)pConfig;

    // The main thread usually runs at priority 1, the highest one: it is moved one step
    // down so the audio thread can take its place (see ma_device_write__ps2)
    ee_thread_status_t status;
    if (ReferThreadStatus(GetThreadId(), &status) >= 0)
    {
        ps2MainThreadPriority = status.current_priority;
        if (ps2MainThreadPriority <= 1)
        {
            ps2MainThreadPriority = 2;
            ChangeThreadPriority(GetThreadId(), ps2MainThreadPriority);
        }
    }

    // Loads libsd.irx and audsrv.irx (embedded in ps2_drivers) and calls audsrv_init()
    if (init_audio_driver() < 0)
    {
        ma_log_post(ma_context_get_log(pContext), MA_LOG_LEVEL_ERROR, "PS2: Failed to initialize the audio driver (libsd/audsrv)");
        return MA_FAILED_TO_INIT_BACKEND;
    }

    pCallbacks->onContextInit = ma_context_init__ps2;
    pCallbacks->onContextUninit = ma_context_uninit__ps2;
    pCallbacks->onContextEnumerateDevices = ma_context_enumerate_devices__ps2;
    pCallbacks->onContextGetDeviceInfo = ma_context_get_device_info__ps2;
    pCallbacks->onDeviceInit = ma_device_init__ps2;
    pCallbacks->onDeviceUninit = ma_device_uninit__ps2;
    pCallbacks->onDeviceStart = ma_device_start__ps2;
    pCallbacks->onDeviceStop = ma_device_stop__ps2;
    pCallbacks->onDeviceRead = NULL;
    pCallbacks->onDeviceWrite = ma_device_write__ps2;
    pCallbacks->onDeviceDataLoop = NULL;    // miniaudio's default blocking loop calls onDeviceWrite

    return MA_SUCCESS;
}
