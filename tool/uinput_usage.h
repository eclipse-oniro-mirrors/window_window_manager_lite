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

#ifndef GRAPHIC_LITE_UINPUT_USAGE_H
#define GRAPHIC_LITE_UINPUT_USAGE_H

#include <cstdint>
#include <cstdio>

// ENABLE_EVENT_INJECT comes from BUILD.gn: 1 only in targets that compile the
// event injection feature, undefined/0 everywhere else.
#if ENABLE_EVENT_INJECT
namespace OHOS {
// Key codes follow the ArkUI key code enum: 16 = KEY_VOLUME_UP, 17 = KEY_VOLUME_DOWN,
// 18 = KEY_POWER.
constexpr int32_t UINPUT_KEY_VOLUME_UP = 16;
constexpr int32_t UINPUT_KEY_VOLUME_DOWN = 17;
constexpr int32_t UINPUT_KEY_POWER = 18;

/*
 * Single source of the "uinput -h" text. It is shared by the in-process
 * command implementation (tool/uinput_command.cpp) and the /bin/uinput
 * client, which prints the help locally without contacting the server.
 * Kept short on purpose: it has to be readable on a serial console.
 */
constexpr char UINPUT_USAGE_HEAD[] =
    "usage: uinput -T -c x y | -T -m x1 y1 x2 y2 | -T -d x y -u x y\n"
    "       uinput -K -d keyId -u keyId\n"
    "       uinput -h\n"
    "  -T -c x y            click at (x, y)\n"
    "  -T -m x1 y1 x2 y2    swipe from (x1, y1) to (x2, y2)\n"
    "  -T -d x y -u x y     touch down then up at the same point\n";

constexpr char UINPUT_USAGE_TAIL[] =
    "  -h                   show this help\n"
    "note: one action per line; -u must follow -d with the same x y or keyId\n"
    "note: x y are display coordinates, out-of-range points are rejected first\n"
    "example: uinput -T -m 200 240 900 240\n";

inline void PrintUinputUsage()
{
    printf("%s", UINPUT_USAGE_HEAD);
    printf("  -K -d keyId -u keyId key down then up, keyId %d/%d/%d\n",
        UINPUT_KEY_VOLUME_UP, UINPUT_KEY_VOLUME_DOWN, UINPUT_KEY_POWER);
    printf("%s", UINPUT_USAGE_TAIL);
    fflush(stdout);
}
} // namespace OHOS
#endif // ENABLE_EVENT_INJECT
#endif // GRAPHIC_LITE_UINPUT_USAGE_H
