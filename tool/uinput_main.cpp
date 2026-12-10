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
 * uinput - command line front end for the event injection implemented by the
 * wms server.
 *
 * Chain:
 *   /bin/uinput
 *     -> SAMGR IPC LITEIMS_EXEC_COMMAND  (one text command line)
 *     -> wms_server services/ims/samgr_ims.cpp Invoke()
 *     -> RunCommandLine()
 *     -> RunUinputCommand() -> InputManagerService::InjectEvent()
 *
 * The client does NOT parse the command line: the string is forwarded verbatim
 * so that the parsing, the rotate compensation and the fail texts stay in the
 * server process, where the display state is already initialized. Only the
 * help text is printed locally, without contacting the server.
 *
 * Exit codes (same tiers as the uinput tool of the other product branch):
 *   0  command executed successfully
 *   1  argument / usage error, or the server refused the command
 *   2  capability not enabled (wms server built without event injection)
 *   3  IPC failure (IMS service missing, QueryInterface or Invoke failed)
 */

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <unistd.h>

#include "iproxy_client.h"
#include "samgr_lite.h"
#include "securec.h"
#include "serializer.h"

#include "uinput_usage.h"
#include "wms_command_ipc.h"

namespace {
constexpr int32_t EXIT_OK = 0;
constexpr int32_t EXIT_USAGE = 1;
constexpr int32_t EXIT_UNSUPPORTED = 2;
constexpr int32_t EXIT_IPC = 3;
constexpr int32_t MIN_ARGC = 2;
// The service may start later than this short-lived client: poll for about 1 s.
constexpr int32_t PROXY_WAIT_RETRY = 20;
constexpr uint32_t PROXY_WAIT_INTERVAL_US = 50 * 1000;

int32_t g_serverResult = -1;
bool g_replied = false;

int OnReply(void* owner, int code, IpcIo* reply)
{
    (void)owner;
    if ((code != 0) || (reply == nullptr)) {
        return -1;
    }
    int32_t result = -1;
    if (!ReadInt32(reply, &result)) {
        return -1;
    }
    // The server mirrors its console line ("ok: ..."/"fail: ...") into the
    // reply; print it here so the caller sees it over `hdc shell` too, with
    // no serial cable attached.
    size_t len = 0;
    uint8_t* text = ReadString(reply, &len);
    if ((text != nullptr) && (len > 0)) {
        (void)fwrite(text, 1, len, stdout);
        fflush(stdout);
    }
    g_serverResult = result;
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
        printf("uinput: IMS service not found\n");
        return nullptr;
    }
    IClientProxy* proxy = nullptr;
    if ((iUnknown->QueryInterface(iUnknown, CLIENT_PROXY_VER,
        reinterpret_cast<void**>(&proxy)) != 0) || (proxy == nullptr)) {
        printf("uinput: IMS QueryInterface failed\n");
        return nullptr;
    }
    return proxy;
}

// The server splits the line on blanks, so an argument must not carry any
// blank or control character, otherwise one argument becomes several tokens.
bool IsSingleTokenArg(const char* token)
{
    for (const char* p = token; *p != '\0'; p++) {
        if (static_cast<unsigned char>(*p) <= static_cast<unsigned char>(' ')) {
            return false;
        }
    }
    return true;
}

// Rebuild the command line the server will split and dispatch.
int32_t BuildCommandLine(int32_t argc, char* argv[], char* out, size_t outSize)
{
    if ((out == nullptr) || (outSize == 0)) {
        return -1;
    }
    out[0] = '\0';
    if (strcat_s(out, outSize, "uinput") != EOK) {
        return -1;
    }
    for (int32_t i = 1; i < argc; i++) {
        if ((argv[i] == nullptr) || !IsSingleTokenArg(argv[i])) {
            return -1;
        }
        if ((strcat_s(out, outSize, " ") != EOK) || (strcat_s(out, outSize, argv[i]) != EOK)) {
            return -1;
        }
    }
    return 0;
}
} // namespace

int main(int argc, char* argv[])
{
    if (argc < MIN_ARGC) {
        OHOS::PrintUinputUsage();
        return EXIT_USAGE;
    }
    if (strcmp(argv[1], "-h") == 0) {
        OHOS::PrintUinputUsage();
        return EXIT_OK;
    }

    char line[OHOS::WMS_COMMAND_LINE_MAX_LEN] = {0};
    if (BuildCommandLine(argc, argv, line, sizeof(line)) != 0) {
        printf("uinput: invalid argument or command line too long (max %u chars)\n",
            static_cast<uint32_t>(OHOS::WMS_COMMAND_LINE_MAX_LEN - 1));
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
    if (!WriteString(&io, line)) {
        printf("uinput: serialize command failed\n");
        return EXIT_IPC;
    }
    int32_t ret = proxy->Invoke(proxy, OHOS::LITEIMS_EXEC_COMMAND, &io, nullptr, OnReply);
    if ((ret != 0) || !g_replied) {
        printf("uinput: IMS invoke failed (%d)\n", ret);
        return EXIT_IPC;
    }
    // The server prints "ok:"/"fail:" on the board console and also returns
    // the same line in the IPC reply; OnReply() already echoed it here, so the
    // caller sees the result without opening the serial port.
    if (g_serverResult == OHOS::WMS_COMMAND_RESULT_OK) {
        return EXIT_OK;
    }
    if (g_serverResult == OHOS::WMS_COMMAND_RESULT_UNSUPPORTED) {
        return EXIT_UNSUPPORTED;
    }
    return EXIT_USAGE;
}
