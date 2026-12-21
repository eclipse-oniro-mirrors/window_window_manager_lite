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

#ifndef GRAPHIC_LITE_UINPUT_COMMAND_H
#define GRAPHIC_LITE_UINPUT_COMMAND_H

#include <cstdint>

// ENABLE_EVENT_INJECT comes from BUILD.gn: 1 only in targets that compile the
// event injection feature, undefined/0 everywhere else.
#if ENABLE_EVENT_INJECT
namespace OHOS {
/**
 * @brief Inject input events as the uinput command line.
 *
 * Command syntax:
 *   uinput -T -c x y            click at (x, y)
 *   uinput -T -m x1 y1 x2 y2    swipe from (x1, y1) to (x2, y2)
 *   uinput -T -d x y -u x y     touch down then up at one point
 *   uinput -K -d keyId -u keyId key down then up (keyId 16 / 17 / 18)
 *   uinput -h                   print the full usage
 *
 * Rules:
 *   - Exactly one action is allowed per command line.
 *   - -d and -u must be in the same command line, -u directly after its -d, with the same
 *     payload (x y for -T, keyId for -K). A lone -d is rejected BEFORE any event is injected,
 *     so a stuck touch or key state is never left behind.
 *   - -K only accepts keyId 16 (VOLUME_UP), 17 (VOLUME_DOWN), 18 (POWER).
 *   - x y are display coordinates. A point outside the current display area is rejected
 *     before injection: fail: coord (x,y) out of range, screen is WxH.
 *
 * @param argc argument count including the command name in argv[0]
 * @param argv argument list, argv[0] must be "uinput"
 * @return 0 on success or when printing help, -1 on failure (a one-line "fail: ..." is printed)
 */
int32_t RunUinputCommand(int32_t argc, const char* argv[]);

/* ---- result capture for the IPC caller (see wms_command_ipc.h) ---- */

/**
 * @brief Clear the captured output. Called once before every command line
 *        by the IMS service, so one line cannot leak into the next one.
 */
void ResetCommandOutput();

/**
 * @brief Mirror one piece of the line the command surface just printed.
 *        Overflow is truncated at WMS_COMMAND_OUTPUT_MAX_LEN; normal
 *        ok:/fail: lines are far below that limit.
 */
void AppendCommandOutput(const char* text);

/** @brief The captured line, never nullptr, always '\0' terminated. */
const char* GetCommandOutput();
} // namespace OHOS
#endif // ENABLE_EVENT_INJECT
#endif // GRAPHIC_LITE_UINPUT_COMMAND_H
