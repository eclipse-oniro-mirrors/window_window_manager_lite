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

#include "input_manager_service.h"

#if ENABLE_EVENT_INJECT
#include <time.h>
#endif

#include "gfx_utils/graphic_log.h"
#include "lite_wm_type.h"

namespace OHOS {
namespace {
#if ENABLE_EVENT_INJECT
constexpr int64_t MS_PER_SECOND = 1000;
constexpr int64_t NS_PER_MILLISECOND = 1000000;
#endif
void DeviceStatusCallback(InputDevType type, uint32_t status)
{
    InputManagerService::GetInstance()->GetDistributer()->DistributeDeviceStatus(type, status);
}
}
InputEventHub* InputManagerService::hub_ = nullptr;
InputEventDistributer InputManagerService::distributer_;
pthread_t InputManagerService::distributerThread_ = -1;
int32_t InputManagerService::distributerThreadCreated_;
#if ENABLE_EVENT_INJECT
std::atomic<bool> InputManagerService::eventInjectDistributerRunning_ {false};
#endif
std::queue<RawEvent> InputManagerService::eventQueue_;
pthread_mutex_t InputManagerService::lock_;
pthread_cond_t InputManagerService::nonEmpty_;
pthread_cond_t InputManagerService::nonFull_;

InputManagerService* InputManagerService::GetInstance()
{
    static InputManagerService instance;
    return &instance;
}

void InputManagerService::Run()
{
    hub_ = InputEventHub::GetInstance();

    hub_->RegisterReadCallback(ReadCallback);
    hub_->RegisterDeviceStatusCallback(DeviceStatusCallback);
    hub_->SetUp();
    distributerThreadCreated_ = pthread_create(&distributerThread_, nullptr, Distribute, nullptr);
    if (!distributerThreadCreated_) {
        pthread_detach(distributerThread_);
    }
}

void InputManagerService::Stop()
{
    hub_->TearDown();
}

InputManagerService::~InputManagerService()
{
    pthread_mutex_destroy(&lock_);
    pthread_cond_destroy(&nonEmpty_);
    pthread_cond_destroy(&nonFull_);
}

void InputManagerService::ReadCallback(const RawEvent* event)
{
    if (event == nullptr) {
        return;
    }
    pthread_mutex_lock(&lock_);
    while (eventQueue_.size() == MAX_EVENT_SIZE) {
        pthread_cond_wait(&nonFull_, &lock_);
    }
    // push events into queue
    eventQueue_.push(event[0]);
    pthread_mutex_unlock(&lock_);
    pthread_cond_signal(&nonEmpty_);
}

#if ENABLE_EVENT_INJECT
void InputManagerService::PushInjectedRawEvent(const RawEvent& event)
{
    pthread_mutex_lock(&lock_);
    while (eventQueue_.size() == MAX_EVENT_SIZE) {
        pthread_cond_wait(&nonFull_, &lock_);
    }
    // push injected events into the same queue as hardware events
    eventQueue_.push(event);
    pthread_mutex_unlock(&lock_);
    pthread_cond_signal(&nonEmpty_);
}

bool InputManagerService::InjectEvent(const RawEvent& event)
{
    if ((event.type == InputDevType::INDEV_TYPE_UNKNOWN) || (event.state > 1)) {
        GRAPHIC_LOGE("InjectEvent invalid event, type=%d, state=%u",
            static_cast<int32_t>(event.type), event.state);
        return false;
    }
    if (!eventInjectDistributerRunning_) {
        GRAPHIC_LOGE("distributer is not running, InjectEvent failed!");
        return false;
    }
    RawEvent injectEvent = event;
    struct timespec ts = {};
    (void)clock_gettime(CLOCK_MONOTONIC, &ts);
    injectEvent.timestamp = static_cast<int32_t>(static_cast<int64_t>(ts.tv_sec) * MS_PER_SECOND +
                                                 ts.tv_nsec / NS_PER_MILLISECOND);
    GRAPHIC_LOGI("InjectEvent, type=%d, state=%u, timestamp=%d",
        static_cast<int32_t>(injectEvent.type), injectEvent.state, injectEvent.timestamp);
    PushInjectedRawEvent(injectEvent);
    return true;
}
#endif

void* InputManagerService::Distribute(void* args)
{
#if ENABLE_EVENT_INJECT
    eventInjectDistributerRunning_ = true;
#endif
    GRAPHIC_LOGI("InputManagerService::Distribute Ready to read distribute!");
    // The batch is bounded by the queue capacity (MAX_EVENT_SIZE); the buffer size
    // must not silently rely on MAX_INPUT_DEVICE_NUM happening to be equal to it.
    static_assert(MAX_INPUT_DEVICE_NUM >= MAX_EVENT_SIZE, "event batch buffer too small");
    constexpr int32_t maxEventBatch = MAX_EVENT_SIZE;
    while (true) {
        pthread_mutex_lock(&lock_);
        while (eventQueue_.size() == 0) {
            pthread_cond_wait(&nonEmpty_, &lock_);
        }
        // pop events from queue
        RawEvent events[maxEventBatch];
        int32_t len = (eventQueue_.size() > maxEventBatch) ? maxEventBatch : eventQueue_.size();
        for (int32_t i = 0; i < len; i++) {
            events[i] = eventQueue_.front();
            eventQueue_.pop();
        }
        pthread_mutex_unlock(&lock_);
        pthread_cond_signal(&nonFull_);
        distributer_.Distribute(events, len);
    }
    return nullptr;
}
} // namespace OHOS
