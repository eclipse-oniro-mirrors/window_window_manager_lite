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

#include "command_runner.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "gfx_utils/graphic_log.h"
#include "securec.h"
#include "uinput_command.h"

namespace OHOS {
namespace {
constexpr uint32_t COMMAND_MAX_ARGC = 16;

// Runner-level failures use the same "fail:" prefix as the uinput command,
// otherwise a typo in the command name would print neither "ok:" nor "fail:"
// and a caller watching those two prefixes would treat it as swallowed.
void PrintRunnerFail(const char* fmt, ...)
{
    char reason[160] = { 0 };
    va_list args;
    va_start(args, fmt);
    int ret = vsnprintf_s(reason, sizeof(reason), sizeof(reason) - 1, fmt, args);
    va_end(args);
    const char* msg = (ret < 0) ? "(reason unavailable)" : reason;
    printf("fail: %s\n", msg);
    AppendCommandOutput("fail: ");
    AppendCommandOutput(msg);
    AppendCommandOutput("\n");
    fflush(stdout);
}
} // namespace

int32_t RunCommandLine(char* line)
{
    if (line == nullptr) {
        return -1;
    }
    GRAPHIC_LOGI("process command: %s", line);
    const char* argv[COMMAND_MAX_ARGC];
    uint32_t argc = 0;
    char* savePtr = nullptr;
    char* token = strtok_r(line, " \t", &savePtr);
    while ((token != nullptr) && (argc < COMMAND_MAX_ARGC)) {
        argv[argc++] = token;
        token = strtok_r(nullptr, " \t", &savePtr);
    }
    if (argc == 0) {
        return 0;
    }
    // Tokenizing stopped because the array was full, so the tail of the line
    // was dropped. Refuse it instead of running a silently truncated command.
    if (token != nullptr) {
        PrintRunnerFail("too many arguments (max %u)", COMMAND_MAX_ARGC);
        return -1;
    }
    // Only the uinput command surface is exposed over IPC.
    if (strcmp(argv[0], "uinput") != 0) {
        PrintRunnerFail("unsupported command '%s' (supported: uinput)", argv[0]);
        return -1;
    }
    return (RunUinputCommand(static_cast<int32_t>(argc), argv) == 0) ? 0 : -1;
}
} // namespace OHOS
