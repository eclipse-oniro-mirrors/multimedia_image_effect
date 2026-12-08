/*
* Copyright (C) 2024 Huawei Device Co., Ltd.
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

#include "external_loader.h"
#include "effect_trace.h"
#include "efilter_factory.h"
#include "filter_factory.h"
#include "port.h"

#include <dlfcn.h>
#include <mutex>

namespace OHOS {
namespace Media {
namespace Effect {
ExternLoader *ExternLoader::loadInstance_ = nullptr;
std::mutex ExternLoader::mutex_;
ExternLoader *ExternLoader::Instance()
{
    ExternLoader* tmp = loadInstance_;
    if (loadInstance_ == nullptr) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (loadInstance_ == nullptr) {
            tmp = new ExternLoader();
            std::atomic_thread_fence(std::memory_order_seq_cst);
            loadInstance_ = tmp;
        }
    }
    return loadInstance_;
}

ExternLoader::~ExternLoader()
{
    EFFECT_LOGD("ExternLoader::~ExternLoader");
}

void ExternLoader::InitExtFunc(void *effectExtHandle)
{
    bool allSymbolsLoaded = true;  // 用于跟踪所有符号是否加载成功

    void* initFunc = dlsym(effectExtHandle, "Init");
    if (!initFunc) {
        EFFECT_LOGE("EFilterFactory: dlsym Init failed! dlerror=%{public}s", dlerror());
        allSymbolsLoaded = false;
    }

    void* deinitFunc = dlsym(effectExtHandle, "Deinit");
    if (!deinitFunc) {
        EFFECT_LOGE("EFilterFactory: dlsym Deinit failed! dlerror=%{public}s", dlerror());
        allSymbolsLoaded = false;
    }

    void* initModuleFunc = dlsym(effectExtHandle, "InitModule");
    if (!initModuleFunc) {
        EFFECT_LOGE("EFilterFactory: dlsym InitMoudle failed! dlerror=%{public}s", dlerror());
        allSymbolsLoaded = false;
    }

    void* deinitModuleFunc = dlsym(effectExtHandle, "DeinitModule");
    if (!deinitModuleFunc) {
        EFFECT_LOGE("EFilterFactory: dlsym DeinitModule failed! dlerror=%{public}s", dlerror());
        allSymbolsLoaded = false;
    }

    // Optional
    void* handleExternalConfigFunc = dlsym(effectExtHandle, "HandleExternalConfig");
    if (!handleExternalConfigFunc) {
        EFFECT_LOGW("EFilterFactory: dlsym HandleExternalConfig failed! dlerror=%{public}s", dlerror());
    }

    // 如果dlsym调用成功， 将临时指针赋值给类成员
    if (allSymbolsLoaded) {
        initFunc_ = reinterpret_cast<InitModuleFunc>(initFunc);
        deinitFunc_ = reinterpret_cast<DeinitFunc>(deinitFunc);
        initModuleFunc_ = reinterpret_cast<InitModuleFunc>(initModuleFunc);
        deinitModuleFunc_ = reinterpret_cast<DeinitModuleFunc>(deinitModuleFunc);
        handleExternalConfigFunc_ = reinterpret_cast<HandleExternalConfigFunc>(handleExternalConfigFunc);
        isExtLoad_ = true;
    } else {
        // 如果有任何dlsym调用失败， 关闭动态链接库
        dlclose(effectExtHandle);
        effectExtHandle = nullptr;
        isExtLoad_ = false;
        EFFECT_LOGE("EFilterFactory: LoadExtSo failed due to dlsym errors.");
    }
    handle_ = effectExtHandle;
}

void ExternLoader::DestroyInstance()
{
    std::lock_guard<std::mutex> lock(mutex_);
    EFFECT_LOGD("ExternLoader::DestroyInstance start");
    if (loadInstance_) {
        loadInstance_->Close();
        delete loadInstance_;
        loadInstance_ = nullptr;
    }
    FilterFactory::DestroyInstance();
    EmptyInPort::DestroyInstance();
    EmptyOutPort::DestroyInstance();
    EFFECT_LOGD("ExternLoader::DestroyInstance end");
}

void ExternLoader::Close()
{
    if (handle_) {
        dlclose(handle_);
    }
    handle_ = nullptr;
}

void ExternLoader::LoadExtSo()
{
    EFFECT_TRACE_NAME("ExternLoader::LoadExtSo");
    std::unique_lock<std::mutex> lock(loadExtSo_);
    EFFECT_LOGI("EFilterFactory:LoadExtSo enter!");
    if (isExtLoad_) {
        return;
    }

    void *effectExtHandle = dlopen("libimage_effect_ext.so", RTLD_NOW);
    if (effectExtHandle == nullptr) {
        EFFECT_LOGE("EFilterFactory: dlopen libimage_effect_ext.so failed! dlerror=%{public}s", dlerror());
        isExtLoad_ = false;
        return;
    }
    EFFECT_LOGI("EFilterFactory: dlopen libimage_effect_ext.so success!");
    InitExtFunc(effectExtHandle);
}

bool ExternLoader::IsExtLoad() const
{
    return isExtLoad_;
}

InitFunc ExternLoader::GetInitFunc() const
{
    return initFunc_;
}

DeinitFunc ExternLoader::GetDeinitFunc() const
{
    return deinitFunc_;
}

InitModuleFunc ExternLoader::GetInitModuleFunc() const
{
    return initModuleFunc_;
}

DeinitModuleFunc ExternLoader::GetDeinitModuleFunc() const
{
    return deinitModuleFunc_;
}

HandleExternalConfigFunc ExternLoader::GetHandleExternalConfigFunc() const
{
    return handleExternalConfigFunc_;
}

void ExternLoader::InitExt()
{
    std::unique_lock<std::mutex> lock(initExtSo_);
    if (!IsExtLoad()) {
        LoadExtSo();
    }

    if (hasInitExt_) {
        return;
    }

    auto initFunc = ExternLoader::Instance()->GetInitFunc();
    if (initFunc) {
        initFunc();
    } else {
        EFFECT_LOGE("EFilterFactory: shared lib so not find function!");
    }
    hasInitExt_ = true;
}
} // namespace Effect
} // namespace Media
} // namespace OHOS