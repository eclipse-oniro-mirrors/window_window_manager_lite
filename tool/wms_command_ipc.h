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

#ifndef GRAPHIC_LITE_WMS_COMMAND_IPC_H
#define GRAPHIC_LITE_WMS_COMMAND_IPC_H

#include <cstddef>
#include <cstdint>

/*
 * Both switches come from BUILD.gn: 1 only in targets that compile the
 * feature, undefined/0 everywhere else.
 */
#ifndef ENABLE_EVENT_INJECT
#define ENABLE_EVENT_INJECT 0
#endif
#ifndef ENABLE_FPS_QUERY
#define ENABLE_FPS_QUERY 0
#endif

namespace OHOS {
/* Same as the service name registered by services/ims/samgr_ims.cpp. */
constexpr char IMS_SERVICE_NAME_STR[] = "IMS";

/* IpcIo scratch buffer for one call; MAX_IO_SIZE is 8192. */
constexpr size_t WMS_COMMAND_IPC_SIZE = 512;

#if ENABLE_EVENT_INJECT
/*
 * Extra funcId of the "IMS" default feature, used by the /bin/uinput tool to
 * reach the wms server. It is defined here (both ends include this header)
 * instead of extending LiteIMSCall in foundation/graphic/graphic_utils_lite,
 * so this change stays inside the window_manager_lite repository.
 *
 * 0 and 1 are already taken by LiteIMSCall (LITEIMS_CLIENT_REGISTER and
 * LITEIMS_CLIENT_UNREGISTER). Note that another product branch uses 2 for a
 * raw-event injection call with a different payload, so the client and the
 * server of one image must always be built together.
 */
constexpr int32_t LITEIMS_EXEC_COMMAND = 2;

/*
 * Values the server writes into the LITEIMS_EXEC_COMMAND reply. They are the
 * exit codes of /bin/uinput as well, so the client forwards them unchanged.
 */
constexpr int32_t WMS_COMMAND_RESULT_OK = 0;
constexpr int32_t WMS_COMMAND_RESULT_FAIL = 1;
constexpr int32_t WMS_COMMAND_RESULT_UNSUPPORTED = 2;

/* Command line upper bound, one line of text per IPC call. */
constexpr size_t WMS_COMMAND_LINE_MAX_LEN = 256;

/*
 * Reply payload of LITEIMS_EXEC_COMMAND:
 *   int32_t result   WMS_COMMAND_RESULT_OK / FAIL / UNSUPPORTED
 *   string  output   one line of text produced by the server, terminated
 *                    with '\n' (empty when the request itself was malformed)
 *
 * The output is the same line the server prints on its own stdout (board
 * console), so /bin/uinput can echo it on the caller's terminal (hdc shell)
 * while the serial console keeps working unchanged.
 */
constexpr size_t WMS_COMMAND_OUTPUT_MAX_LEN = 384;
#endif // ENABLE_EVENT_INJECT

#if ENABLE_FPS_QUERY
/*
 * Extra funcId of the "IMS" default feature, used by the /bin/fps_query tool.
 * 0 and 1 are taken by LiteIMSCall, 2 by LITEIMS_EXEC_COMMAND when event
 * injection is enabled; the client and the server of one image must always be
 * built together.
 *
 * Reply payload: int32 status (EC_SUCCESS on success) followed by uint32
 * renderFps of the last statistical period.
 */
constexpr int32_t LITEIMS_QUERY_FPS = 3;
#endif // ENABLE_FPS_QUERY
} // namespace OHOS
#endif // GRAPHIC_LITE_WMS_COMMAND_IPC_H
