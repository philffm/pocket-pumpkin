// What btphone and btmusic share: BTstack's way to the chip on /dev/stpbt, the settings Amazon's stack makes
// after a reset, and the pairing data of the headset already paired on the Kindle.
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

// the first paired device that offers want_service (Handsfree, unless a program asks for another), or the one
// with the address want_addr
static const char * want_service = "0000111e-";
static const char * want_addr;
static int read_config(const char * path){
    char line[1024], k[33] = "";
    bd_addr_t addr, only;
    if (want_addr && !sscanf_bd_addr(want_addr, only)) return -1;
    int type = -1, handsfree = 0, in_device = 0;
    FILE * f = fopen(path, "r");
    if (!f){ printf("cannot read %s\n", path); return -1; }
    for (;;){
        char * s = fgets(line, sizeof(line), f);
        if (!s || line[0] == '['){
            if (in_device && (want_addr ? !memcmp(addr, only, 6) : handsfree) && strlen(k) == 32 && type >= 0){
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
        else if (!strncmp(line, "Service = ", 10)) handsfree = strstr(line, want_service) != NULL;
    }
    fclose(f);
    return key_type < 0 ? -1 : 0;
}

