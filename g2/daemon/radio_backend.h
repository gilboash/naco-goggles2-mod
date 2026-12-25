/* radio_backend — swappable radio layer for the NACO analog daemon.
 *
 * The decoder (decoder/g3_analog.h) and the canvas/IPC contract are radio-
 * agnostic. Everything radio-specific (USB transport, the odji_req/odji_rsp
 * protocol, the CMD_* opcodes, tune/gain, the capture ring) lives behind this
 * vtable. G3 Sparrow2 is one implementation (backend_sparrow2.c, the reference,
 * transcribed from goggles/daemon/s2_sdr_daemon.c); G2 Pigeon is another
 * (backend_pigeon.c, still a stub).
 *
 * Design rules:
 *  - Receive-only. No backend exposes a transmit/PA path.
 *  - A backend hands the daemon sample data in ONE of two shapes, matching the
 *    decoder's two inputs:
 *      read_iq : raw 8-byte I/Q pairs  -> g3_analog_process_tail / _process
 *      read_fm : int8 FM (127 = pi)    -> g3_analog_process_fm / g3_live_strip
 *    A backend that cannot provide one sets that function pointer to NULL.
 *  - Antenna and flags are ARGUMENTS, not hidden state. The daemon owns the
 *    current antenna (cur_ant) and passes it on every capture, exactly as the
 *    G3 daemon does. The backend never remembers it.
 *  - The daemon core owns live-stream state. The G3 transport closes an active
 *    live stream inside every command (s2_cmd -> live_close); a backend does
 *    not, so the daemon must end any live stream before calling a backend.
 *  - sample_rate_hz lets the daemon resample to the decoder's native 15.36 MS/s
 *    at the seam, so the decoder's line-length constants never change.
 *
 * MIT (matches the G3 daemon's original license). The decoder it feeds is
 * GPL-3.0; keep the decoder in its own translation units.
 */
#ifndef RADIO_BACKEND_H
#define RADIO_BACKEND_H
#include <stdint.h>

/* Antenna as the daemon holds it (cur_ant): 2 = ANT2, 3 = ANT3, 4 = four
 * combined in software. Each backend maps these to its own antenna mask. */

/* Result of one capture request. bytes is how many were written to the caller's
 * buffer. abs_pos is the position of the first sample on the backend's sample
 * time line (used by the live decoder to place strips; 0 if the backend does
 * not track it). gap = 1 if the backend knows this window has a hole. */
typedef struct {
    uint32_t bytes;
    double   abs_pos;
    int      gap;
    int      std_hint;   /* 0 unknown, 1 NTSC, 2 PAL; 0 if the backend can't tell */
} rb_capture_t;

typedef struct radio_backend {
    const char *name;            /* "sparrow2", "pigeon" */
    uint32_t sample_rate_hz;     /* 15360000 on Sparrow2; set to the real Pigeon rate */

    /* Open the transport and claim the interface. Returns a backend handle
     * (>= 0) or < 0 on error. All other calls take this handle. */
    int  (*open)(void);

    /* Tune to a 5.8 GHz channel centre (MHz). Receive-only. */
    int  (*tune)(int h, uint32_t mhz);

    /* RX-only, volatile gain. Convention from the G3 daemon: lower = less gain,
     * 12 = stock default, 255 = restore. A backend documents its own range. */
    int  (*set_gain)(int h, uint32_t gain);

    /* Raw I/Q path (option A): fill dst with up to max 8-byte pairs for antenna
     * ant. NULL if the backend has no host-readable I/Q buffer. */
    int  (*read_iq)(int h, uint32_t ant, uint8_t *dst, uint32_t max, rb_capture_t *out);

    /* Radio-FM path (option B): fill dst with int8 FM samples (127 = pi rad/sample)
     * for antenna ant. flags is backend-specific (Sparrow2: 8 keep running,
     * 4|8 overlapped send). NULL if the backend provides no FM hook. */
    int  (*read_fm)(int h, uint32_t ant, uint32_t flags, int8_t *dst, uint32_t max, rb_capture_t *out);

    /* Continuous-RX mode (0 stock, 1 hold slot, 2 slot-switch ok), mirrored from
     * the G3 CMD_CONT_RX. NULL if unsupported. */
    int  (*set_cont_rx)(int h, uint32_t mode);

    /* Restore the radio to stock digital mode and release. Must leave the device
     * exactly as found (receive-only, volatile). */
    void (*close)(int h);
} radio_backend_t;

/* Each backend exposes one of these. */
extern const radio_backend_t backend_sparrow2;   /* backend_sparrow2.c (G3 reference) */
extern const radio_backend_t backend_pigeon;
extern const radio_backend_t backend_replay;      /* backend_replay.c (host-only file replay) */      /* backend_pigeon.c  (G2; stub) */

#endif /* RADIO_BACKEND_H */
