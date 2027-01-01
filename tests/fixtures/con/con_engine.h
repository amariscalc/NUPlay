/* HOST TEST DOUBLE ONLY, not a production ABI header. The relevant declarations
 * mirror houqai/Con-app Engine/src/ffi/abi.rs at 7910b068 (GPL-3.0).
 * The real build uses upstream cbindgen output, never this fixture. */
#ifndef CON_ENGINE_H
#define CON_ENGINE_H
#include <stddef.h>
#include <stdint.h>
#define CON_ENGINE_ABI_VERSION 2
#define CON_OK 0
#define CON_ERR_INVALID_ARGUMENT -1
#define CON_ERR_NOT_READY -2
#define CON_ERR_SEND_FAILED -6
#define CON_LOG_NONE -1
#define CON_EVENT_VIDEO 13
#define CON_EVENT_AUDIO 14
#define CON_EVENT_CONNECTED 9
#define CON_EVENT_QUIT 24
#define CON_CODEC_H264 0u
#define CON_CODEC_H265 1u
#define CON_VIDEO_PARAMETER_SETS 0
#define CON_VIDEO_PICTURE 1
#define CON_VIDEO_FLAG_DECODE_ONLY 0x01
typedef struct ConCloudConfig {
    const char *address;
    const char *session_id;
    const char *launch_spec;
    uint32_t codec;
    uint32_t max_fps;
    uint32_t mtu_in;
    uint32_t mtu_out;
    uint32_t rtt_us;
    uint16_t port;
    uint8_t prefix;
    uint8_t ps5;
    uint8_t handshake_key[16];
} ConCloudConfig;
typedef struct ConSessionOptions {
    double loss_ceiling;
    const char *video_capture_path;
    int32_t dualsense;
    int32_t log_level;
    uint32_t stats_interval_ms;
    uint8_t discard_video;
    uint8_t discard_audio;
    uint8_t idr_on_fec_failure;
    uint8_t decode_audio;
} ConSessionOptions;
typedef struct ConVideoEvent {
    const uint8_t *data;
    size_t size;
    size_t padded_size;
    uint32_t frames_lost;
    uint32_t codec;
    uint32_t width;
    uint32_t height;
    uint32_t kind;
    uint16_t frame_index;
    uint8_t profile;
    uint8_t recovered;
    uint8_t fec_recovered;
    uint8_t keyframe;
    uint8_t accepted;
    uint8_t flags;
} ConVideoEvent;
typedef struct ConAudioEvent {
    const int16_t *pcm;
    size_t pcm_count;
    const uint8_t *opus;
    size_t opus_size;
    size_t samples_per_channel;
    uint32_t sample_rate;
    uint16_t frame_index;
    uint8_t channels;
    uint8_t decoded;
    uint8_t concealed;
} ConAudioEvent;
typedef struct ConQuitEvent {
    const char *text;
    uint32_t reason;
    uint32_t stage;
    uint8_t is_error;
} ConQuitEvent;
typedef struct ConTouch {
    int16_t id;
    uint16_t x;
    uint16_t y;
} ConTouch;
typedef struct ConControllerState {
    uint32_t buttons;
    int16_t left_x;
    int16_t left_y;
    int16_t right_x;
    int16_t right_y;
    ConTouch touches[2];
    float gyro[3];
    float accel[3];
    float orientation[4];
    uint8_t l2;
    uint8_t r2;
} ConControllerState;
typedef union { ConVideoEvent video; ConAudioEvent audio; ConQuitEvent quit; } ConEventData;
typedef struct { uint32_t type; ConEventData data; } ConEvent;
typedef struct ConSession ConSession;
typedef void (*ConEventCallback)(void *,ConEvent *);
uint32_t con_engine_abi_version(void);
int32_t con_session_options_default(ConSessionOptions *);
int32_t con_session_start_cloud(const ConCloudConfig *,const ConSessionOptions *,ConEventCallback,void *,ConSession **);
int32_t con_session_set_controller_state(ConSession *,const ConControllerState *);
int32_t con_session_request_keyframe(ConSession *);
void con_session_stop(ConSession *);
void con_session_free(ConSession *);
#endif
