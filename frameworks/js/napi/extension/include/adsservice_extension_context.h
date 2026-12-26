/*
 * Copyright (c) 2023-2023 Huawei Device Co., Ltd.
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

#ifndef ADSSERVICE_EXTENSION_CONTEXT_H
#define ADSSERVICE_EXTENSION_CONTEXT_H

#include "ability_connect_callback.h"
#include "extension_context.h"
#include "want.h"

namespace OHOS {
namespace AdsExtension {
/**
 * @brief context supply for service
 *
 */
class AdsServiceExtensionContext : public AbilityRuntime::ExtensionContext {
public:
    AdsServiceExtensionContext() = default;
    virtual ~AdsServiceExtensionContext() = default;
 
    /**
     * @brief Connects to a service extension ability based on the given Want.
     * @param want Indicates the Want containing capability info.
     * @param connectCallback Indicates the AbilityConnectCallback to receive connect/disconnect notifications.
     * @return Returns ERR_OK on success, others on failure.
     */
    virtual ErrCode ConnectServiceExtensionAbility(
        const AAFwk::Want &want, const sptr<AbilityRuntime::AbilityConnectCallback> &connectCallback);
 
    /**
     * @brief Disconnects from a service extension ability.
     * @param want Indicates the Want used to connect.
     * @param connectCallback Indicates the AbilityConnectCallback used to connect.
     * @return Returns ERR_OK on success, others on failure.
     */
    virtual ErrCode DisconnectServiceExtensionAbility(
        const AAFwk::Want &want, const sptr<AbilityRuntime::AbilityConnectCallback> &connectCallback);
};
}  // namespace AdsExtension
}  // namespace OHOS
#endif  // ADSSERVICE_EXTENSION_CONTEXT_H
