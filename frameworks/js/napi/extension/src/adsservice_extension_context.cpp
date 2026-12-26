/*
 * Copyright (c) 2023 Huawei Device Co., Ltd.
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

#include "adsservice_extension_context.h"
#include "ad_hilog_wreapper.h"
#include "connection_manager.h"

namespace OHOS {
namespace AdsExtension {
 
ErrCode AdsServiceExtensionContext::ConnectServiceExtensionAbility(
    const AAFwk::Want &want, const sptr<AbilityRuntime::AbilityConnectCallback> &connectCallback)
{
    ADS_HILOGI(OHOS::Cloud::ADS_MODULE_JS_NAPI, "AdsServiceExtensionContext::ConnectAbility called");
    if (!connectCallback) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_JS_NAPI,
            "AdsServiceExtensionContext::ConnectAbility connectCallback is null");
        return ERR_INVALID_VALUE;
    }
    ErrCode err = AbilityRuntime::ConnectionManager::GetInstance().ConnectAbility(token_, want, connectCallback);
    if (err != ERR_OK) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_JS_NAPI,
            "AdsServiceExtensionContext::ConnectAbility failed, err=%{public}d", err);
    }
    return err;
}

ErrCode AdsServiceExtensionContext::DisconnectServiceExtensionAbility(
    const AAFwk::Want &want, const sptr<AbilityRuntime::AbilityConnectCallback> &connectCallback)
{
    ADS_HILOGI(OHOS::Cloud::ADS_MODULE_JS_NAPI, "AdsServiceExtensionContext::DisconnectServiceExtensionAbility called");
    if (!connectCallback) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_JS_NAPI,
            "AdsServiceExtensionContext::DisconnectServiceExtensionAbility connectCallback is null");
        return ERR_INVALID_VALUE;
    }
    ErrCode err = AbilityRuntime::ConnectionManager::GetInstance().DisconnectAbility(token_, want, connectCallback);
    if (err != ERR_OK) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_JS_NAPI,
            "AdsServiceExtensionContext::DisconnectServiceExtensionAbility failed, err=%{public}d", err);
    }
    return err;
}
}  // namespace AbilityRuntime
}  // namespace OHOS