// The SDK functions FAST Fusion imports and the base engine (Mario Kart World's imports) does not replace. Unreplaced,
// each opens a console service (svc 0x1f, IPC), which a host process does not have. Call sites are main+offset of v0.
#include <string.h>

#include "achievements.h"
#include "cfg.h"
#include "host.h"
#include "ov.h"

static void ov_nothing(Cpu *c) { (void)c; }
static void ov_ok(Cpu *c) { ret_x(c, 0); }

// ---- nn::hid: one controller of one kind per player, so the Joy-Con pairing calls have nothing to change
// Result GetNpadControllerColor(NpadControllerColor *, const NpadIdType &): no colours (the game then uses its own)
static void ov_no_color(Cpu *c) { ret_x(c, 202u | (604u << 9)); }   // module 202 (hid); any error takes main+0x110e38
HOST_OVERRIDE("_ZN2nn3hid29SetNpadHandheldActivationModeENS0_26NpadHandheldActivationModeE", ov_nothing);
HOST_OVERRIDE("_ZN2nn3hid30SetNpadJoyAssignmentModeSingleERKj", ov_nothing);
HOST_OVERRIDE("_ZN2nn3hid28SetNpadJoyAssignmentModeDualERKj", ov_nothing);
HOST_OVERRIDE("_ZN2nn3hid21StartLrAssignmentModeEv", ov_nothing);
HOST_OVERRIDE("_ZN2nn3hid20StopLrAssignmentModeEv", ov_nothing);
HOST_OVERRIDE("_ZN2nn3hid23MergeSingleJoyAsDualJoyERKjS2_", ov_ok);
HOST_OVERRIDE("_ZN2nn3hid25SetGyroscopeZeroDriftModeERKNS0_19SixAxisSensorHandleERKNS0_22GyroscopeZeroDriftModeE", ov_nothing);
HOST_OVERRIDE("_ZN2nn3hid22GetNpadControllerColorEPNS0_19NpadControllerColorERKj", ov_no_color);

// ---- nn::oe and nn::vi
// bool TryPopNotificationMessage(unsigned *out) (main+0x10ef78, once a frame)
static void ov_try_pop(Cpu *c) {
    uint32_t *out = arg_p(c, 0), m;
    int got = oe_try_pop_message(&m);
    if (got && out) *out = m;
    ret_x(c, (uint64_t)got);
}
// What the console's screen or TV takes, in lines: the Resolution setting, else the mode's own. The game renders for it
// (main+0x11fde4 crops its picture to the smaller of this and the buffer maximum below).
static int display_lines(void) {
    const char *v = cfg_value("FZFR_RESOLUTION");
    int lines = atoi(v);   // "original": 0
    return lines >= 360 && lines <= 2160 ? lines : ov_handheld() ? 1080 : 2160;
}
// void GetDefaultDisplayResolution(int *width, int *height) (main+0x11fa18): what a TV gives a docked console, or the
// console's own screen
static void ov_display_resolution(Cpu *c) {
    int32_t *w = arg_p(c, 0), *h = arg_p(c, 1);
    int lines = display_lines();
    if (w) *w = lines * 16 / 9;
    if (h) *h = lines;
    rt_log("oe: display resolution told to the game: %dx%d", lines * 16 / 9, lines);
}
// void GetDefaultDisplayResolutionChangeEvent(os::SystemEvent *): an event that never fires
static void ov_display_event(Cpu *c) {
    uint64_t ev = arg_x(c, 0);
    if (ev) kern_bind_system_event(c, ev, 1);
}
// Result QueryDisplayBufferMaxResolution(BufferMaxResolution *, const Display *) (main+0x11fa3c, 0x121210): 0 is 720
// lines, 1 1080, 2 1440, above it no limit of its own (the game's use of it at main+0x11fe38)
static void ov_buffer_max(Cpu *c) {
    int32_t *m = arg_p(c, 0);
    int lines = display_lines();
    if (m) *m = lines <= 720 ? 0 : lines <= 1080 ? 1 : lines <= 1440 ? 2 : 3;
    ret_x(c, 0);
}
// Result QueryDisplayCurrentRefreshRate(RefreshRate *, const Display *): hertz (main+0x120d30 compares it with 120)
static void ov_refresh_rate(Cpu *c) {
    int32_t *hz = arg_p(c, 0);
    if (hz) *hz = 60;
    ret_x(c, 0);
}
HOST_OVERRIDE("_ZN2nn2oe25TryPopNotificationMessageEPj", ov_try_pop);
HOST_OVERRIDE("_ZN2nn2oe27GetDefaultDisplayResolutionEPiS1_", ov_display_resolution);
HOST_OVERRIDE("_ZN2nn2oe38GetDefaultDisplayResolutionChangeEventEPNS_2os11SystemEventE", ov_display_event);
HOST_OVERRIDE("_ZN2nn2vi31QueryDisplayBufferMaxResolutionEPNS0_19BufferMaxResolutionEPKNS0_7DisplayE", ov_buffer_max);
HOST_OVERRIDE("_ZN2nn2vi30QueryDisplayCurrentRefreshRateEPNS0_11RefreshRateEPKNS0_7DisplayE", ov_refresh_rate);
HOST_OVERRIDE("_ZN2nn2vi12DestroyLayerEPNS0_5LayerE", ov_nothing);
HOST_OVERRIDE("_ZN2nn2vi12CloseDisplayEPNS0_7DisplayE", ov_nothing);
HOST_OVERRIDE("_ZN2nn2vi8FinalizeEv", ov_nothing);

// ---- nn::account, nn::album, nn::audio, nn::err
// Result GetUserCount(int *out): the one local user
static void ov_user_count(Cpu *c) {
    int32_t *n = arg_p(c, 0);
    if (n) *n = 1;
    ret_x(c, 0);
}
// LoadProfileImage(size_t *size, void *, size_t, const Uid &). The race results screen
// aborts at main+0x112680 on any error. Supply a neutral 256x256 JPEG for the local account.
static void ov_profile_image(Cpu *c) {
    uint64_t *size = arg_p(c, 0);
    uint8_t *dst = arg_p(c, 1);
    // Baseline 4:2:0, one quantization table and two one-symbol Huffman tables.
    // Each 16x16 tile has six blocks, each encoded by two zero bits (DC delta 0, end of block).
    static const uint8_t start[] = {0xff, 0xd8, 0xff, 0xdb, 0, 67, 0};
    static const uint8_t frame[] = {
        0xff, 0xc0, 0, 17, 8, 1, 0, 1, 0, 3, 1, 0x22, 0, 2, 0x11, 0, 3, 0x11, 0,
        0xff, 0xc4, 0, 38, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0x10, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0xff, 0xda, 0, 12, 3, 1, 0, 2, 0, 3, 0, 0, 63, 0,
    };
    enum { scan = 16 * 16 * 6 * 2 / 8, bytes = sizeof start + 64 + sizeof frame + scan + 2 };
    if (size) *size = 0;
    if (!size || !dst || arg_x(c, 2) < bytes) { ret_x(c, 124u | (100u << 9)); return; }
    memcpy(dst, start, sizeof start);
    memset(dst + sizeof start, 1, 64);
    memcpy(dst + sizeof start + 64, frame, sizeof frame);
    memset(dst + bytes - scan - 2, 0, scan);
    dst[bytes - 2] = 0xff;
    dst[bytes - 1] = 0xd9;
    *size = bytes;
    ret_x(c, 0);
}
// void err::ShowError(ErrorCode): {u32 category, u32 number} in one register
static void ov_show_error_code(Cpu *c) {
    uint64_t e = arg_x(c, 0);
    rt_log("err: game error dialog %04u-%04u (error code)", (uint32_t)e, (uint32_t)(e >> 32));
}
HOST_OVERRIDE("_ZN2nn7account12GetUserCountEPi", ov_user_count);
HOST_OVERRIDE("_ZN2nn7account16LoadProfileImageEPmPvmRKNS0_3UidE", ov_profile_image);
static void ov_photo(Cpu *c) {
    achievements_photo();   // Photo Mode's shutter, independent of the runtime's screen capture keys
    ov_ok(c);
}
HOST_OVERRIDE("_ZN2nn5album21SaveCurrentScreenshotENS0_17AlbumReportOptionE", ov_photo);
HOST_OVERRIDE("_ZN2nn5audio40SetDeviceOutputVolumeAutoTuneModeEnabledEb", ov_nothing);
HOST_OVERRIDE("_ZN2nn3err9ShowErrorENS0_9ErrorCodeE", ov_show_error_code);

// ---- online services: not available. nn::ssl (module 123) and the friends' profiles (module 121) fail, as without a
// network; GameShare (nn::streamplay) fails to initialize, and the game shows its error and goes back (main+0xd6fa0).
static void ov_unavailable_ssl(Cpu *c) { ret_x(c, 123u | (1u << 9)); }
static void ov_unavailable_friends(Cpu *c) { ret_x(c, 121u | (1u << 9)); }
HOST_OVERRIDE("_ZN2nn3ssl7Context6CreateENS1_10SslVersionE", ov_unavailable_ssl);
HOST_OVERRIDE("_ZN2nn3ssl7Context15ImportClientPkiEPmPKcS4_jj", ov_unavailable_ssl);
HOST_OVERRIDE("_ZN2nn3ssl7Context15ImportServerPkiEPmPKcjNS0_17CertificateFormatE", ov_unavailable_ssl);
HOST_OVERRIDE("_ZN2nn3ssl7Context9ImportCrlEPmPKcj", ov_unavailable_ssl);
HOST_OVERRIDE("_ZN2nn7friends14GetProfileListEPNS0_12AsyncContextEPNS0_7ProfileEPKNS_7account23NetworkServiceAccountIdEi",
              ov_unavailable_friends);
HOST_OVERRIDE("_ZN2nn7friends14GetProfileListEPNS0_12AsyncContextEPNS0_7ProfileERKNS_7account3UidEPKNS5_23"
              "NetworkServiceAccountIdEi", ov_unavailable_friends);

#define STREAMPLAY_R_UNAVAILABLE (203u | (1u << 9))   // module 203 is a hypothesis; the game only tests for zero
static void ov_streamplay_unavailable(Cpu *c) { ret_x(c, STREAMPLAY_R_UNAVAILABLE); }
// size_t GetRequiredMemorySize(StreamPlayType, StreamingMode, int): the game allocates it and aborts on null
static void ov_streamplay_memory(Cpu *c) { ret_x(c, 0x1000); }
// void GetConnectionState(ConnectionState *): {u32 flags, Result}: nobody connected
static void ov_streamplay_state(Cpu *c) {
    void *out = arg_p(c, 0);
    if (out) memset(out, 0, 8);
}
static void ov_zero(Cpu *c) { ret_x(c, 0); }   // no pad states, no pad styles, no window
HOST_OVERRIDE("_ZN2nn10streamplay21GetRequiredMemorySizeENS0_14StreamPlayTypeENS0_13StreamingModeEi", ov_streamplay_memory);
HOST_OVERRIDE("_ZN2nn10streamplay10InitializeENS0_14StreamPlayTypeENS0_13StreamingModeEPvm", ov_streamplay_unavailable);
HOST_OVERRIDE("_ZN2nn10streamplay18GetConnectionStateEPNS0_15ConnectionStateE", ov_streamplay_state);
HOST_OVERRIDE("_ZN2nn10streamplay31OpenSessionWithMatchmakeSupportEPNS0_11SessionInfoERKNS0_15MatchmakeConfigE",
              ov_streamplay_unavailable);
HOST_OVERRIDE("_ZN2nn10streamplay24CreateIndividualDisplaysEi", ov_streamplay_unavailable);
HOST_OVERRIDE("_ZN2nn10streamplay14StartStreamingEv", ov_streamplay_unavailable);
HOST_OVERRIDE("_ZN2nn10streamplay16GetGuestNicknameEPNS_7account8NicknameENS0_7GuestIdE", ov_streamplay_unavailable);
HOST_OVERRIDE("_ZN2nn10streamplay20GetGuestProfileImageEPmPvmNS0_7GuestIdE", ov_streamplay_unavailable);
HOST_OVERRIDE("_ZN2nn10streamplay13GetGuestNsaIdEPNS_7account23NetworkServiceAccountIdENS0_7GuestIdE", ov_streamplay_unavailable);
HOST_OVERRIDE("_ZN2nn10streamplay21WriteGuestAudioStreamENS0_7GuestIdEPKvi", ov_streamplay_unavailable);
HOST_OVERRIDE("_ZN2nn10streamplay21GetNativeWindowHandleENS0_7GuestIdE", ov_zero);
HOST_OVERRIDE("_ZN2nn10streamplay19GetGuestPadStyleSetERKNS0_10GuestPadIdE", ov_zero);
#define GUEST_PADS(state) "_ZN2nn10streamplay17GetGuestPadStatesEPNS0_13GuestPadStateINS_3hid" state "EEEiRKNS0_10GuestPadIdE"
HOST_OVERRIDE(GUEST_PADS("16NpadFullKeyState"), ov_zero);
HOST_OVERRIDE(GUEST_PADS("16NpadJoyDualState"), ov_zero);
HOST_OVERRIDE(GUEST_PADS("17NpadHandheldState"), ov_zero);
HOST_OVERRIDE(GUEST_PADS("16NpadJoyLeftState"), ov_zero);
HOST_OVERRIDE(GUEST_PADS("17NpadJoyRightState"), ov_zero);
HOST_OVERRIDE("_ZN2nn10streamplay29SetSupportedGuestNpadStyleSetENS_4util10BitFlagSetILi32ENS_3hid12NpadStyleTagEEE", ov_nothing);
HOST_OVERRIDE("_ZN2nn10streamplay23SetGuestNpadJoyHoldTypeENS_3hid15NpadJoyHoldTypeE", ov_nothing);
HOST_OVERRIDE("_ZN2nn10streamplay25DestroyIndividualDisplaysEv", ov_nothing);
HOST_OVERRIDE("_ZN2nn10streamplay12CloseSessionEv", ov_nothing);
HOST_OVERRIDE("_ZN2nn10streamplay8FinalizeEv", ov_nothing);
