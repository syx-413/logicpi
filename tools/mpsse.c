// Local libftdi interposer for openFPGALoader. Only split complete MPSSE streams.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>

typedef unsigned char byte;
typedef int (*writer)(void *, const byte *, int);

// Retry only interface A acquisition, never a programming operation.
typedef int (*claim_fn)(void *, int);
static claim_fn real_claim;

int libusb_claim_interface(void *dev, int iface)
{
    enum { USB_BUSY = -6 };  // libusb LIBUSB_ERROR_BUSY
    if (!real_claim) real_claim = (claim_fn)dlsym(RTLD_NEXT, "libusb_claim_interface");
    if (!real_claim) return -1;
    int rc = real_claim(dev, iface);
    for (int i = 0; iface == 0 && rc == USB_BUSY && i < 4; i++) {
        unsigned delay = 100u << i;
        fprintf(stderr, "[USB] Interface A busy, retry %d/4 in %u ms\n", i+1, delay);
        usleep(delay * 1000);
        rc = real_claim(dev, iface);
    }
    if (rc < 0) fprintf(stderr, "[USB] Claim interface %d failed (libusb %d)\n", iface, rc);
    return rc;
}

// Match the successful PyUSB sequence on interface A. Flash mode also skips one
// purge pair before the second clock command (GW2A SPI setup).
typedef int (*control_fn)(void *, byte, byte, unsigned short, unsigned short,
                          byte *, unsigned short, unsigned int);
static control_fn control;
static void *initializing, *flash_dev;
static unsigned skipped;

int libusb_control_transfer(void *dev, byte type, byte request, unsigned short value,
                            unsigned short index, byte *data, unsigned short len,
                            unsigned int timeout)
{
    if (!control) control = (control_fn)dlsym(RTLD_NEXT, "libusb_control_transfer");
    if (!control) return -1;
    int channel_a = type == 0x40 && index == 1 && len == 0;
    int enter = channel_a && request == 11 && (value >> 8) == 2;
    if (channel_a && initializing == dev && request == 0 && (value == 1 || value == 2)) {
        fprintf(stderr, "[FTDI] Skipped startup purge %u\n", value);
        return 0;
    }
    if (channel_a && dev == flash_dev && request == 0 && (value == 1 || value == 2)
        && !(skipped & value)) {
        skipped |= value;
        fprintf(stderr, "[FTDI] Skipped Flash clock purge %u\n", value);
        return 0;
    }
    if (enter) value = 0x0200;
    int rc = control(dev, type, request, value, index, data, len, timeout);
    if (channel_a && (request == 11 || (request == 0 && value == 0))) {
        initializing = flash_dev = NULL;
        skipped = 0;
        if (enter && rc == 0) {
            initializing = dev;
            if (getenv("OFL_FLASH_1MHZ")) flash_dev = dev;
            fprintf(stderr, "[FTDI] MPSSE A mode=0x0200, settling 50 ms\n");
            usleep(50000);
        }
    }
    return rc;
}

static int length(const byte *p, int n)
{
    switch (*p) {
    case 0x80: case 0x82: case 0x86: return 3;
    case 0x81: case 0x83: case 0x84: case 0x85: case 0x87:
    case 0x8a: case 0x8b: case 0x8c: case 0x8d: case 0x96: case 0x97:
        return 1;
    case 0x11: case 0x31: case 0x19: case 0x39:
        return n < 3 ? 0 : 4 + p[1] + 256 * p[2];
    case 0x22: case 0x2a: return 2;
    case 0x4b: case 0x6b: case 0x13: case 0x33: case 0x20:
    case 0x1b: case 0x3b: case 0x28:
        if (n < 3) return 0;
        return 3;
    default: return 0;
    }
}

static int flash_active;
static unsigned command_gap_us(void)
{
    // Keep the original gap during initialization, detection and SRAM loads.
    const char *fast = flash_active ? getenv("OFL_FLASH_FAST") : NULL;
    if (fast && !strcmp(fast, "turbo")) return 0;
    return fast && !strcmp(fast, "1") ? 100 : 1000;
}

static int send_commands(writer send, void *ctx, const byte *p, int n, int read_only)
{
    static const byte scan[] = {0x4b,5,255,0x4b,3,0x82,0x39,3,0,255,255,255,255,0x87};
    static const byte read_dr[] = {0x28,3,0};
    static int fast_bulk = -1;
    if (fast_bulk < 0) fast_bulk = getenv("OFL_FAST_BULK") != NULL;
    const unsigned gap = fast_bulk ? 0 : command_gap_us();
    int replace = read_only && n == sizeof scan && !memcmp(p, scan, sizeof scan);
    for (int i = 0; i < n;) {
        int size = length(p+i, n-i);
        if (!size || size > n-i) return send(ctx, p, n);
        i += size;
    }
    for (int i = 0; i < n;) {
        int size = length(p+i, n-i);
        int alt = replace && i == 6;
        int want = alt ? (int)sizeof read_dr : size;
        int rc = send(ctx, alt ? read_dr : p+i, want);
        if (rc != want) return rc < 0 ? rc : -1;
        i += size;
        // Bulk clocking such as SVF RUNTEST must not sleep between every MPSSE
        // command. Initialization still uses the 50 ms settling delay in the
        // libusb control-transfer hook.
        if (i < n && gap) usleep(gap);
    }
    return n;
}

static writer real_write;
static int waiting;
static unsigned reads, empty_reads;
// Retain the most recent transactions so late WEL failures are visible.
#define HISTORY 48
static char history[HISTORY][96];
static unsigned events, wren_count;
static void remember(const char *dir, const byte *data, int n)
{
    if (!flash_active || n <= 0) return;
    char *line = history[events++ % HISTORY];
    int pos = snprintf(line, 96, "%s %d:", dir, n);
    for (int i = 0; i < n && i < 8; ++i)
        pos += snprintf(line + pos, 96 - pos, " %02x", data[i]);
}

static void __attribute__((destructor)) dump_history(void)
{
    const char *path = getenv("OFL_TRACE_PATH");
    if (!path || !events) return;
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "WREN patterns: %u\n", wren_count);
    for (unsigned i = events > HISTORY ? events - HISTORY : 0; i < events; ++i)
        fprintf(f, "%u %s\n", i, history[i % HISTORY]);
    fclose(f);
}

// GW2A shifts all but the final byte in a byte transfer, then exits
// Shift-DR with bit commands. Wait only when the NEXT instruction begins,
// so CS has already been released. Never synthesize a status response.
static unsigned pending_ms, image_bytes;

static byte reverse_bits(byte x)
{
    x = (x >> 4) | (x << 4);
    x = ((x & 0xcc) >> 2) | ((x & 0x33) << 2);
    return ((x & 0xaa) >> 1) | ((x & 0x55) << 1);
}

// openFPGALoader v1.2.0 sectors_erase keeps a 4 KiB step but can
// switch back to D8 after the first tail sector. The last address byte
// travels separately. Only match the upper bytes of 4 KiB boundaries
// inside the final partial block of this zero-based image.
static int tail_erase(const byte *p, int n)
{
    if (!image_bytes || n != 6 || p[1] != 2 || p[2]) return 0;
    int lsb = p[0] == 0x19;
    if ((!lsb && p[0] != 0x11) || p[3] != (lsb ? 0x1b : 0xd8)) return 0;
    unsigned addr = lsb ? (reverse_bits(p[4]) << 16) | (reverse_bits(p[5]) << 8)
                        : (p[4] << 16) | (p[5] << 8);
    return !(addr & 4095) && addr > (image_bytes & ~65535u) && addr < image_bytes;
}

static unsigned flash_delay(const byte *p, int n)
{
    static const byte next_ir[] = {0x1b, 6, 0x16};
    if (n == 3 && !memcmp(p, next_ir, 3)) {
        unsigned ms = pending_ms;
        pending_ms = 0;
        return ms;
    }
    if (n < 6 || (p[0] != 0x19 && p[0] != 0x11) ||
        n != 4 + p[1] + 256 * p[2]) return 0;
    // SPI opcodes are reversed on the LSB-first MPSSE path.
    int lsb = p[0] == 0x19;
    if (n == 6 && p[3] == (lsb ? 0x1b : 0xd8)) pending_ms = image_bytes ? 750 : 2050;
    if (n == 6 && p[3] == (lsb ? 0x04 : 0x20)) pending_ms = 450;
    if (n >= 7 && n <= 262 && p[3] == (lsb ? 0x40 : 0x02)) pending_ms = 4;
    return 0;
}

static void pace_flash(const byte *p, int n)
{
    unsigned ms = flash_delay(p, n);
    if (!ms) return;
    if (ms > 4 || wren_count <= 24 || wren_count % 256 == 0)
        fprintf(stderr, "[Flash] WREN #%u: waiting %u ms before status poll\n",
                wren_count, ms);
    struct timespec t = {ms / 1000, (ms % 1000) * 1000000L};
    while (nanosleep(&t, &t) < 0 && errno == EINTR) {}
}

static int trace_write(void *ctx, const byte *p, int n)
{
    static unsigned writes;
    waiting = 0;
    // GW2A external flash access overrides --freq. This adapter uses a 12 MHz base.
    static const byte slow_clock[] = {0x86, 5, 0};
    if (n == 3 && p[0] == 0x86 && p[2] == 0 && p[1] < 5 && getenv("OFL_FLASH_1MHZ")) {
        fprintf(stderr, "[FTDI] Flash clock divisor %u -> 5 (1 MHz)\n", p[1]);
        p = slow_clock;
        flash_dev = NULL;
        flash_active = 1;
        const char *size = getenv("OFL_IMAGE_BYTES");
        if (size) {
            char *end;
            unsigned long bytes = strtoul(size, &end, 10);
            if (!*end && bytes && bytes <= 8388608) image_bytes = bytes;
        }
        fprintf(stderr, "[Flash] Split command gap: %u us\n", command_gap_us());
        reads = writes = 0;
    }
    // Only the 64 one-bits in the SPI reset prefix. MSB/LSB order is
    // identical for 0xff. Leave arbitrary Flash data and reads unchanged.
    static const byte reset_msb[] = {0x11,7,0,255,255,255,255,255,255,255,255};
    static const byte reset_lsb[] = {0x19,7,0,255,255,255,255,255,255,255,255};
    if (flash_active && n == sizeof reset_msb && !memcmp(p, reset_msb, n)) {
        fprintf(stderr, "[FTDI] Flash reset: 0x11 -> 0x19 (64 ones)\n");
        p = reset_lsb;
    }
    byte sector[6];
    if (flash_active && tail_erase(p, n)) {
        memcpy(sector, p, sizeof sector);
        sector[3] = p[0] == 0x19 ? 0x04 : 0x20;
        p = sector;
        fprintf(stderr, "[Flash] WREN #%u: tail erase D8 -> 20 (4 KiB)\n", wren_count);
    }
    if (flash_active && getenv("OFL_FLASH_PACE")) pace_flash(p, n);
    int trace = writes < (flash_active ? 96u : 16u);
    writes++;
    if (flash_active && writes % 10000 == 0)
        fprintf(stderr, "[FTDI] Flash traffic: %u writes, %u reads\n", writes, reads);
    empty_reads = 0;
    if (trace) {
        fprintf(stderr, "[FTDI] OUT %d bytes:", n);
        for (int i = 0; i < n && i < 16; ++i) fprintf(stderr, " %02x", p[i]);
        fputc('\n', stderr);
    }
    static const byte wren[] = {0x1b, 6, 0x60};
    if (flash_active && n == 3 && !memcmp(p, wren, 3)) {
        ++wren_count;
        events = 0;
        if (wren_count <= 24 || wren_count % 256 == 0)
            fprintf(stderr, "[Flash] WREN pattern #%u\n", wren_count);
    }
    // Freeze after the first few status polls, before repeated reads bury WREN.
    if (!wren_count || events < HISTORY) remember("OUT", p, n);
    int rc = real_write(ctx, p, n);
    if (trace || rc != n) fprintf(stderr, "[FTDI] write returned %d\n", rc);
    return rc;
}

int ftdi_read_data(void *ctx, byte *p, int n)
{
    typedef int (*reader)(void *, byte *, int);
    static reader receive;
    unsigned limit = flash_active ? 32 : 16;
    if (!receive) receive = (reader)dlsym(RTLD_NEXT, "ftdi_read_data");
    if (!receive) return -1;
    if (!waiting && reads < limit) fprintf(stderr, "[FTDI] IN requesting %d bytes\n", n);
    int rc = receive(ctx, p, n);
    if (!wren_count || events < HISTORY) remember("IN", p, rc);
    if (rc == 0 && !waiting && reads < limit)
        fprintf(stderr, "[FTDI] No payload yet\n");
    if (rc == 0 && flash_active && ++empty_reads % 10000 == 0)
        fprintf(stderr, "[FTDI] Waiting for %d bytes (%u empty reads)\n", n, empty_reads);
    if (rc) empty_reads = 0;
    waiting = rc == 0;
    if (rc && reads++ < limit) fprintf(stderr, "[FTDI] IN returned %d\n", rc);
    return rc;
}

int ftdi_write_data(void *ctx, const byte *p, int n)
{
    initializing = NULL;
    if (!real_write) real_write = (writer)dlsym(RTLD_NEXT, "ftdi_write_data");
    return real_write ? send_commands(trace_write, ctx, p, n, getenv("OFL_READ_DR") != NULL) : -1;
}
