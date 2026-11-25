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

#ifndef GRAPHIC_LITE_COMMAND_RUNNER_H
#define GRAPHIC_LITE_COMMAND_RUNNER_H

#include <cstdint>

// ENABLE_EVENT_INJECT comes from BUILD.gn: 1 only in targets that compile the
// event injection feature, undefined/0 everywhere else.
#if ENABLE_EVENT_INJECT
namespace OHOS {
/**
 * @brief Split and run one command line inside the wms server process.
 *        This is the command entry used by the LITEIMS_EXEC_COMMAND branch
 *        of the IMS IPC service.
 *
 * Only "uinput ..." is accepted; any other command name is reported as
 * unsupported. The line is modified in place, so the caller must pass a
 * writable buffer it owns.
 *
 * @param line writable command line, such as "uinput -T -c 100 100"
 * @return 0 when the command succeeded, -1 on any error
 */
int32_t RunCommandLine(char* line);
} // namespace OHOS
#endif // ENABLE_EVENT_INJECT
#endif // GRAPHIC_LITE_COMMAND_RUNNER_H
