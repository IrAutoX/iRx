#include "cube.h"
#include "voicechat.h"

#include <SDL.h>
#include <enet/enet.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

extern void sendpackettoserv(int chan, ENetPacket *packet);

#define VOICE_PACKET_MAGIC 0x49525643
#define VOICE_MAX_CLIENTS 256
#define VOICE_FRAME_SAMPLES 480
#define VOICE_FRAME_BYTES (VOICE_FRAME_SAMPLES * sizeof(int16_t))
#define VOICE_PACKET_HEADER 8
#define VOICE_MAX_PACKET (VOICE_PACKET_HEADER + VOICE_FRAME_BYTES)
#define VOICE_CAPTURE_BUFFER_SAMPLES 4800
#define VOICE_REMOTE_BUFFER_SAMPLES 2880
#define VOICE_TARGET_BUFFER_SAMPLES 960
#define VOICE_MAX_BUFFER_SAMPLES 2880
#define VOICE_SPEAK_TIMEOUT 300

static const int SAMPLE_RATE = 48000;
static const int CHANNELS = 1;

struct VoiceBuffer
{
    int16_t data[VOICE_REMOTE_BUFFER_SAMPLES];

    int read_pos;
    int write_pos;
    int count;

    Uint32 last_packet;
    bool speaking;
};

static SDL_AudioDeviceID capture_device = 0;
static SDL_AudioDeviceID playback_device = 0;

static SDL_AudioSpec capture_spec;
static SDL_AudioSpec playback_spec;

static SDL_mutex *audio_mutex = NULL;

static int16_t local_buffer[VOICE_CAPTURE_BUFFER_SAMPLES];
static int local_read_pos = 0;
static int local_write_pos = 0;
static int local_count = 0;

static VoiceBuffer remote[VOICE_MAX_CLIENTS];

static int16_t send_frame[VOICE_FRAME_SAMPLES];
static int send_frame_count = 0;

static bool initialized = false;
static bool ptt_active = false;
static bool speaking = false;

static uint16_t send_sequence = 0;

static float dc_filter_x = 0.0f;
static float dc_filter_y = 0.0f;

static int clamp_sample(int value)
{
    if(value > 32767)
        return 32767;

    if(value < -32768)
        return -32768;

    return value;
}

static int16_t process_capture_sample(int16_t sample)
{
    float x = (float)sample;

    float y = x - dc_filter_x + (dc_filter_y * 0.995f);

    dc_filter_x = x;
    dc_filter_y = y;

    if(y > 32767.0f)
        y = 32767.0f;

    if(y < -32768.0f)
        y = -32768.0f;

    return (int16_t)y;
}

static void clear_local_buffer()
{
    if(!audio_mutex)
        return;

    SDL_LockMutex(audio_mutex);

    local_read_pos = 0;
    local_write_pos = 0;
    local_count = 0;

    memset(local_buffer, 0, sizeof(local_buffer));

    SDL_UnlockMutex(audio_mutex);
}

static void clear_remote(int cn)
{
    if(cn < 0 || cn >= VOICE_MAX_CLIENTS || !audio_mutex)
        return;

    SDL_LockMutex(audio_mutex);

    remote[cn].read_pos = 0;
    remote[cn].write_pos = 0;
    remote[cn].count = 0;
    remote[cn].last_packet = 0;
    remote[cn].speaking = false;

    memset(remote[cn].data, 0, sizeof(remote[cn].data));

    SDL_UnlockMutex(audio_mutex);
}

static void clear_all_remote()
{
    if(!audio_mutex)
        return;

    SDL_LockMutex(audio_mutex);

    memset(remote, 0, sizeof(remote));

    SDL_UnlockMutex(audio_mutex);
}

static void capture_callback(void *userdata, Uint8 *stream, int len)
{
    if(!stream || len <= 0)
    {
        speaking = false;
        return;
    }

    if(!ptt_active)
    {
        speaking = false;
        return;
    }

    if(!audio_mutex)
        return;

    int samples = len / (int)sizeof(int16_t);

    if(samples <= 0)
    {
        speaking = false;
        return;
    }

    const int16_t *input = (const int16_t *)stream;

    int peak = 0;

    for(int i = 0; i < samples; ++i)
    {
        int value = input[i];

        if(value < 0)
            value = -value;

        if(value > peak)
            peak = value;
    }

    speaking = peak > 350;

    SDL_LockMutex(audio_mutex);

    for(int i = 0; i < samples; ++i)
    {
        int16_t value = process_capture_sample(input[i]);

        if(local_count >= VOICE_CAPTURE_BUFFER_SAMPLES)
        {
            local_read_pos++;

            if(local_read_pos >= VOICE_CAPTURE_BUFFER_SAMPLES)
                local_read_pos = 0;

            local_count--;
        }

        local_buffer[local_write_pos] = value;

        local_write_pos++;

        if(local_write_pos >= VOICE_CAPTURE_BUFFER_SAMPLES)
            local_write_pos = 0;

        local_count++;
    }

    SDL_UnlockMutex(audio_mutex);
}

static void playback_callback(void *userdata, Uint8 *stream, int len)
{
    if(!stream || len <= 0)
        return;

    memset(stream, 0, len);

    if(!audio_mutex)
        return;

    const int samples = len / (int)sizeof(int16_t);
    int16_t *output = (int16_t *)stream;

    SDL_LockMutex(audio_mutex);

    Uint32 now = SDL_GetTicks();

    for(int cn = 0; cn < VOICE_MAX_CLIENTS; ++cn)
    {
        if(remote[cn].speaking)
        {
            if(now - remote[cn].last_packet > VOICE_SPEAK_TIMEOUT)
                remote[cn].speaking = false;
        }
    }

    for(int i = 0; i < samples; ++i)
    {
        int mix = 0;
        int active_sources = 0;

        for(int cn = 0; cn < VOICE_MAX_CLIENTS; ++cn)
        {
            VoiceBuffer &v = remote[cn];

            if(v.count <= 0)
                continue;

            if(v.count > VOICE_MAX_BUFFER_SAMPLES)
                v.count = VOICE_MAX_BUFFER_SAMPLES;

            int value = v.data[v.read_pos];

            v.read_pos++;

            if(v.read_pos >= VOICE_REMOTE_BUFFER_SAMPLES)
                v.read_pos = 0;

            v.count--;

            mix += value;
            active_sources++;
        }

        if(active_sources > 1)
        {
            float scaled = (float)mix / sqrtf((float)active_sources);

            if(scaled > 32767.0f)
                scaled = 32767.0f;

            if(scaled < -32768.0f)
                scaled = -32768.0f;

            mix = (int)scaled;
        }

        output[i] = (int16_t)clamp_sample(mix);
    }

    SDL_UnlockMutex(audio_mutex);
}

void voicechat_init()
{
    if(initialized)
        return;

    if(SDL_WasInit(SDL_INIT_AUDIO) == 0)
    {
        if(SDL_InitSubSystem(SDL_INIT_AUDIO) < 0)
        {
            conoutf("VoiceChat: SDL audio init failed: %s", SDL_GetError());
            return;
        }
    }

    audio_mutex = SDL_CreateMutex();

    if(!audio_mutex)
    {
        conoutf("VoiceChat: mutex creation failed");
        return;
    }

    SDL_AudioSpec desired_capture;
    SDL_zero(desired_capture);

    desired_capture.freq = SAMPLE_RATE;
    desired_capture.format = AUDIO_S16LSB;
    desired_capture.channels = CHANNELS;
    desired_capture.samples = 480;
    desired_capture.callback = capture_callback;
    desired_capture.userdata = NULL;

    capture_device = SDL_OpenAudioDevice(
        NULL,
        SDL_TRUE,
        &desired_capture,
        &capture_spec,
        0
    );

    if(!capture_device)
    {
        conoutf("VoiceChat: microphone open failed: %s", SDL_GetError());

        SDL_DestroyMutex(audio_mutex);
        audio_mutex = NULL;

        return;
    }

    SDL_AudioSpec desired_playback;
    SDL_zero(desired_playback);

    desired_playback.freq = SAMPLE_RATE;
    desired_playback.format = AUDIO_S16LSB;
    desired_playback.channels = CHANNELS;
    desired_playback.samples = 480;
    desired_playback.callback = playback_callback;
    desired_playback.userdata = NULL;

    playback_device = SDL_OpenAudioDevice(
        NULL,
        SDL_FALSE,
        &desired_playback,
        &playback_spec,
        0
    );

    if(!playback_device)
    {
        conoutf("VoiceChat: speaker open failed: %s", SDL_GetError());

        SDL_CloseAudioDevice(capture_device);
        capture_device = 0;

        SDL_DestroyMutex(audio_mutex);
        audio_mutex = NULL;

        return;
    }

    if(capture_spec.format != AUDIO_S16LSB ||
       playback_spec.format != AUDIO_S16LSB ||
       capture_spec.channels != 1 ||
       playback_spec.channels != 1 ||
       capture_spec.freq != SAMPLE_RATE ||
       playback_spec.freq != SAMPLE_RATE)
    {
        conoutf("VoiceChat: unsupported audio format");

        SDL_CloseAudioDevice(capture_device);
        SDL_CloseAudioDevice(playback_device);

        capture_device = 0;
        playback_device = 0;

        SDL_DestroyMutex(audio_mutex);
        audio_mutex = NULL;

        return;
    }

    initialized = true;
    ptt_active = false;
    speaking = false;
    send_frame_count = 0;
    send_sequence = 0;

    dc_filter_x = 0.0f;
    dc_filter_y = 0.0f;

    clear_local_buffer();
    clear_all_remote();

    SDL_PauseAudioDevice(capture_device, 0);
    SDL_PauseAudioDevice(playback_device, 0);

    conoutf(
        "VoiceChat: initialized 48kHz mono 16-bit 10ms"
    );
}

void voicechat_shutdown()
{
    if(!initialized)
        return;

    ptt_active = false;
    speaking = false;
    send_frame_count = 0;

    if(capture_device)
    {
        SDL_PauseAudioDevice(capture_device, 1);
        SDL_CloseAudioDevice(capture_device);
        capture_device = 0;
    }

    if(playback_device)
    {
        SDL_PauseAudioDevice(playback_device, 1);
        SDL_CloseAudioDevice(playback_device);
        playback_device = 0;
    }

    if(audio_mutex)
    {
        SDL_DestroyMutex(audio_mutex);
        audio_mutex = NULL;
    }

    initialized = false;

    local_read_pos = 0;
    local_write_pos = 0;
    local_count = 0;

    send_sequence = 0;

    memset(remote, 0, sizeof(remote));
}

void voicechat_set_ptt(bool active)
{
    if(!initialized)
        return;

    if(ptt_active == active)
        return;

    ptt_active = active;

    if(!active)
    {
        speaking = false;
        send_frame_count = 0;

        dc_filter_x = 0.0f;
        dc_filter_y = 0.0f;

        clear_local_buffer();
    }
}

bool voicechat_is_ptt()
{
    return ptt_active;
}

bool voicechat_is_initialized()
{
    return initialized;
}

bool voicechat_is_speaking()
{
    return speaking;
}

void voicechat_receive(int sender, const uchar *data, int len)
{
    if(!initialized || !audio_mutex)
        return;

    if(sender < 0 || sender >= VOICE_MAX_CLIENTS)
        return;

    if(!data || len <= 0 || len > VOICE_MAX_PACKET)
        return;

    if(len < VOICE_PACKET_HEADER)
        return;

    const uint32_t magic =
        ((uint32_t)data[0] << 24) |
        ((uint32_t)data[1] << 16) |
        ((uint32_t)data[2] << 8) |
        ((uint32_t)data[3]);

    if(magic != VOICE_PACKET_MAGIC)
        return;

    const int payload_len =
        (int)data[6] |
        ((int)data[7] << 8);

    if(payload_len != VOICE_FRAME_BYTES)
        return;

    if(payload_len + VOICE_PACKET_HEADER != len)
        return;

    if(payload_len <= 0 || payload_len > VOICE_FRAME_BYTES)
        return;

    const int16_t *samples =
        (const int16_t *)(data + VOICE_PACKET_HEADER);

    SDL_LockMutex(audio_mutex);

    VoiceBuffer &v = remote[sender];

    if(v.count > VOICE_MAX_BUFFER_SAMPLES)
    {
        v.read_pos = v.write_pos;
        v.count = 0;
    }

    if(v.count > VOICE_TARGET_BUFFER_SAMPLES * 2)
    {
        SDL_UnlockMutex(audio_mutex);
        return;
    }

    for(int i = 0; i < VOICE_FRAME_SAMPLES; ++i)
    {
        if(v.count >= VOICE_REMOTE_BUFFER_SAMPLES)
        {
            v.read_pos++;

            if(v.read_pos >= VOICE_REMOTE_BUFFER_SAMPLES)
                v.read_pos = 0;

            v.count--;
        }

        v.data[v.write_pos] = samples[i];

        v.write_pos++;

        if(v.write_pos >= VOICE_REMOTE_BUFFER_SAMPLES)
            v.write_pos = 0;

        v.count++;
    }

    v.last_packet = SDL_GetTicks();
    v.speaking = true;

    SDL_UnlockMutex(audio_mutex);
}

bool voicechat_is_remote_speaking(int cn)
{
    if(cn < 0 || cn >= VOICE_MAX_CLIENTS || !audio_mutex)
        return false;

    bool result = false;

    SDL_LockMutex(audio_mutex);

    if(remote[cn].speaking)
    {
        Uint32 now = SDL_GetTicks();

        if(now - remote[cn].last_packet <= VOICE_SPEAK_TIMEOUT)
            result = true;
        else
            remote[cn].speaking = false;
    }

    SDL_UnlockMutex(audio_mutex);

    return result;
}

static bool get_local_sample(int16_t &sample)
{
    bool result = false;

    SDL_LockMutex(audio_mutex);

    if(local_count > 0)
    {
        sample = local_buffer[local_read_pos];

        local_read_pos++;

        if(local_read_pos >= VOICE_CAPTURE_BUFFER_SAMPLES)
            local_read_pos = 0;

        local_count--;

        result = true;
    }

    SDL_UnlockMutex(audio_mutex);

    return result;
}

static void send_voice_frame()
{
    if(send_frame_count != VOICE_FRAME_SAMPLES)
        return;

    int sender = player1 ? player1->clientnum : -1;

    if(sender < 0 || sender >= VOICE_MAX_CLIENTS)
    {
        send_frame_count = 0;
        return;
    }

    uchar packetdata[VOICE_MAX_PACKET];

    packetdata[0] = (VOICE_PACKET_MAGIC >> 24) & 0xFF;
    packetdata[1] = (VOICE_PACKET_MAGIC >> 16) & 0xFF;
    packetdata[2] = (VOICE_PACKET_MAGIC >> 8) & 0xFF;
    packetdata[3] = VOICE_PACKET_MAGIC & 0xFF;

    packetdata[4] = sender & 0xFF;
    packetdata[5] = (sender >> 8) & 0xFF;

    packetdata[6] = VOICE_FRAME_BYTES & 0xFF;
    packetdata[7] = (VOICE_FRAME_BYTES >> 8) & 0xFF;

    memcpy(
        packetdata + VOICE_PACKET_HEADER,
        send_frame,
        VOICE_FRAME_BYTES
    );

    ENetPacket *packet = enet_packet_create(
        packetdata,
        VOICE_MAX_PACKET,
        ENET_PACKET_FLAG_UNRELIABLE_FRAGMENT
    );

    if(packet)
        sendpackettoserv(1, packet);

    send_sequence++;
    send_frame_count = 0;
}

void voicechat_update()
{
    if(!initialized)
        voicechat_init();

    if(!initialized)
        return;

    const Uint8 *keyboard = SDL_GetKeyboardState(NULL);

    bool active = false;

    if(keyboard)
        active = keyboard[SDL_SCANCODE_Z] != 0;

    voicechat_set_ptt(active);

    if(!ptt_active)
        return;

    if(!audio_mutex)
        return;

    int processed = 0;

    while(processed < VOICE_FRAME_SAMPLES * 2)
    {
        int16_t sample;

        if(!get_local_sample(sample))
            break;

        send_frame[send_frame_count++] = sample;
        processed++;

        if(send_frame_count >= VOICE_FRAME_SAMPLES)
            send_voice_frame();
    }
}