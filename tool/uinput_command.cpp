/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "uinput_command.h"

#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

#include "gfx_utils/graphic_log.h"
#include "gfx_utils/input_event_info.h"
#include "hals/hi_fbdev.h"
#include "input_manager_service.h"
#include "lite_wm_type.h"
#include "securec.h"
#include "uinput_usage.h"
#include "wms_command_ipc.h"

namespace OHOS {
namespace {
constexpr uint16_t INPUT_STATE_UP = 0;
constexpr uint16_t INPUT_STATE_DOWN = 1;
constexpr uint32_t INJECT_EVENT_INTERVAL_US = 30 * 1000;
constexpr int32_t SWIPE_STEP_NUM = 10;
// Key codes follow the ArkUI key code enum: 16 = KEY_VOLUME_UP, 17 = KEY_VOLUME_DOWN,
// 18 = KEY_POWER (see foundation/arkui/ace_engine/frameworks/core/event/key_code.h).
constexpr uint16_t KEY_VOLUME_UP = 16;
constexpr uint16_t KEY_VOLUME_DOWN = 17;
constexpr uint16_t KEY_POWER = 18;

constexpr int32_t MIN_ARGC = 2;
constexpr int32_t COORDS_PER_POINT = 2;
constexpr int32_t ARGS_POINT = 1 + COORDS_PER_POINT;
constexpr int32_t SWIPE_COORD_COUNT = 4;
constexpr int32_t ARGS_SWIPE = 1 + SWIPE_COORD_COUNT;
constexpr int32_t ARGS_KEY_ID = 1;
constexpr int32_t ARGS_KEY_POINT = 1 + ARGS_KEY_ID;

enum InputMode {
    MODE_NONE,
    MODE_TOUCH,
    MODE_KEY
};

// Mirrors the last "ok:"/"fail:" line printed by this command surface.
// The IMS service handles one command at a time, so a single buffer is
// enough; ResetCommandOutput() is called before every command line.
char g_commandOutput[WMS_COMMAND_OUTPUT_MAX_LEN + 1] = { 0 };

void PrintFail(const char* fmt, ...)
{
    char reason[160] = { 0 };
    va_list args;
    va_start(args, fmt);
    int ret = vsnprintf_s(reason, sizeof(reason), sizeof(reason) - 1, fmt, args);
    va_end(args);
    const char* msg = (ret < 0) ? "(reason unavailable)" : reason;
    printf("fail: %s (see: uinput -h)\n", msg);
    AppendCommandOutput("fail: ");
    AppendCommandOutput(msg);
    AppendCommandOutput(" (see: uinput -h)\n");
    fflush(stdout);
}

// Positive acknowledgement. Without it a command that produces no visible
// screen change (e.g. -K on a board without that physical key) is
// indistinguishable from a swallowed command. Printed only after every event
// of the action has been queued successfully.
// The bracketed tag is a fixed vocabulary (click / swipe / touch / key) taken
// from the command surface itself, so "grep '^ok: \[click\]'" selects one
// action, while the echoed command line stays usable for cross-checking
// against the user guide.
void PrintOk(const char* action, int32_t argc, const char* argv[])
{
    printf("ok: [%s]", action);
    AppendCommandOutput("ok: [");
    AppendCommandOutput(action);
    AppendCommandOutput("]");
    for (int32_t i = 0; i < argc; i++) {
        if (argv[i] != nullptr) {
            printf(" %s", argv[i]);
            AppendCommandOutput(" ");
            AppendCommandOutput(argv[i]);
        }
    }
    printf("\n");
    AppendCommandOutput("\n");
    fflush(stdout);
}

bool ParseInt(const char* str, int32_t& value)
{
    if ((str == nullptr) || (str[0] == '\0')) {
        return false;
    }
    char* end = nullptr;
    // strtol clamps to LONG_MAX/LONG_MIN and sets ERANGE on overflow. On ILP32
    // LONG_MAX == INT32_MAX, so without this check "99999999999" would pass as
    // 2147483647 and every later fail line would show a number the user never
    // typed. Rejecting it as unparsable is honest: the value has no int32 form.
    errno = 0;
    long parsed = strtol(str, &end, 10);
    if ((end == nullptr) || (*end != '\0') || (errno == ERANGE)) {
        return false;
    }
    if ((parsed < INT32_MIN) || (parsed > INT32_MAX)) {
        return false;
    }
    value = static_cast<int32_t>(parsed);
    return true;
}

bool ParseCoord(const char* strX, const char* strY, int32_t& x, int32_t& y)
{
    // Kept as int32_t on purpose: the range check below has to see the real
    // value, otherwise a coordinate beyond the screen would look like a syntax
    // error instead of "out of range". Values with no int32 form at all are
    // rejected earlier, by ParseInt.
    return ParseInt(strX, x) && ParseInt(strY, y);
}

bool IsValidKeyId(int32_t keyId)
{
    return (keyId == KEY_VOLUME_UP) || (keyId == KEY_VOLUME_DOWN) || (keyId == KEY_POWER);
}

// The hint is generated from the same constants as IsValidKeyId, so adding an
// accepted key cannot leave a stale "use 16/17/18" string behind.
void PrintKeyIdHint(int32_t keyId)
{
    PrintFail("keyId %d not supported, use %d/%d/%d", keyId,
        static_cast<int32_t>(KEY_VOLUME_UP), static_cast<int32_t>(KEY_VOLUME_DOWN),
        static_cast<int32_t>(KEY_POWER));
}

enum KeyIdParseResult {
    KEY_ID_OK,
    KEY_ID_MISSING,     // absent, not a number, or out of int32 range
    KEY_ID_UNSUPPORTED  // a number, but outside the whitelist
};

// Shared by "-K -d keyId", its matching "-u keyId" and a lone "-K -u keyId".
// Each call site keeps its own wording for the missing case, while the parse,
// the whitelist check and the hint live in exactly one place.
KeyIdParseResult ParseKeyIdArg(int32_t argc, const char* argv[], int32_t argIndex, int32_t& keyId)
{
    if ((argIndex >= argc) || (argv[argIndex] == nullptr)) {
        return KEY_ID_MISSING;
    }
    if (!ParseInt(argv[argIndex], keyId)) {
        return KEY_ID_MISSING;
    }
    return IsValidKeyId(keyId) ? KEY_ID_OK : KEY_ID_UNSUPPORTED;
}

// Usable display area. GetDevSurfaceData() already holds the post-rotation
// geometry: the panel is 480x960, the display HAL swaps it to 960x480 for
// LAYER_ROTATE_90, and LiteWM maps raw events into that same space. Do NOT
// swap again here, otherwise 960x480 would become 480x960 and every point with
// x >= 480 would be rejected. Both dimensions are read at runtime, so a
// different panel or rotation keeps working without touching this code.
bool GetScreenSize(int32_t& width, int32_t& height)
{
    LiteSurfaceData* data = GetDevSurfaceData();
    if (data == nullptr) {
        return false;
    }
    width = data->width;
    height = data->height;
    return (width > 0) && (height > 0);
}

// Reject any touch point outside the display area before anything is injected,
// so an out-of-range command can never leave a stuck DOWN on the screen.
bool CheckCoord(int32_t x, int32_t y)
{
    int32_t width = 0;
    int32_t height = 0;
    if (!GetScreenSize(width, height)) {
        PrintFail("display not ready");
        return false;
    }
    if ((x < 0) || (y < 0) || (x >= width) || (y >= height)) {
        PrintFail("coord (%d,%d) out of range, screen is %dx%d", x, y, width, height);
        return false;
    }
    return true;
}

enum ActionType {
    ACTION_NONE,
    ACTION_CLICK,
    ACTION_SWIPE,
    ACTION_TOUCH_PAIR,
    ACTION_KEY_PAIR
};

struct ParsedCommand {
    ActionType action = ACTION_NONE;
    // int32_t on purpose: the raw value must survive long enough for the range
    // check to report "out of range" instead of a bogus syntax error. The
    // narrowing to int16_t happens only after the range check passed.
    int32_t x1 = 0;
    int32_t y1 = 0;
    int32_t x2 = 0;
    int32_t y2 = 0;
    int32_t keyId = 0;
};

// Value layer: checked only after the whole command line is structurally valid,
// so "-d 9999 200" still reports the missing -u instead of the bad coordinate.
bool CheckCommandRange(const ParsedCommand& cmd)
{
    switch (cmd.action) {
        case ACTION_CLICK:
        case ACTION_TOUCH_PAIR:
            return CheckCoord(cmd.x1, cmd.y1);
        case ACTION_SWIPE:
            // Short circuit on the first offending point: the message carries
            // that point's coordinates, so the second one is easy to recheck.
            return CheckCoord(cmd.x1, cmd.y1) && CheckCoord(cmd.x2, cmd.y2);
        default:
            return true;
    }
}

// Validate the WHOLE command line before any event is injected. Exactly one action is allowed
// per command line, and the mode (-T / -K) is mandatory:
//   uinput -T -c x y
//   uinput -T -m x1 y1 x2 y2
//   uinput -T -d x y -u x y      the -u must directly follow its -d and carry the same point
//   uinput -K -d keyId -u keyId  keyId must be 16 / 17 / 18
// Anything else fails here, so an invalid command never touches the screen.

InputMode ParseMode(const char* first)
{
    if (strcmp(first, "-T") == 0) {
        return MODE_TOUCH;
    }
    if (strcmp(first, "-K") == 0) {
        return MODE_KEY;
    }
    if ((strcmp(first, "-d") == 0) || (strcmp(first, "-u") == 0) ||
        (strcmp(first, "-c") == 0) || (strcmp(first, "-m") == 0)) {
        PrintFail("%s needs -T or -K first", first);
    } else {
        PrintFail("unknown option '%s'", first);
    }
    return MODE_NONE;
}

bool ParseClick(int32_t argc, const char* argv[], int32_t& i, ParsedCommand& cmd)
{
    if ((i + COORDS_PER_POINT >= argc) ||
        !ParseCoord(argv[i + 1], argv[i + COORDS_PER_POINT], cmd.x1, cmd.y1)) {
        PrintFail("-c needs 2 coords");
        return false;
    }
    cmd.action = ACTION_CLICK;
    i += ARGS_POINT;
    return true;
}

bool ParseSwipe(int32_t argc, const char* argv[], int32_t& i, ParsedCommand& cmd)
{
    const int32_t secondIdx = i + 1 + COORDS_PER_POINT;
    if ((secondIdx + 1 >= argc) ||
        !ParseCoord(argv[i + 1], argv[i + COORDS_PER_POINT], cmd.x1, cmd.y1) ||
        !ParseCoord(argv[secondIdx], argv[secondIdx + 1], cmd.x2, cmd.y2)) {
        PrintFail("-m needs 4 coords");
        return false;
    }
    cmd.action = ACTION_SWIPE;
    i += ARGS_SWIPE;
    return true;
}

bool ParseTouchPair(int32_t argc, const char* argv[], int32_t& i, ParsedCommand& cmd)
{
    int32_t x = 0;
    int32_t y = 0;
    if ((i + COORDS_PER_POINT >= argc) ||
        !ParseCoord(argv[i + 1], argv[i + COORDS_PER_POINT], x, y)) {
        PrintFail("-d needs 2 coords");
        return false;
    }
    int32_t up = i + ARGS_POINT;
    if ((up >= argc) || (strcmp(argv[up], "-u") != 0)) {
        PrintFail("-d (%d,%d) without matching -u", x, y);
        return false;
    }
    int32_t upX = 0;
    int32_t upY = 0;
    if ((up + COORDS_PER_POINT >= argc) ||
        !ParseCoord(argv[up + 1], argv[up + COORDS_PER_POINT], upX, upY)) {
        PrintFail("-d (%d,%d) without matching -u", x, y);
        return false;
    }
    if ((upX != x) || (upY != y)) {
        PrintFail("-u (%d,%d) does not match -d (%d,%d)", upX, upY, x, y);
        return false;
    }
    cmd.x1 = x;
    cmd.y1 = y;
    cmd.action = ACTION_TOUCH_PAIR;
    i = up + ARGS_POINT;
    return true;
}

bool ParseKeyPair(int32_t argc, const char* argv[], int32_t& i, ParsedCommand& cmd)
{
    int32_t keyId = 0;
    KeyIdParseResult keyResult = ParseKeyIdArg(argc, argv, i + 1, keyId);
    if (keyResult == KEY_ID_UNSUPPORTED) {
        PrintKeyIdHint(keyId);
        return false;
    }
    if (keyResult != KEY_ID_OK) {
        PrintFail("-K -d needs 1 keyId");
        return false;
    }
    int32_t up = i + ARGS_KEY_POINT;
    if ((up >= argc) || (strcmp(argv[up], "-u") != 0)) {
        PrintFail("-K -d %d without matching -u %d", keyId, keyId);
        return false;
    }
    int32_t upKeyId = 0;
    KeyIdParseResult upResult = ParseKeyIdArg(argc, argv, up + 1, upKeyId);
    if (upResult == KEY_ID_UNSUPPORTED) {
        PrintKeyIdHint(upKeyId);
        return false;
    }
    if (upResult != KEY_ID_OK) {
        PrintFail("-K -d %d without matching -u %d", keyId, keyId);
        return false;
    }
    if (upKeyId != keyId) {
        PrintFail("-K -u %d does not match -d %d", upKeyId, keyId);
        return false;
    }
    cmd.keyId = keyId;
    cmd.action = ACTION_KEY_PAIR;
    i = up + ARGS_KEY_POINT;
    return true;
}

bool ParseLoneUp(int32_t argc, const char* argv[], int32_t i, InputMode mode)
{
    if (mode == MODE_TOUCH) {
        int32_t upX = 0;
        int32_t upY = 0;
        if ((i + COORDS_PER_POINT >= argc) ||
            !ParseCoord(argv[i + 1], argv[i + COORDS_PER_POINT], upX, upY)) {
            PrintFail("-u needs 2 coords");
            return false;
        }
        PrintFail("-u (%d,%d) without -d", upX, upY);
        return false;
    }
    int32_t keyId = 0;
    KeyIdParseResult keyResult = ParseKeyIdArg(argc, argv, i + 1, keyId);
    if (keyResult == KEY_ID_UNSUPPORTED) {
        PrintKeyIdHint(keyId);
        return false;
    }
    if (keyResult != KEY_ID_OK) {
        PrintFail("-K -u needs 1 keyId");
        return false;
    }
    PrintFail("-K -u %d without -d", keyId);
    return false;
}

bool ParseCommandLine(int32_t argc, const char* argv[], ParsedCommand& cmd)
{
    if ((argc < MIN_ARGC) || (argv[1] == nullptr)) {
        PrintFail("nothing to inject");
        return false;
    }
    InputMode mode = ParseMode(argv[1]);
    if (mode == MODE_NONE) {
        return false;
    }
    int32_t i = MIN_ARGC;
    if (i >= argc) {
        PrintFail("nothing to inject");
        return false;
    }
    const char* arg = argv[i];
    // -c / -m are touch-only: one check covers both, the message keeps the
    // offending option so the console output stays unchanged.
    if ((mode != MODE_TOUCH) && ((strcmp(arg, "-c") == 0) || (strcmp(arg, "-m") == 0))) {
        PrintFail("%s needs -T first", arg);
        return false;
    }
    if (strcmp(arg, "-c") == 0) {
        if (!ParseClick(argc, argv, i, cmd)) {
            return false;
        }
    } else if (strcmp(arg, "-m") == 0) {
        if (!ParseSwipe(argc, argv, i, cmd)) {
            return false;
        }
    } else if (strcmp(arg, "-d") == 0) {
        bool ok = (mode == MODE_TOUCH) ? ParseTouchPair(argc, argv, i, cmd)
                                      : ParseKeyPair(argc, argv, i, cmd);
        if (!ok) {
            return false;
        }
    } else if (strcmp(arg, "-u") == 0) {
        return ParseLoneUp(argc, argv, i, mode);
    } else {
        PrintFail("unknown option '%s'", arg);
        return false;
    }
    if (i != argc) {
        PrintFail("only one action per command, unexpected '%s'", argv[i]);
        return false;
    }
    // Structure is fully valid: only now check the coordinate values.
    return CheckCommandRange(cmd);
}

void AdjustCoordForRotate(int16_t& x, int16_t& y)
{
    if (GetLayerRotateType() != LAYER_ROTATE_90) {
        return;
    }
    LiteSurfaceData* data = GetDevSurfaceData();
    if (data == nullptr) {
        return;
    }
    // Inverse transform of LiteWM::OnRawEvent: display (x, y) -> panel (height - y, x)
    int16_t panelX = static_cast<int16_t>(data->height - y);
    int16_t panelY = x;
    x = panelX;
    y = panelY;
}

bool InjectTouch(int16_t x, int16_t y, uint16_t state)
{
    AdjustCoordForRotate(x, y);
    RawEvent event = {};
    event.type = InputDevType::INDEV_TYPE_TOUCH;
    event.x = x;
    event.y = y;
    event.state = state;
    return InputManagerService::InjectEvent(event);
}

bool InjectKey(uint16_t keyId, uint16_t state)
{
    RawEvent event = {};
    event.type = InputDevType::INDEV_TYPE_KEY;
    event.keyId = keyId;
    event.state = state;
    return InputManagerService::InjectEvent(event);
}

void InjectEventInterval()
{
    usleep(INJECT_EVENT_INTERVAL_US);
}

// Failure after a successful DOWN cannot be repaired here: InjectEvent rejects
// only an invalid event (never built by this file) or runs while the distributor
// thread is gone, and a compensating UP would hit the very same check. Same
// reasoning applies to InjectKeyClick and InjectSwipe below.
bool InjectClick(int16_t x, int16_t y)
{
    if (!InjectTouch(x, y, INPUT_STATE_DOWN)) {
        return false;
    }
    InjectEventInterval();
    return InjectTouch(x, y, INPUT_STATE_UP);
}

bool InjectKeyClick(uint16_t keyId)
{
    if (!InjectKey(keyId, INPUT_STATE_DOWN)) {
        return false;
    }
    InjectEventInterval();
    return InjectKey(keyId, INPUT_STATE_UP);
}

bool InjectSwipe(int16_t x1, int16_t y1, int16_t x2, int16_t y2)
{
    if (!InjectTouch(x1, y1, INPUT_STATE_DOWN)) {
        return false;
    }
    for (int32_t i = 1; i <= SWIPE_STEP_NUM; i++) {
        InjectEventInterval();
        int32_t x = x1 + static_cast<int32_t>(x2 - x1) * i / SWIPE_STEP_NUM;
        int32_t y = y1 + static_cast<int32_t>(y2 - y1) * i / SWIPE_STEP_NUM;
        if (!InjectTouch(static_cast<int16_t>(x), static_cast<int16_t>(y), INPUT_STATE_DOWN)) {
            return false;
        }
    }
    InjectEventInterval();
    return InjectTouch(x2, y2, INPUT_STATE_UP);
}
} // namespace

void ResetCommandOutput()
{
    g_commandOutput[0] = '\0';
}

void AppendCommandOutput(const char* text)
{
    if (text == nullptr) {
        return;
    }
    size_t used = strlen(g_commandOutput);
    while ((*text != '\0') && (used < WMS_COMMAND_OUTPUT_MAX_LEN)) {
        g_commandOutput[used++] = *text++;
    }
    g_commandOutput[used] = '\0';
}

const char* GetCommandOutput()
{
    return g_commandOutput;
}

int32_t RunUinputCommand(int32_t argc, const char* argv[])
{
    if ((argc >= MIN_ARGC) && (argv[1] != nullptr) && (strcmp(argv[1], "-h") == 0)) {
        PrintUinputUsage();
        return 0;
    }
    ParsedCommand cmd;
    if (!ParseCommandLine(argc, argv, cmd)) {
        return -1;
    }
    bool injected = false;
    const char* action = "";
    switch (cmd.action) {
        case ACTION_CLICK:
            action = "click";
            injected = InjectClick(static_cast<int16_t>(cmd.x1), static_cast<int16_t>(cmd.y1));
            break;
        case ACTION_TOUCH_PAIR:
            action = "touch";
            injected = InjectClick(static_cast<int16_t>(cmd.x1), static_cast<int16_t>(cmd.y1));
            break;
        case ACTION_SWIPE:
            action = "swipe";
            injected = InjectSwipe(static_cast<int16_t>(cmd.x1), static_cast<int16_t>(cmd.y1),
                static_cast<int16_t>(cmd.x2), static_cast<int16_t>(cmd.y2));
            break;
        case ACTION_KEY_PAIR:
            action = "key";
            injected = InjectKeyClick(static_cast<uint16_t>(cmd.keyId));
            break;
        default:
            break;
    }
    if (!injected) {
        PrintFail("inject failed (invalid event or wms not ready)");
        return -1;
    }
    PrintOk(action, argc, argv);
    return 0;
}
} // namespace OHOS
