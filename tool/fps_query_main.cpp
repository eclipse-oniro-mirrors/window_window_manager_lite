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

/*
 * fps_query - print the render fps counted by the wms server.
 *
 * Chain:
 *   /bin/fps_query
 *     -> SAMGR IPC LITEIMS_QUERY_FPS  (no payload)
 *     -> wms_server services/ims/samgr_ims.cpp Invoke()
 *     -> LiteWM::GetRenderFps()
 *
 * The value is printed by this client, so `hdc shell "fps_query"` returns one
 * line on the caller's terminal:
 *
 *   renderFps: N     (0 while the screen is idle)
 *
 * The tool takes no argument.
 *
 * Exit codes:
 *   0  value printed
 *   1  argument error, or the server refused the query
 *   3  IPC failure (IMS service missing, QueryInterface or Invoke failed)
 */

#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

#include "iproxy_client.h"
#include "samgr_lite.h"
#include "serializer.h"

#include "wms_command_ipc.h"

namespace {
constexpr int32_t EXIT_OK = 0;
constexpr int32_t EXIT_USAGE = 1;
constexpr int32_t EXIT_IPC = 3;
// The service may start later than this short-lived client: poll for about 1 s.
constexpr int32_t PROXY_WAIT_RETRY = 20;
constexpr uint32_t PROXY_WAIT_INTERVAL_US = 50 * 1000;

uint32_t g_renderFps = 0;
bool g_replied = false;

int OnReply(void* owner, int code, IpcIo* reply)
{
    (void)owner;
    if ((code != 0) || (reply == nullptr)) {
        return -1;
    }
    int32_t status = -1;
    uint32_t fps = 0;
    if (!ReadInt32(reply, &status) || !ReadUint32(reply, &fps)) {
        return -1;
    }
    if (status != 0) {
        return -1;
    }
    g_renderFps = fps;
    g_replied = true;
    return 0;
}

IClientProxy* GetImsProxy()
{
    IUnknown* iUnknown = nullptr;
    for (int32_t i = 0; (i < PROXY_WAIT_RETRY) && (iUnknown == nullptr); i++) {
        iUnknown = SAMGR_GetInstance()->GetDefaultFeatureApi(OHOS::IMS_SERVICE_NAME_STR);
        if (iUnknown == nullptr) {
            usleep(PROXY_WAIT_INTERVAL_US);
        }
    }
    if (iUnknown == nullptr) {
        printf("fps_query: IMS service not found\n");
        return nullptr;
    }
    IClientProxy* proxy = nullptr;
    if ((iUnknown->QueryInterface(iUnknown, CLIENT_PROXY_VER,
        reinterpret_cast<void**>(&proxy)) != 0) || (proxy == nullptr)) {
        printf("fps_query: IMS QueryInterface failed\n");
        return nullptr;
    }
    return proxy;
}
} // namespace

int main(int argc, char* argv[])
{
    if (argc > 1) {
        printf("fps_query: unexpected argument '%s'\n", argv[1]);
        return EXIT_USAGE;
    }

    SAMGR_Bootstrap();
    IClientProxy* proxy = GetImsProxy();
    if (proxy == nullptr) {
        return EXIT_IPC;
    }

    IpcIo io;
    uint8_t tmpData[OHOS::WMS_COMMAND_IPC_SIZE] = {0};
    IpcIoInit(&io, tmpData, OHOS::WMS_COMMAND_IPC_SIZE, 0);
    int32_t ret = proxy->Invoke(proxy, OHOS::LITEIMS_QUERY_FPS, &io, nullptr, OnReply);
    if ((ret != 0) || !g_replied) {
        printf("fps_query: IMS invoke failed (%d)\n", ret);
        return EXIT_IPC;
    }
    printf("renderFps: %u\n", g_renderFps);
    return EXIT_OK;
}
