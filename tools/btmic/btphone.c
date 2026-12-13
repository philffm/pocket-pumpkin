// btphone: a Bluetooth headset's microphone and earpiece on the Kindle. Acts as a hands-free "phone" with
// BTstack on /dev/stpbt (Amazon's Bluetooth services must be stopped) for a headset already paired on the
// Kindle; the voice itself goes through the kernel module kmod/btcvsd_raw (/dev/btcvsd, CVSD).
// usage: btphone <bt_config.conf> <mic.raw> <speaker.raw> [seconds] [utterance.raw]
// With utterance.raw (for talking with a program): whenever someone has said something and paused, that file
// appears (same format); while it exists, or while there is speaker audio, the microphone is not listened to.
// mic.raw is written, speaker.raw read, both 8 kHz 16-bit mono (files or FIFOs). Runs until SIGTERM, the
// headset hangs up, or [seconds] have passed. Prints "audio up" once you can talk. The pairing key is never printed.
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "btstack.h"
#include "btstack_run_loop_posix.h"
#include "cvsd.h"

// ---- transport: H4 packets on the MediaTek character device (no UART, so no termios) ----

static int fd = -1;
static btstack_data_source_t source;
static void (*deliver)(uint8_t type, uint8_t * packet, uint16_t size);
static uint8_t rx[8192];
static int rx_len;

// length of the H4 packet at the start of b (type byte included), 0 if incomplete, -1 if not H4
static int h4_length(const uint8_t * b, int n){
    int len;
    if (n < 1) return 0;
    switch (b[0]){
        case HCI_EVENT_PACKET:    if (n < 3) return 0; len = 3 + b[2]; break;
        case HCI_ACL_DATA_PACKET: if (n < 5) return 0; len = 5 + (b[3] | b[4] << 8); break;
        case HCI_SCO_DATA_PACKET: if (n < 4) return 0; len = 4 + b[3]; break;
        default: return -1;
    }
    if (len > (int) sizeof(rx) / 2) return -1;
    return n >= len ? len : 0;
}

static void on_readable(btstack_data_source_t * ds, btstack_data_source_callback_type_t type){
    UNUSED(ds); UNUSED(type);
    static uint8_t packet[HCI_INCOMING_PRE_BUFFER_SIZE + sizeof(rx) / 2];
    int n = read(fd, rx + rx_len, sizeof(rx) - rx_len);
    if (n <= 0) return;
    rx_len += n;
    for (;;){
        int len = h4_length(rx, rx_len);
        if (len == 0) break;
        if (len < 0){ printf("transport: unexpected byte 0x%02x, dropping %d bytes\n", rx[0], rx_len); rx_len = 0; break; }
        uint8_t kind = rx[0];
        memcpy(packet + HCI_INCOMING_PRE_BUFFER_SIZE, rx + 1, len - 1);
        memmove(rx, rx + len, rx_len - len);
        rx_len -= len;
        deliver(kind, packet + HCI_INCOMING_PRE_BUFFER_SIZE, len - 1);
    }
}

static int write_h4(uint8_t type, const uint8_t * packet, int size){
    static uint8_t out[4096];
    if (size + 1 > (int) sizeof(out)) return -1;
    out[0] = type;
    memcpy(out + 1, packet, size);
    for (int tries = 0; tries < 200; tries++){
        int n = write(fd, out, size + 1);
        if (n == size + 1) return 0;
        if (n < 0 && errno != EAGAIN && errno != EINTR) break;
        usleep(1000);
    }
    printf("transport: write failed: %s\n", strerror(errno));
    return -1;
}

static bd_addr_t adapter;      // the Kindle's own address, from the pairing file
static int have_adapter;

// send a command before BTstack runs and wait for its "command complete"
static int command_now(const uint8_t * cmd, int size){
    uint8_t b[260];
    struct pollfd p = { .fd = fd, .events = POLLIN };
    if (write_h4(HCI_COMMAND_DATA_PACKET, cmd, size)) return -1;
    for (int got = 0; got < 7; ){
        if (poll(&p, 1, 2000) <= 0) return -1;
        int n = read(fd, b + got, sizeof(b) - got);
        if (n <= 0) return -1;
        got += n;
    }
    return b[0] == HCI_EVENT_PACKET && b[1] == 0x0e && b[6] == 0 ? 0 : -1;
}

// the chip starts with a factory address; the headset is paired with the one Amazon's stack sets (MediaTek 0xfc1a)
static void set_address(void){
    const uint8_t reset[] = { 0x03, 0x0c, 0 };
    uint8_t set[9] = { 0x1a, 0xfc, 6 };
    reverse_bd_addr(adapter, set + 3);
    if (command_now(reset, sizeof(reset)) || command_now(set, sizeof(set))) printf("could not set the chip's address\n");
}

static void t_init(const void * config){ UNUSED(config); }
static int t_open(void){
    fd = open("/dev/stpbt", O_RDWR | O_NONBLOCK);
    if (fd < 0){ printf("open /dev/stpbt: %s\n", strerror(errno)); return -1; }
    rx_len = 0;
    if (have_adapter) set_address();
    btstack_run_loop_set_data_source_fd(&source, fd);
    btstack_run_loop_set_data_source_handler(&source, on_readable);
    btstack_run_loop_add_data_source(&source);
    btstack_run_loop_enable_data_source_callbacks(&source, DATA_SOURCE_CALLBACK_READ);
    return 0;
}
static int t_close(void){
    if (fd < 0) return 0;
    btstack_run_loop_remove_data_source(&source);
    close(fd);
    fd = -1;
    return 0;
}
static void t_register(void (*handler)(uint8_t, uint8_t *, uint16_t)){ deliver = handler; }
static int t_send(uint8_t type, uint8_t * packet, int size){ return write_h4(type, packet, size); }

static const hci_transport_t transport = {
    .name = "stpbt", .init = t_init, .open = t_open, .close = t_close,
    .register_packet_handler = t_register, .send_packet = t_send,   // synchronous: no can_send_packet_now
};

// ---- the settings Amazon's stack sends at every start (read from its own HCI log) ----

static int chip_step;
static btstack_chipset_result_t chip_next(uint8_t * cmd){
    static const uint8_t list[][11] = {
        { 0x79, 0xfc, 8, 0x07, 0x80, 0x00, 0x06, 0x05, 0x07, 0x00, 0x01 },
        { 0x93, 0xfc, 3, 0xff, 0xff, 0xff },
        { 0x7a, 0xfc, 7, 0x03, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00 },
    };
    if (chip_step >= 3) return BTSTACK_CHIPSET_DONE;
    memcpy(cmd, list[chip_step], 3 + list[chip_step][2]);
    chip_step++;
    return BTSTACK_CHIPSET_VALID_COMMAND;
}
static const btstack_chipset_t chipset = { .name = "mtk", .next_command = chip_next };

// ---- pairing data ----

static bd_addr_t headset;
static link_key_t key;
static int key_type = -1;

// the first paired device that offers Handsfree (0x111e)
static int read_config(const char * path){
    char line[1024], k[33] = "";
    bd_addr_t addr;
    int type = -1, handsfree = 0, in_device = 0;
    FILE * f = fopen(path, "r");
    if (!f){ printf("cannot read %s\n", path); return -1; }
    for (;;){
        char * s = fgets(line, sizeof(line), f);
        if (!s || line[0] == '['){
            if (in_device && handsfree && strlen(k) == 32 && type >= 0){
                memcpy(headset, addr, 6);
                for (int i = 0; i < 16; i++){ unsigned v; sscanf(k + 2 * i, "%2x", &v); key[15 - i] = v; }   // Bluedroid stores it reversed
                key_type = type;
                break;
            }
            if (!s) break;
            line[strcspn(line, "]\r\n")] = 0;
            in_device = sscanf_bd_addr(line + 1, addr);
            k[0] = 0; type = -1; handsfree = 0;
        } else if (!strncmp(line, "Address = ", 10)) have_adapter = sscanf_bd_addr(line + 10, adapter);
        else if (!strncmp(line, "LinkKey = ", 10)) snprintf(k, sizeof(k), "%.32s", line + 10);
        else if (!strncmp(line, "LinkKeyType = ", 14)) type = atoi(line + 14);
        else if (!strncmp(line, "Service = ", 10)) handsfree = strstr(line, "0000111e-") != NULL;
    }
    fclose(f);
    return key_type < 0 ? -1 : 0;
}

// ---- hands-free audio gateway ----

static uint8_t sdp_record[200];
static const uint8_t codecs[] = { HFP_CODEC_CVSD };
static hfp_ag_indicator_t indicators[] = {
    {1, "service", 0, 1, 1, 0, 0, 0}, {2, "call", 0, 1, 0, 1, 1, 0}, {3, "callsetup", 0, 3, 0, 1, 1, 0},
    {4, "battchg", 0, 5, 3, 0, 0, 0}, {5, "signal", 0, 5, 5, 0, 1, 0}, {6, "roam", 0, 1, 0, 0, 1, 0},
    {7, "callheld", 0, 2, 0, 1, 1, 0},
};
static const char * hold[] = { "1", "1x", "2", "2x", "3" };
static hci_con_handle_t sco = HCI_CON_HANDLE_INVALID;
static int seconds, spk_is_pipe, mic_fd = -1, spk_fd = -1, voice_fd = -1;
static unsigned long received, played;
static volatile sig_atomic_t stop;
static btstack_timer_source_t timer, tick;
static btstack_data_source_t voice;
static btstack_packet_callback_registration_t hci_callback;
static cvsd_t dec, enc;
static int peak;

// how loud the microphone was, 0..10 (-40 dB and below is 0), for a level meter: /tmp/btvoice.level
static void write_level(void){
    int level = peak ? (int) ((20 * log10f(peak / 32768.0f) + 40) / 3.6f + 0.5f) : 0;
    peak = 0;
    FILE * f = fopen("/tmp/btvoice.level.new", "w");
    if (!f) return;
    fprintf(f, "%d\n", level < 0 ? 0 : level > 10 ? 10 : level);
    fclose(f);
    rename("/tmp/btvoice.level.new", "/tmp/btvoice.level");
}

// ---- cut the microphone into utterances ----

#define RATE 8000
static const char * utt_path;
static int16_t utt[20 * RATE];                      // the longest utterance; also holds the lead-in
static int16_t block[160];                          // 20 ms
static int utt_len, utt_loud, utt_quiet, block_len, talking, since_up, spk_quiet = RATE;

static void take_block(void){
    int max = 0;
    for (int i = 0; i < 160; i++) if (abs(block[i]) > max) max = abs(block[i]);
    int loud = max > 1200;                          // about -29 dB; the headset sends pure silence between words
    if (!talking){                                  // keep the last 300 ms, so the first sound isn't cut off
        int keep = 3 * RATE / 10;
        if (utt_len >= keep){ memmove(utt, utt + 160, (utt_len - 160) * 2); utt_len -= 160; }
    }
    memcpy(utt + utt_len, block, sizeof(block));
    utt_len += 160;
    if (loud){ talking = 1; utt_loud += 160; utt_quiet = 0; }
    else if (talking) utt_quiet += 160;
    if (!talking || (utt_quiet < 12 * RATE / 10 && utt_len + 160 <= 20 * RATE)) return;
    if (utt_loud >= RATE / 4){                      // shorter than that is a click or a cough
        char tmp[200];
        snprintf(tmp, sizeof(tmp), "%s.new", utt_path);
        FILE * f = fopen(tmp, "w");
        if (f){ fwrite(utt, 2, utt_len, f); fclose(f); rename(tmp, utt_path); printf("heard %d ms\n", utt_len / 8); }
    }
    talking = utt_len = utt_loud = utt_quiet = 0;
}

static void listen_for_utterance(const int16_t * pcm, int samples){
    since_up += samples;
    if (since_up < 3 * RATE / 2 || spk_quiet < 4 * RATE / 10 || access(utt_path, F_OK) == 0){   // click, our own voice, busy
        talking = utt_len = utt_loud = utt_quiet = block_len = 0;
        return;
    }
    for (int i = 0; i < samples; i++){
        block[block_len++] = pcm[i];
        if (block_len == 160){ take_block(); block_len = 0; }
    }
}

static void finish(const char * why, int code){
    printf("%s; %lu bytes from the headset, %lu of speaker audio used\n", why, received, played);
    if (voice_fd >= 0) close(voice_fd);
    hci_power_control(HCI_POWER_OFF);
    exit(code);
}

// for every byte of voice that arrives one goes out, so both directions keep the headset's pace
static void on_voice(btstack_data_source_t * ds, btstack_data_source_callback_type_t type){
    UNUSED(ds); UNUSED(type);
    uint8_t in[480], out[480];
    int16_t pcm[480];
    int n = read(voice_fd, in, sizeof(in));
    if (n <= 0) return;
    received += n;
    int samples = cvsd_decode(&dec, in, n, pcm);
    if (mic_fd >= 0 && samples && write(mic_fd, pcm, samples * 2) < 0 && errno != EAGAIN) mic_fd = -1;
    for (int i = 0; i < samples; i++) if (abs(pcm[i]) > peak) peak = abs(pcm[i]);
    int16_t mic_pcm[480];
    memcpy(mic_pcm, pcm, samples * 2);
    if (utt_path) listen_for_utterance(mic_pcm, samples);
    // n bytes of CVSD carry n samples of 8 kHz audio
    // a live source may run a little faster than the headset: never let more than 100 ms pile up
    int waiting = 0;
    while (spk_is_pipe && !utt_path && ioctl(spk_fd, FIONREAD, &waiting) == 0 && waiting > 1600)
        if (read(spk_fd, pcm, sizeof(pcm)) <= 0) break;
    memset(pcm, 0, n * 2);
    int got = spk_fd >= 0 ? read(spk_fd, pcm, n * 2) : 0;
    if (got > 0){ played += got; spk_quiet = 0; }
    else if (spk_quiet < RATE) spk_quiet += n;
    cvsd_encode(&enc, pcm, n, out);
    if (write(voice_fd, out, n) < 0 && errno != EAGAIN) printf("voice write: %s\n", strerror(errno));
}

static void on_timeout(btstack_timer_source_t * t){
    UNUSED(t);
    if (sco == HCI_CON_HANDLE_INVALID) finish("no voice link in time", 1);
    finish("time is up", received ? 0 : 1);
}

static void set_timer(int ms){
    btstack_run_loop_remove_timer(&timer);
    btstack_run_loop_set_timer_handler(&timer, on_timeout);
    btstack_run_loop_set_timer(&timer, ms);
    btstack_run_loop_add_timer(&timer);
}

static void on_tick(btstack_timer_source_t * t){
    static int ticks;
    if (stop) finish("stopped", 0);
    if (received && ++ticks % 8 == 0) write_level();
    btstack_run_loop_set_timer(t, 100);
    btstack_run_loop_add_timer(t);
}

static void on_signal(int s){ (void) s; stop = 1; }

static void on_packet(uint8_t type, uint16_t channel, uint8_t * p, uint16_t size){
    UNUSED(channel); UNUSED(size);
    if (type != HCI_EVENT_PACKET) return;
    switch (hci_event_packet_get_type(p)){
        case HCI_EVENT_CONNECTION_COMPLETE:
            printf("headset %s (status 0x%02x)\n", hci_event_connection_complete_get_status(p) ? "did not answer" : "answered", hci_event_connection_complete_get_status(p));
            break;
        case BTSTACK_EVENT_STATE:
            if (btstack_event_state_get_state(p) != HCI_STATE_WORKING) break;
            printf("Bluetooth chip up, calling the headset\n");
            gap_store_link_key_for_bd_addr(headset, key, (link_key_type_t) key_type);
            hfp_ag_establish_service_level_connection(headset);
            break;
        case HCI_EVENT_HFP_META:
            switch (hci_event_hfp_meta_get_subevent_code(p)){
                case HFP_SUBEVENT_SERVICE_LEVEL_CONNECTION_ESTABLISHED:
                    if (hfp_subevent_service_level_connection_established_get_status(p)) finish("hands-free link refused", 1);
                    printf("hands-free link up, asking for voice\n");
                    hfp_ag_establish_audio_connection(hfp_subevent_service_level_connection_established_get_acl_handle(p));
                    break;
                case HFP_SUBEVENT_AUDIO_CONNECTION_ESTABLISHED:
                    if (hfp_subevent_audio_connection_established_get_status(p)) finish("voice link refused", 1);
                    sco = hfp_subevent_audio_connection_established_get_sco_handle(p);
                    printf("audio up\n");
                    btstack_run_loop_remove_timer(&timer);
                    if (seconds) set_timer(seconds * 1000);
                    break;
                case HFP_SUBEVENT_AUDIO_CONNECTION_RELEASED:
                    finish("the headset closed the voice link", 0);
                    break;
                default: break;
            }
            break;
        default: break;
    }
}

int main(int argc, char ** argv){
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc < 4){ printf("usage: %s <bt_config.conf> <mic.raw> <speaker.raw> [seconds]\n", argv[0]); return 2; }
    if (argc > 4) seconds = atoi(argv[4]);
    if (argc > 5) utt_path = argv[5];
    if (read_config(argv[1])){ printf("no paired hands-free headset found\n"); return 2; }
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    signal(SIGPIPE, SIG_IGN);
    // O_RDWR: opening a FIFO never blocks, whether or not the other side is there
    mic_fd = open(argv[2], O_RDWR | O_NONBLOCK | O_CREAT | O_TRUNC, 0600);
    spk_fd = open(argv[3], O_RDWR | O_NONBLOCK);
    struct stat st;
    spk_is_pipe = spk_fd >= 0 && fstat(spk_fd, &st) == 0 && S_ISFIFO(st.st_mode);
    if (mic_fd >= 0 && fstat(mic_fd, &st) == 0 && S_ISFIFO(st.st_mode)) fcntl(mic_fd, 1031 /* F_SETPIPE_SZ */, 4096);
    voice_fd = open("/dev/btcvsd", O_RDWR | O_NONBLOCK);     // before the link: this turns the interrupt on
    if (voice_fd < 0){ printf("/dev/btcvsd: %s (is btcvsd_raw loaded?)\n", strerror(errno)); return 2; }
    cvsd_init(&dec);
    cvsd_init(&enc);

    btstack_memory_init();
    btstack_run_loop_init(btstack_run_loop_posix_get_instance());
    hci_init(&transport, NULL);
    hci_set_chipset(&chipset);
    hci_set_link_key_db(btstack_link_key_db_memory_instance());
    hci_set_sco_voice_setting(0x60);
    hci_set_master_slave_policy(0);
    gap_set_local_name("Kindle");

    l2cap_init();
    rfcomm_init();
    uint16_t features = (1 << HFP_AGSF_ESCO_S4) | (1 << HFP_AGSF_EXTENDED_ERROR_RESULT_CODES);
    hfp_ag_init(1);
    hfp_ag_init_supported_features(features);
    hfp_ag_init_codecs(sizeof(codecs), codecs);
    hfp_ag_init_ag_indicators(7, indicators);
    hfp_ag_init_call_hold_services(5, hold);
    sdp_init();
    hfp_ag_create_sdp_record_with_codecs(sdp_record, sdp_create_service_record_handle(), 1, "AG", 0, features, sizeof(codecs), codecs);
    sdp_register_service(sdp_record);

    hci_callback.callback = &on_packet;
    hci_add_event_handler(&hci_callback);
    hfp_ag_register_packet_handler(&on_packet);

    btstack_run_loop_set_data_source_fd(&voice, voice_fd);
    btstack_run_loop_set_data_source_handler(&voice, on_voice);
    btstack_run_loop_add_data_source(&voice);
    btstack_run_loop_enable_data_source_callbacks(&voice, DATA_SOURCE_CALLBACK_READ);
    btstack_run_loop_set_timer_handler(&tick, on_tick);
    btstack_run_loop_set_timer(&tick, 100);
    btstack_run_loop_add_timer(&tick);

    set_timer(18000);
    hci_power_control(HCI_POWER_ON);
    btstack_run_loop_execute();
    return 0;
}
