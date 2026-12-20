// A Bluetooth keyboard next to the music, so that one program has the chip for both. The pairing is the one
// kindle-hid-passthrough made (its cache/pairing_keys.json, named by BTKBD_KEYS). An experiment: it connects and
// says how many key reports came in, never which keys.
#include <ctype.h>
#include "classic/hid_host.h"

static bd_addr_t kbd_addr;
static int have_kbd;
static uint16_t kbd_cid;
static unsigned long kbd_reports;
static uint8_t kbd_descriptors[512];
static btstack_packet_callback_registration_t kbd_callback;
static btstack_timer_source_t kbd_timer;

// the first device of the file: "XX:XX:XX:XX:XX:XX/P": { "link_key": { ... "value": "32 hex" }, "link_key_type": n }
static int kbd_read_keys(const char * path, link_key_t k, int * type){
    static char t[4096];
    FILE * f = fopen(path, "r");
    char * p, * v;
    size_t n;
    if (!f) return 0;
    n = fread(t, 1, sizeof(t) - 1, f);
    fclose(f);
    t[n] = 0;
    for (p = t; (p = strchr(p, '"')) != NULL; p++) if (strlen(p) > 18 && p[3] == ':' && p[6] == ':' && sscanf_bd_addr(p + 1, kbd_addr)) break;
    if (!p || !(v = strstr(p, "\"value\"")) || !(v = strchr(v + 7, '"'))) return 0;
    for (int i = 0; i < 16; i++){
        unsigned x;
        if (!isxdigit((unsigned char) v[1 + 2 * i]) || sscanf(v + 1 + 2 * i, "%2x", &x) != 1) return 0;
        k[i] = x;
    }
    v = strstr(p, "\"link_key_type\"");
    *type = v && (v = strchr(v, ':')) ? atoi(v + 1) : 0;
    return 1;
}

static void kbd_connect(btstack_timer_source_t * t){
    UNUSED(t);
    if (!kbd_cid) hid_host_connect(kbd_addr, HID_PROTOCOL_MODE_BOOT, &kbd_cid);
}

static void on_kbd(uint8_t type, uint16_t channel, uint8_t * p, uint16_t size){
    UNUSED(channel); UNUSED(size);
    if (type != HCI_EVENT_PACKET || hci_event_packet_get_type(p) != HCI_EVENT_HID_META) return;
    switch (hci_event_hid_meta_get_subevent_code(p)){
        case HID_SUBEVENT_INCOMING_CONNECTION:   // the keyboard woke up and calls
            kbd_cid = hid_subevent_incoming_connection_get_hid_cid(p);
            hid_host_accept_connection(kbd_cid, HID_PROTOCOL_MODE_BOOT);
            break;
        case HID_SUBEVENT_CONNECTION_OPENED:
            if (hid_subevent_connection_opened_get_status(p)){ printf("keyboard: not connected (%u)\n", hid_subevent_connection_opened_get_status(p)); kbd_cid = 0; }
            else printf("keyboard: connected\n");
            break;
        case HID_SUBEVENT_CONNECTION_CLOSED:
            printf("keyboard: gone\n"); kbd_cid = 0; break;
        case HID_SUBEVENT_REPORT:
            if (++kbd_reports % 10 == 1) printf("keyboard: %lu reports, %lu s of sound so far\n", kbd_reports, played / RATE);
            break;
    }
}

// call once the chip works; the keyboard is called a little later, so as not to get in the headset's way
static void kbd_up(void){
    if (!have_kbd) return;
    gap_connectable_control(1);
    btstack_run_loop_set_timer_handler(&kbd_timer, kbd_connect);
    btstack_run_loop_set_timer(&kbd_timer, 6000);
    btstack_run_loop_add_timer(&kbd_timer);
}

static void kbd_init(const char * path){
    link_key_t k;
    int type;
    if (!path || !kbd_read_keys(path, k, &type)) return;
    have_kbd = 1;
    hid_host_init(kbd_descriptors, sizeof(kbd_descriptors));
    hid_host_register_packet_handler(&on_kbd);
    gap_set_default_link_policy_settings(LM_LINK_POLICY_ENABLE_SNIFF_MODE | LM_LINK_POLICY_ENABLE_ROLE_SWITCH);
    gap_store_link_key_for_bd_addr(kbd_addr, k, (link_key_type_t) type);
}
