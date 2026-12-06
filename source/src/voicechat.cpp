#include "cube.h"
#include "voicechat.h"

#include <SDL.h>
#include <enet/enet.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <opus/opus.h>
#include <rnnoise.h>
#include <speex/speex_preprocess.h>

extern void sendpackettoserv(int chan, ENetPacket *packet);
extern int connected;

#define VOICE_PACKET_MAGIC 0x49525643
#define VOICE_MAX_CLIENTS 256
#define VOICE_FRAME_SAMPLES 480
#define VOICE_PACKET_HEADER 8
#define VOICE_MAX_ENCODED_FRAME 1275
#define VOICE_MAX_PACKET (VOICE_PACKET_HEADER + VOICE_MAX_ENCODED_FRAME)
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
static int selected_capture_device = -1;

static SDL_AudioSpec capture_spec;
static SDL_AudioSpec playback_spec;

static SDL_mutex *audio_mutex = NULL;
static OpusEncoder *voice_encoder = NULL;
static OpusDecoder *voice_decoders[VOICE_MAX_CLIENTS] = { NULL };
static DenoiseState *voice_denoiser = NULL;
static SpeexPreprocessState *voice_preprocess = NULL;
static float capture_frame[VOICE_FRAME_SAMPLES];
static int capture_frame_count = 0;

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
static bool test_mode = false;

static uint16_t send_sequence = 0;

VARP(voice_team_only, 0, 0, 1);
SVARP(voice_ptt_bind, "Z");

static int voice_network_state = -1;

static void destroy_opus()
{
    if(voice_encoder)
        opus_encoder_destroy(voice_encoder);
    voice_encoder = NULL;

    for(int i = 0; i < VOICE_MAX_CLIENTS; ++i)
    {
        if(voice_decoders[i])
            opus_decoder_destroy(voice_decoders[i]);
        voice_decoders[i] = NULL;
    }

    if(voice_denoiser)
        rnnoise_destroy(voice_denoiser);
    voice_denoiser = NULL;
    if(voice_preprocess)
        speex_preprocess_state_destroy(voice_preprocess);
    voice_preprocess = NULL;
    capture_frame_count = 0;
    memset(capture_frame, 0, sizeof(capture_frame));
}

static int clamp_sample(int value)
{
    if(value > 32767)
        return 32767;

    if(value < -32768)
        return -32768;

    return value;
}

static void queue_capture_samples(const int16_t *samples, int count)
{
    if(!audio_mutex || !samples || count <= 0)
        return;

    SDL_LockMutex(audio_mutex);
    for(int i = 0; i < count; ++i)
    {
        if(local_count >= VOICE_CAPTURE_BUFFER_SAMPLES)
        {
            local_read_pos++;
            if(local_read_pos >= VOICE_CAPTURE_BUFFER_SAMPLES)
                local_read_pos = 0;
            local_count--;
        }
        local_buffer[local_write_pos] = samples[i];
        local_write_pos++;
        if(local_write_pos >= VOICE_CAPTURE_BUFFER_SAMPLES)
            local_write_pos = 0;
        local_count++;
    }
    SDL_UnlockMutex(audio_mutex);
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
    if(!stream || len <= 0 || !ptt_active || !voice_denoiser)
    {
        speaking = false;
        capture_frame_count = 0;
        return;
    }

    const int samples = len / (int)sizeof(int16_t);
    if(samples <= 0)
    {
        speaking = false;
        return;
    }

    const int16_t *input = (const int16_t *)stream;
    int peak = 0;
    for(int i = 0; i < samples; ++i)
    {
        const int value = input[i] < 0 ? -(int)input[i] : (int)input[i];
        if(value > peak)
            peak = value;
    }
    speaking = peak > 350;

    int16_t denoised[VOICE_FRAME_SAMPLES];
    int16_t speex_frame[VOICE_FRAME_SAMPLES];
    float output_frame[VOICE_FRAME_SAMPLES];
    for(int i = 0; i < samples; ++i)
    {
        capture_frame[capture_frame_count++] = (float)input[i] / 32768.0f;
        if(capture_frame_count == VOICE_FRAME_SAMPLES)
        {
            for(int j = 0; j < VOICE_FRAME_SAMPLES; ++j)
                speex_frame[j] = (int16_t)(capture_frame[j] * 32768.0f);
            if(voice_preprocess)
                speex_preprocess_run(voice_preprocess, speex_frame);
            for(int j = 0; j < VOICE_FRAME_SAMPLES; ++j)
                capture_frame[j] = (float)speex_frame[j] / 32768.0f;
            rnnoise_process_frame(voice_denoiser, output_frame, capture_frame);
            for(int j = 0; j < VOICE_FRAME_SAMPLES; ++j)
            {
                float value = output_frame[j] * 32768.0f;
                if(value > 32767.0f) value = 32767.0f;
                if(value < -32768.0f) value = -32768.0f;
                denoised[j] = (int16_t)value;
            }
            queue_capture_samples(denoised, VOICE_FRAME_SAMPLES);
            capture_frame_count = 0;
        }
    }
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

static bool open_capture_device()
{
    SDL_AudioSpec desired_capture;
    SDL_zero(desired_capture);
    desired_capture.freq = SAMPLE_RATE;
    desired_capture.format = AUDIO_S16LSB;
    desired_capture.channels = CHANNELS;
    desired_capture.samples = 480;
    desired_capture.callback = capture_callback;
    desired_capture.userdata = NULL;

    const char *device_name = NULL;
    const int device_count = SDL_GetNumAudioDevices(SDL_TRUE);
    if(selected_capture_device >= device_count)
        selected_capture_device = -1;
    if(selected_capture_device >= 0)
        device_name = SDL_GetAudioDeviceName(selected_capture_device, SDL_TRUE);

    capture_device = SDL_OpenAudioDevice(device_name, SDL_TRUE, &desired_capture, &capture_spec, 0);
    if(!capture_device)
        return false;

    if(capture_spec.format != AUDIO_S16LSB || capture_spec.channels != CHANNELS || capture_spec.freq != SAMPLE_RATE)
    {
        SDL_CloseAudioDevice(capture_device);
        capture_device = 0;
        return false;
    }
    return true;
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

    int opus_error = OPUS_OK;
    voice_encoder = opus_encoder_create(SAMPLE_RATE, CHANNELS, OPUS_APPLICATION_VOIP, &opus_error);
    if(!voice_encoder || opus_error != OPUS_OK)
    {
        conoutf("VoiceChat: Opus encoder creation failed");
        if(voice_encoder) opus_encoder_destroy(voice_encoder);
        voice_encoder = NULL;
        for(int i = 0; i < VOICE_MAX_CLIENTS; ++i)
        {
            if(voice_decoders[i]) opus_decoder_destroy(voice_decoders[i]);
            voice_decoders[i] = NULL;
        }
        SDL_DestroyMutex(audio_mutex);
        audio_mutex = NULL;
        return;
    }
    for(int i = 0; i < VOICE_MAX_CLIENTS; ++i)
    {
        voice_decoders[i] = opus_decoder_create(SAMPLE_RATE, CHANNELS, &opus_error);
        if(!voice_decoders[i] || opus_error != OPUS_OK)
        {
            conoutf("VoiceChat: Opus decoder creation failed");
            for(int j = 0; j <= i; ++j)
            {
                if(voice_decoders[j]) opus_decoder_destroy(voice_decoders[j]);
                voice_decoders[j] = NULL;
            }
            opus_encoder_destroy(voice_encoder);
            voice_encoder = NULL;
            SDL_DestroyMutex(audio_mutex);
            audio_mutex = NULL;
            return;
        }
    }
    voice_denoiser = rnnoise_create(NULL);
    voice_preprocess = speex_preprocess_state_init(VOICE_FRAME_SAMPLES, SAMPLE_RATE);
    if(!voice_denoiser || !voice_preprocess)
    {
        conoutf("VoiceChat: RNNoise state creation failed");
        destroy_opus();
        SDL_DestroyMutex(audio_mutex);
        audio_mutex = NULL;
        return;
    }

    if(rnnoise_get_frame_size() != VOICE_FRAME_SAMPLES)
    {
        conoutf("VoiceChat: RNNoise frame size mismatch");
        destroy_opus();
        SDL_DestroyMutex(audio_mutex);
        audio_mutex = NULL;
        return;
    }

    int speex_denoise = 1;
    int speex_noise_suppress = -18;
    int speex_agc = 0;
    int speex_vad = 0;
    int speex_dereverb = 0;
    speex_preprocess_ctl(voice_preprocess, SPEEX_PREPROCESS_SET_DENOISE, &speex_denoise);
    speex_preprocess_ctl(voice_preprocess, SPEEX_PREPROCESS_SET_NOISE_SUPPRESS, &speex_noise_suppress);
    speex_preprocess_ctl(voice_preprocess, SPEEX_PREPROCESS_SET_AGC, &speex_agc);
    speex_preprocess_ctl(voice_preprocess, SPEEX_PREPROCESS_SET_VAD, &speex_vad);
    speex_preprocess_ctl(voice_preprocess, SPEEX_PREPROCESS_SET_DEREVERB, &speex_dereverb);

    opus_encoder_ctl(voice_encoder, OPUS_SET_BITRATE(32000));
    opus_encoder_ctl(voice_encoder, OPUS_SET_COMPLEXITY(8));
    opus_encoder_ctl(voice_encoder, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));
    opus_encoder_ctl(voice_encoder, OPUS_SET_INBAND_FEC(1));
    opus_encoder_ctl(voice_encoder, OPUS_SET_PACKET_LOSS_PERC(8));
    opus_encoder_ctl(voice_encoder, OPUS_SET_DTX(1));

    if(!open_capture_device())
    {
        conoutf("VoiceChat: microphone open failed: %s", SDL_GetError());

        destroy_opus();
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

        destroy_opus();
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

        destroy_opus();
        SDL_DestroyMutex(audio_mutex);
        audio_mutex = NULL;

        return;
    }

    initialized = true;
    ptt_active = false;
    speaking = false;
    test_mode = false;
    send_frame_count = 0;
    send_sequence = 0;

    capture_frame_count = 0;
    voice_network_state = -1;

    clear_local_buffer();
    clear_all_remote();

    SDL_PauseAudioDevice(capture_device, 0);
    SDL_PauseAudioDevice(playback_device, 0);

    conoutf(
        "VoiceChat: initialized SpeexDSP + RNNoise + Opus 48kHz mono 32kbps 10ms"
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

    destroy_opus();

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
    test_mode = false;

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

        if(capture_device)
            SDL_LockAudioDevice(capture_device);
        capture_frame_count = 0;
        if(voice_denoiser)
            rnnoise_init(voice_denoiser, NULL);
        if(voice_preprocess)
        {
            speex_preprocess_state_destroy(voice_preprocess);
            voice_preprocess = speex_preprocess_state_init(VOICE_FRAME_SAMPLES, SAMPLE_RATE);
            if(voice_preprocess)
            {
                int denoise = 1, noise_suppress = -18, agc = 0, vad = 0, dereverb = 0;
                speex_preprocess_ctl(voice_preprocess, SPEEX_PREPROCESS_SET_DENOISE, &denoise);
                speex_preprocess_ctl(voice_preprocess, SPEEX_PREPROCESS_SET_NOISE_SUPPRESS, &noise_suppress);
                speex_preprocess_ctl(voice_preprocess, SPEEX_PREPROCESS_SET_AGC, &agc);
                speex_preprocess_ctl(voice_preprocess, SPEEX_PREPROCESS_SET_VAD, &vad);
                speex_preprocess_ctl(voice_preprocess, SPEEX_PREPROCESS_SET_DEREVERB, &dereverb);
            }
        }
        if(capture_device)
            SDL_UnlockAudioDevice(capture_device);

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

int voicechat_capture_device_count()
{
    if(SDL_WasInit(SDL_INIT_AUDIO) == 0 && SDL_InitSubSystem(SDL_INIT_AUDIO) < 0)
        return 0;
    return SDL_GetNumAudioDevices(SDL_TRUE);
}

const char *voicechat_capture_device_name(int index)
{
    const int count = voicechat_capture_device_count();
    if(index < 0 || index >= count)
        return NULL;
    return SDL_GetAudioDeviceName(index, SDL_TRUE);
}

int voicechat_capture_device_selected()
{
    return selected_capture_device;
}

bool voicechat_set_capture_device(int index)
{
    voicechat_init();
    if(!initialized)
        return false;

    const int count = voicechat_capture_device_count();
    if(index < -1 || index >= count)
        return false;
    if(index == selected_capture_device)
        return true;

    const int previous = selected_capture_device;
    if(capture_device)
    {
        SDL_PauseAudioDevice(capture_device, 1);
        SDL_CloseAudioDevice(capture_device);
        capture_device = 0;
    }

    selected_capture_device = index;
    if(!open_capture_device())
    {
        conoutf("VoiceChat: selected microphone could not be opened: %s", SDL_GetError());
        selected_capture_device = previous;
        if(!open_capture_device())
        {
            conoutf("VoiceChat: failed to restore previous microphone: %s", SDL_GetError());
            initialized = false;
            return false;
        }
        SDL_PauseAudioDevice(capture_device, 0);
        return false;
    }

    capture_frame_count = 0;
    if(voice_denoiser)
        rnnoise_init(voice_denoiser, NULL);
    if(voice_preprocess)
    {
        speex_preprocess_state_destroy(voice_preprocess);
        voice_preprocess = speex_preprocess_state_init(VOICE_FRAME_SAMPLES, SAMPLE_RATE);
        if(voice_preprocess)
        {
            int denoise = 1, noise_suppress = -18, agc = 0, vad = 0, dereverb = 0;
            speex_preprocess_ctl(voice_preprocess, SPEEX_PREPROCESS_SET_DENOISE, &denoise);
            speex_preprocess_ctl(voice_preprocess, SPEEX_PREPROCESS_SET_NOISE_SUPPRESS, &noise_suppress);
            speex_preprocess_ctl(voice_preprocess, SPEEX_PREPROCESS_SET_AGC, &agc);
            speex_preprocess_ctl(voice_preprocess, SPEEX_PREPROCESS_SET_VAD, &vad);
            speex_preprocess_ctl(voice_preprocess, SPEEX_PREPROCESS_SET_DEREVERB, &dereverb);
        }
    }
    clear_local_buffer();
    SDL_PauseAudioDevice(capture_device, 0);
    conoutf("VoiceChat: microphone changed to %s", selected_capture_device >= 0 ? SDL_GetAudioDeviceName(selected_capture_device, SDL_TRUE) : "System default");
    return true;
}

void voicechat_set_test_mode(bool enabled)
{
    test_mode = enabled;
    if(!enabled)
        send_frame_count = 0;
    conoutf("VoiceChat: server loopback test %s", enabled ? "enabled - hold PTT to hear yourself" : "disabled");
}

bool voicechat_test_mode()
{
    return test_mode;
}

void voicechat_receive(int sender, const uchar *data, int len)
{
    playerent *sender_player = sender >= 0 ? getclient(sender) : NULL;
    if(!initialized || !audio_mutex || sender < 0 || sender >= VOICE_MAX_CLIENTS || !voice_decoders[sender] || (sender_player && sender_player->muted))
        return;
    if(!data || len <= 0 || len > VOICE_MAX_ENCODED_FRAME)
        return;

    int16_t decoded[VOICE_FRAME_SAMPLES];
    const int decoded_samples = opus_decode(voice_decoders[sender], data, len, decoded, VOICE_FRAME_SAMPLES, 0);
    if(decoded_samples != VOICE_FRAME_SAMPLES)
        return;

    SDL_LockMutex(audio_mutex);
    VoiceBuffer &v = remote[sender];
    if(v.count > VOICE_MAX_BUFFER_SAMPLES)
    {
        v.read_pos = v.write_pos;
        v.count = 0;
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
        v.data[v.write_pos] = decoded[i];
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
    if(send_frame_count != VOICE_FRAME_SAMPLES || !voice_encoder)
        return;
    int sender = player1 ? player1->clientnum : -1;
    if(sender < 0 || sender >= VOICE_MAX_CLIENTS)
    {
        send_frame_count = 0;
        return;
    }
    uchar packetdata[VOICE_MAX_PACKET];
    const int encoded_len = opus_encode(voice_encoder, send_frame, VOICE_FRAME_SAMPLES,
                                        packetdata + VOICE_PACKET_HEADER, VOICE_MAX_ENCODED_FRAME);
    if(encoded_len > 0 && encoded_len <= VOICE_MAX_ENCODED_FRAME)
    {
        packetdata[0] = (VOICE_PACKET_MAGIC >> 24) & 0xFF;
        packetdata[1] = (VOICE_PACKET_MAGIC >> 16) & 0xFF;
        packetdata[2] = (VOICE_PACKET_MAGIC >> 8) & 0xFF;
        packetdata[3] = VOICE_PACKET_MAGIC & 0xFF;
        packetdata[4] = sender & 0xFF;
        packetdata[5] = (voice_team_only ? 1 : 0) | (test_mode ? 0x80 : 0);
        packetdata[6] = encoded_len & 0xFF;
        packetdata[7] = (encoded_len >> 8) & 0xFF;
        ENetPacket *packet = enet_packet_create(packetdata, VOICE_PACKET_HEADER + encoded_len, 0);
        if(packet)
            sendpackettoserv(1, packet);
    }
    send_sequence++;
    send_frame_count = 0;
}

void voicechat_update()
{
    if(!initialized)
        voicechat_init();

    if(!initialized)
        return;

    const bool network_connected = connected != 0;
    const int network_state = network_connected ? 1 : 0;
    if(network_state != voice_network_state)
    {
        voice_network_state = network_state;
        voicechat_set_ptt(false);
        send_frame_count = 0;
        clear_local_buffer();
        clear_all_remote();
        if(voice_encoder) opus_encoder_ctl(voice_encoder, OPUS_RESET_STATE);
        for(int i = 0; i < VOICE_MAX_CLIENTS; ++i)
            if(voice_decoders[i]) opus_decoder_ctl(voice_decoders[i], OPUS_RESET_STATE);
    }

    if(!network_connected)
        return;

    const Uint8 *keyboard = SDL_GetKeyboardState(NULL);

    bool active = false;
    SDL_Scancode ptt_scancode = SDL_GetScancodeFromName(voice_ptt_bind);
    if(keyboard && ptt_scancode != SDL_SCANCODE_UNKNOWN)
        active = keyboard[ptt_scancode] != 0;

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