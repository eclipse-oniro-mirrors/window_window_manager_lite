/*
 * Copyright (c) 2020-2021 Huawei Device Co., Ltd.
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

#include <ohos_errno.h>
#include <ohos_init.h>

#if ENABLE_EVENT_INJECT || ENABLE_FPS_QUERY
#include <stdint.h>

#include "serializer.h"
#include "wms_command_ipc.h"
#endif

#if ENABLE_EVENT_INJECT
#include <stddef.h>

#include "command_runner.h"
#include "uinput_command.h"
#include "securec.h"
#endif

#if ENABLE_FPS_QUERY
#include "lite_wm.h"
#endif

#include "feature.h"
#include "gfx_utils/graphic_log.h"
#include "input_event_client_proxy.h"
#include "iproxy_client.h"
#include "iproxy_server.h"
#include "iunknown.h"
#include "samgr_lite.h"
#include "service.h"

namespace OHOS {
struct DefaultFeatureApi {
    INHERIT_SERVER_IPROXY;
};

struct IMSService {
    INHERIT_SERVICE;
    INHERIT_IUNKNOWNENTRY(DefaultFeatureApi);
    Identity identity;
};

static const char* GetName(Service* service)
{
    (void)service;
    return IMS_SERVICE_NAME;
}

static BOOL Initialize(Service* service, Identity identity)
{
    IMSService* example = reinterpret_cast<IMSService*>(service);
    example->identity = identity;
    GRAPHIC_LOGI("Initialize(%s)! Identity<%d, %d, %p>", IMS_SERVICE_NAME,
        identity.serviceId, identity.featureId, identity.queueId);
    return TRUE;
}

static BOOL MessageHandle(Service* service, Request* msg)
{
    GRAPHIC_LOGI("MessageHandle(%s)! Request<%d, %d, %p>",
        service->GetName(service), msg->msgId, msg->msgValue, msg->data);
    return FALSE;
}

static TaskConfig GetTaskConfig(Service* service)
{
    (void)service;
    TaskConfig config = {LEVEL_HIGH, PRI_BELOW_NORMAL, 0x800, 20, SHARED_TASK};
    return config;
}

#if ENABLE_EVENT_INJECT
// Runs one command line that arrived over IPC inside this (the wms server)
// process, through the same split / dispatch code the command tools use.
static int32 InvokeExecCommand(IpcIo* req, IpcIo* reply)
{
    int32_t result = WMS_COMMAND_RESULT_FAIL;
    // Reset even when the request is malformed, so the reply always carries
    // exactly one command's text (possibly empty).
    ResetCommandOutput();
    if (req != nullptr) {
        size_t len = 0;
        uint8_t* data = ReadString(req, &len);
        if ((data != nullptr) && (len > 0) && (len < WMS_COMMAND_LINE_MAX_LEN)) {
            char line[WMS_COMMAND_LINE_MAX_LEN] = {0};
            // RunCommandLine tokenizes in place, so it gets this private copy
            // rather than the shared IpcIo buffer.
            if (memcpy_s(line, sizeof(line), data, len) == EOK) {
                result = (RunCommandLine(line) == 0) ? WMS_COMMAND_RESULT_OK : WMS_COMMAND_RESULT_FAIL;
            }
        }
    }
    if (reply != nullptr) {
        (void)WriteInt32(reply, result);
        // Same text the server just printed on the board console. The client
        // echoes it, so `hdc shell "uinput ..."` shows ok:/fail: as well.
        (void)WriteString(reply, GetCommandOutput());
    }
    return EC_SUCCESS;
}
#endif

#if ENABLE_FPS_QUERY
static int32 InvokeQueryFps(IpcIo* reply)
{
    if (reply != nullptr) {
        (void)WriteInt32(reply, EC_SUCCESS);
        (void)WriteUint32(reply, LiteWM::GetInstance()->GetRenderFps());
    }
    return EC_SUCCESS;
}
#endif

static int32 Invoke(IServerProxy* iProxy, int funcId, void* origin, IpcIo* req, IpcIo* reply)
{
#if ENABLE_EVENT_INJECT
    if (funcId == LITEIMS_EXEC_COMMAND) {
        return InvokeExecCommand(req, reply);
    }
#endif
#if ENABLE_FPS_QUERY
    if (funcId == LITEIMS_QUERY_FPS) {
        return InvokeQueryFps(reply);
    }
#endif
    InputEventClientProxy::GetInstance()->ClientRequestHandle(funcId, origin, req, reply);
    return EC_SUCCESS;
}

static IMSService g_example = {
    .GetName = GetName,
    .Initialize = Initialize,
    .MessageHandle = MessageHandle,
    .GetTaskConfig = GetTaskConfig,
    SERVER_IPROXY_IMPL_BEGIN,
    .Invoke = Invoke,
    IPROXY_END,
};

static void Init(void)
{
    BOOL ret = SAMGR_GetInstance()->RegisterService(reinterpret_cast<Service*>(&g_example));
    if (ret != TRUE) {
        GRAPHIC_LOGE("regist service failed.");
        return;
    }
    ret = SAMGR_GetInstance()->RegisterDefaultFeatureApi(IMS_SERVICE_NAME, GET_IUNKNOWN(g_example));
    if (ret != TRUE) {
        GRAPHIC_LOGE("regist feature failed.");
        return;
    }
}

SYSEX_SERVICE_INIT(Init);
} // namespace OHOS
