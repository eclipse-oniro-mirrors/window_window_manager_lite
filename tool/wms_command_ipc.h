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

#include <stddef.h>
#include <stdint.h>

// ENABLE_EVENT_INJECT comes from BUILD.gn: 1 only in targets that compile the
// event injection feature, undefined/0 everywhere else.
#if ENABLE_EVENT_INJECT
namespace OHOS {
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

/* Same as the service name registered by services/ims/samgr_ims.cpp. */
constexpr char IMS_SERVICE_NAME_STR[] = "IMS";

/* Command line upper bound, one line of text per IPC call. */
constexpr size_t WMS_COMMAND_LINE_MAX_LEN = 256;

/* IpcIo scratch buffer for one command line; MAX_IO_SIZE is 8192. */
constexpr size_t WMS_COMMAND_IPC_SIZE = 512;
} // namespace OHOS
#endif // ENABLE_EVENT_INJECT
#endif // GRAPHIC_LITE_WMS_COMMAND_IPC_H
