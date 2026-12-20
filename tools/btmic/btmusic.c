// btmusic: music to the Bluetooth headset paired on the Kindle (A2DP, SBC) with BTstack on /dev/stpbt, so that
// Amazon's Bluetooth is not needed. Amazon's services must be stopped.
// usage: btmusic <bt_config.conf> <audio.raw> [address [ramp seconds]]
//   audio: 44.1 kHz 16-bit stereo, a file or a FIFO. address: that paired device, else the first speaker.
//   ramp: for an alarm: play the file again and again, from quiet to full over that many seconds.
// The volume is the number 0-100 in the file named by BTMUSIC_GAIN, read while playing (100 without it).
// Plays until the end of a file, SIGTERM, or the headset leaves. Prints "audio up" when sound starts.
// A FIFO that stays silent for 3 s pauses the stream (the link stays up); the next sound starts it again.
// The headset's buttons (AVRCP) are written as lines "pause", "resume", "next", "prev" to the file named by
// the environment variable BTMUSIC_KEYS.
// Exit code 0: it played. Anything else: it couldn't, and the caller should give the headset back to Amazon.
// The sending of packets follows BTstack's a2dp_source_demo.
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "btstack.h"
#include "btstack_run_loop_posix.h"
#include "btstack_sbc_bluedroid.h"
#include "classic/avrcp.h"
#include "classic/avrcp_target.h"
#include "bt_common.h"

#define TICK_MS 10
#define RATE 44100

static uint8_t capabilities[] = { (AVDTP_SBC_44100 << 4) | AVDTP_SBC_STEREO | AVDTP_SBC_JOINT_STEREO, 0xff, 2, 53 };
static uint8_t configuration[4], sdp_record[150];
static const btstack_sbc_encoder_t * encoder;
static btstack_sbc_encoder_bluedroid_t encoder_state;
static struct { uint16_t cid; uint8_t seid; uint16_t max_payload, count; uint32_t timestamp, last_ms, carry, ready; int waiting, streaming; uint8_t data[1030]; } out;
static struct { int channels, blocks, subbands, bitpool, rate; btstack_sbc_allocation_method_t method; btstack_sbc_channel_mode_t mode; } sbc;
static int audio_fd = -1, is_pipe, at_end;
static unsigned long played;
#include "btkbd.h"
static int ramp;                 // seconds; 0: play once, as it is
static int quiet_ms, asleep, waking;   // silence on the FIFO so far; the stream is paused; asked to start again
static uint16_t avrcp_cid;
static const char * keys_path, * gain_path;
static int volume = 256;         // of 256
static uint8_t avrcp_record[200];
static volatile sig_atomic_t stop;
static btstack_timer_source_t ticker, deadline;
static btstack_packet_callback_registration_t hci_callback;

static void finish(const char * why, int code){
    printf("%s; %lu s played\n", why, played / RATE);
    hci_power_control(HCI_POWER_OFF);
    exit(code);
}
static void on_deadline(btstack_timer_source_t * t){ UNUSED(t); finish("no music link in time", 1); }
static void on_signal(int s){ (void) s; stop = 1; }

static void read_volume(void){
    static uint32_t next;
    uint32_t now = btstack_run_loop_get_time_ms();
    if (!gain_path || (int32_t) (now - next) < 0) return;
    next = now + 100;
    FILE * f = fopen(gain_path, "r");
    if (!f) return;
    int v;
    if (fscanf(f, "%d", &v) == 1 && v >= 0 && v <= 100) volume = v * 256 / 100;
    fclose(f);
}

// encode what is due since the last tick into one packet, and ask to send it once it is full
static void on_tick(btstack_timer_source_t * t){
    btstack_run_loop_set_timer(t, TICK_MS);
    btstack_run_loop_add_timer(t);
    if (stop) finish("stopped", 0);
    if (asleep){   // paused: look ten times a second whether there is sound again
        btstack_run_loop_remove_timer(t);
        btstack_run_loop_set_timer(t, 100);
        btstack_run_loop_add_timer(t);
        struct pollfd p = { .fd = audio_fd, .events = POLLIN };
        if (!waking && poll(&p, 1, 0) > 0) waking = a2dp_source_start_stream(out.cid, out.seid) == ERROR_CODE_SUCCESS;   // still pausing: next time
        return;
    }
    if (!out.streaming) return;
    read_volume();
    if (is_pipe && quiet_ms >= 3000){
        asleep = 1; waking = 0; quiet_ms = 0; out.ready = 0; out.count = 0; out.waiting = 0;
        a2dp_source_pause_stream(out.cid, out.seid);
        if (avrcp_cid) avrcp_target_set_playback_status(avrcp_cid, AVRCP_PLAYBACK_STATUS_PAUSED);
        printf("quiet: stream paused\n");
        return;
    }
    uint32_t now = btstack_run_loop_get_time_ms();
    uint32_t passed = now - out.last_ms;
    out.last_ms = now;
    out.carry += passed * RATE;
    out.ready += out.carry / 1000;
    out.carry %= 1000;
    if (out.ready > RATE / 5) out.ready = RATE / 5;          // after a stall, don't burst
    if (out.waiting) return;
    int samples = encoder->num_audio_frames(&encoder_state);
    int bytes = encoder->sbc_buffer_length(&encoder_state);
    while (out.ready >= (uint32_t) samples && out.count + bytes <= out.max_payload && 1 + out.count + bytes <= (int) sizeof(out.data)){
        int16_t pcm[256 * 2];
        int want = samples * 4, got = 0;
        memset(pcm, 0, sizeof(pcm));
        static uint8_t part[4];              // the start of a frame that a pipe split
        static int held;
        memcpy(pcm, part, held); got = held; held = 0;
        while (got < want){
            int n = read(audio_fd, (uint8_t *) pcm + got, want - got);
            if (n > 0){ got += n; continue; }
            if (n == 0 && !is_pipe){
                if (ramp && lseek(audio_fd, 0, SEEK_CUR) > 0){ lseek(audio_fd, 0, SEEK_SET); continue; }
                at_end = 1;
            }
            break;
        }
        if (volume < 256) for (int i = 0; i < samples * 2; i++) pcm[i] = (int16_t) (((int32_t) pcm[i] * volume) >> 8);
        if (ramp){   // 5 % at first, full after `ramp` seconds
            unsigned long full = (unsigned long) ramp * RATE;
            int gain = played >= full ? 256 : 13 + (int) ((uint64_t) played * 243 / full);
            for (int i = 0; i < samples * 2; i++) pcm[i] = (int16_t) (((int32_t) pcm[i] * gain) >> 8);
        }
        if (is_pipe && got < want && (got & 3)){ held = got & 3; got -= held; memcpy(part, (uint8_t *) pcm + got, held); memset((uint8_t *) pcm + got, 0, held); }
        quiet_ms = got ? 0 : quiet_ms + samples * 1000 / RATE;
        played += samples;
        encoder->encode_signed_16(&encoder_state, pcm, &out.data[1 + out.count]);
        out.count += bytes;
        out.ready -= samples;
    }
    if (out.count && out.count + bytes > out.max_payload){
        out.waiting = 1;
        a2dp_source_stream_endpoint_request_can_send_now(out.cid, out.seid);
    }
    if (at_end) finish("end of the file", 0);
}

static void send_packet(void){
    int bytes = encoder->sbc_buffer_length(&encoder_state);
    int frames = out.count / bytes;
    out.data[0] = frames;
    a2dp_source_stream_send_media_payload_rtp(out.cid, out.seid, 0, out.timestamp, out.data, out.count + 1);
    out.timestamp += frames * encoder->num_audio_frames(&encoder_state);
    out.count = 0;
    out.waiting = 0;
}

static void on_a2dp(uint8_t type, uint16_t channel, uint8_t * p, uint16_t size){
    UNUSED(channel); UNUSED(size);
    if (type != HCI_EVENT_PACKET || hci_event_packet_get_type(p) != HCI_EVENT_A2DP_META) return;
    switch (p[2]){
        case A2DP_SUBEVENT_SIGNALING_CONNECTION_ESTABLISHED:
            if (a2dp_subevent_signaling_connection_established_get_status(p)) finish("headset did not accept", 1);
            printf("headset connected\n");
            break;
        case A2DP_SUBEVENT_SIGNALING_MEDIA_CODEC_SBC_CONFIGURATION: {
            sbc.channels = a2dp_subevent_signaling_media_codec_sbc_configuration_get_num_channels(p);
            sbc.blocks = a2dp_subevent_signaling_media_codec_sbc_configuration_get_block_length(p);
            sbc.subbands = a2dp_subevent_signaling_media_codec_sbc_configuration_get_subbands(p);
            sbc.bitpool = a2dp_subevent_signaling_media_codec_sbc_configuration_get_max_bitpool_value(p);
            sbc.rate = a2dp_subevent_signaling_media_codec_sbc_configuration_get_sampling_frequency(p);
            int mode = a2dp_subevent_signaling_media_codec_sbc_configuration_get_channel_mode(p);
            sbc.method = (btstack_sbc_allocation_method_t) (a2dp_subevent_signaling_media_codec_sbc_configuration_get_allocation_method(p) - 1);
            sbc.mode = mode == AVDTP_CHANNEL_MODE_MONO ? SBC_CHANNEL_MODE_MONO : mode == AVDTP_CHANNEL_MODE_DUAL_CHANNEL ? SBC_CHANNEL_MODE_DUAL_CHANNEL
                     : mode == AVDTP_CHANNEL_MODE_STEREO ? SBC_CHANNEL_MODE_STEREO : SBC_CHANNEL_MODE_JOINT_STEREO;
            break;
        }
        case A2DP_SUBEVENT_STREAM_ESTABLISHED:
            if (a2dp_subevent_stream_established_get_status(p)) finish("no music stream", 1);
            if (sbc.rate != RATE || sbc.channels != 2) finish("the headset wants another format", 1);
            encoder = btstack_sbc_encoder_bluedroid_init_instance(&encoder_state);
            encoder->configure(&encoder_state, SBC_MODE_STANDARD, sbc.blocks, sbc.subbands, sbc.method, sbc.rate, sbc.bitpool, sbc.mode);
            out.max_payload = btstack_min(a2dp_max_media_payload_size(out.cid, out.seid), sizeof(out.data) - 1);
            a2dp_source_start_stream(out.cid, out.seid);
            if (!avrcp_cid){ uint16_t cid; avrcp_connect(headset, &cid); }   // not every headset opens the button channel itself
            break;
        case A2DP_SUBEVENT_STREAM_STARTED:
            btstack_run_loop_remove_timer(&deadline);
            out.streaming = 1;
            asleep = 0; waking = 0; quiet_ms = 0;
            if (avrcp_cid) avrcp_target_set_playback_status(avrcp_cid, AVRCP_PLAYBACK_STATUS_PLAYING);
            out.last_ms = btstack_run_loop_get_time_ms();
            printf("audio up\n");
            break;
        case A2DP_SUBEVENT_STREAMING_CAN_SEND_MEDIA_PACKET_NOW: send_packet(); break;
        case A2DP_SUBEVENT_STREAM_SUSPENDED:   // ours, or the headset's own: either way the next sound starts it again
            out.streaming = 0; asleep = 1; waking = 0; out.ready = 0; out.count = 0; out.waiting = 0;
            break;
        case A2DP_SUBEVENT_SIGNALING_CONNECTION_RELEASED:
        case A2DP_SUBEVENT_STREAM_RELEASED: finish("the headset left", 1); break;
        default: break;
    }
}

// ---- the headset's buttons
static void on_avrcp(uint8_t type, uint16_t channel, uint8_t * p, uint16_t size){
    UNUSED(channel); UNUSED(size);
    if (type != HCI_EVENT_PACKET || hci_event_packet_get_type(p) != HCI_EVENT_AVRCP_META) return;
    if (p[2] == AVRCP_SUBEVENT_CONNECTION_ESTABLISHED && !avrcp_subevent_connection_established_get_status(p)){
        avrcp_cid = avrcp_subevent_connection_established_get_avrcp_cid(p);
        avrcp_target_set_playback_status(avrcp_cid, asleep ? AVRCP_PLAYBACK_STATUS_PAUSED : AVRCP_PLAYBACK_STATUS_PLAYING);
        printf("buttons connected\n");
    } else if (p[2] == AVRCP_SUBEVENT_CONNECTION_RELEASED) avrcp_cid = 0;
}
static void on_button(uint8_t type, uint16_t channel, uint8_t * p, uint16_t size){
    UNUSED(channel); UNUSED(size);
    if (type != HCI_EVENT_PACKET || hci_event_packet_get_type(p) != HCI_EVENT_AVRCP_META || p[2] != AVRCP_SUBEVENT_OPERATION) return;
    if (!avrcp_subevent_operation_get_button_pressed(p)) return;
    const char * line = NULL;
    switch (avrcp_subevent_operation_get_operation_id(p)){
        case AVRCP_OPERATION_ID_PLAY:     line = "resume"; break;
        case AVRCP_OPERATION_ID_PAUSE:    line = "pause"; break;
        case AVRCP_OPERATION_ID_FORWARD:  line = "next"; break;
        case AVRCP_OPERATION_ID_BACKWARD: line = "prev"; break;
        default: break;
    }
    if (!line) return;
    printf("button: %s\n", line);
    FILE * f = keys_path ? fopen(keys_path, "a") : NULL;
    if (f){ fprintf(f, "%s\n", line); fclose(f); }
}

static void on_hci(uint8_t type, uint16_t channel, uint8_t * p, uint16_t size){
    UNUSED(channel); UNUSED(size);
    if (type != HCI_EVENT_PACKET || hci_event_packet_get_type(p) != BTSTACK_EVENT_STATE) return;
    if (btstack_event_state_get_state(p) != HCI_STATE_WORKING) return;
    printf("Bluetooth chip up, calling the headset\n");
    gap_store_link_key_for_bd_addr(headset, key, (link_key_type_t) key_type);
    kbd_up();
    a2dp_source_establish_stream(headset, &out.cid);
}

int main(int argc, char ** argv){
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc < 3){ printf("usage: %s <bt_config.conf> <audio.raw> [address [ramp seconds]]\n", argv[0]); return 2; }
    want_service = "0000110b-";                      // A2DP sink: speakers and headphones
    if (argc > 3 && argv[3][0]) want_addr = argv[3];
    if (argc > 4) ramp = atoi(argv[4]);
    if (read_config(argv[1])){ printf("no paired headset found\n"); return 2; }
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    struct stat st;
    is_pipe = stat(argv[2], &st) == 0 && S_ISFIFO(st.st_mode);
    audio_fd = open(argv[2], is_pipe ? O_RDWR | O_NONBLOCK : O_RDONLY);
    if (audio_fd < 0){ printf("%s: %s\n", argv[2], strerror(errno)); return 2; }

    btstack_memory_init();
    btstack_run_loop_init(btstack_run_loop_posix_get_instance());
    hci_init(&transport, NULL);
    hci_set_chipset(&chipset);
    hci_set_link_key_db(btstack_link_key_db_memory_instance());
    hci_set_master_slave_policy(0);
    gap_set_local_name("Kindle");
    l2cap_init();
    kbd_init(getenv("BTKBD_KEYS"));
    a2dp_source_init();
    a2dp_source_register_packet_handler(&on_a2dp);
    avdtp_stream_endpoint_t * endpoint = a2dp_source_create_stream_endpoint(AVDTP_AUDIO, AVDTP_CODEC_SBC, capabilities, sizeof(capabilities), configuration, sizeof(configuration));
    if (!endpoint) return 2;
    avdtp_set_preferred_sampling_frequency(endpoint, RATE);
    out.seid = avdtp_local_seid(endpoint);
    sdp_init();
    a2dp_source_create_sdp_record(sdp_record, sdp_create_service_record_handle(), AVDTP_SOURCE_FEATURE_MASK_PLAYER, NULL, NULL);
    sdp_register_service(sdp_record);
    keys_path = getenv("BTMUSIC_KEYS");
    gain_path = getenv("BTMUSIC_GAIN");
    avrcp_init();
    avrcp_register_packet_handler(&on_avrcp);
    avrcp_target_init();
    avrcp_target_register_packet_handler(&on_button);
    avrcp_target_create_sdp_record(avrcp_record, sdp_create_service_record_handle(), AVRCP_FEATURE_MASK_CATEGORY_PLAYER_OR_RECORDER, NULL, NULL);
    sdp_register_service(avrcp_record);
    hci_callback.callback = &on_hci;
    hci_add_event_handler(&hci_callback);

    btstack_run_loop_set_timer_handler(&ticker, on_tick);
    btstack_run_loop_set_timer(&ticker, TICK_MS);
    btstack_run_loop_add_timer(&ticker);
    btstack_run_loop_set_timer_handler(&deadline, on_deadline);
    btstack_run_loop_set_timer(&deadline, 18000);
    btstack_run_loop_add_timer(&deadline);
    hci_power_control(HCI_POWER_ON);
    btstack_run_loop_execute();
    return 0;
}
