/*
 * Copyright (C) 2023 Huawei Device Co., Ltd.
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

#include "js_adsservice_extension_context.h"
#include "js_extension_context.h"
#include "js_runtime_utils.h"
#include "ad_hilog_wreapper.h"
#include "ability_connect_callback.h"
#include "ipc_skeleton.h"
#include "want.h"
#include "napi_common_want.h"
#include "napi_common_util.h"
#include "napi_remote_object.h"
#include "ability_manager_errors.h"

using namespace OHOS::AbilityRuntime;
using OHOS::AppExecFwk::UnwrapWant;
using OHOS::AppExecFwk::WrapElementName;

namespace OHOS {
namespace AdsExtension {
namespace {
constexpr size_t ARGC_ONE = 1;
constexpr size_t ARGC_TWO = 2;

// AdsServiceExtensionConnection bridges native AbilityConnectCallback callbacks back to the JS
class AdsServiceExtensionConnection : public AbilityConnectCallback {
public:
    explicit AdsServiceExtensionConnection(napi_env env) : env_(env) {}
    ~AdsServiceExtensionConnection() override;
 
    void SetJsConnectionObject(napi_value jsConnectionObject);
 
    void OnAbilityConnectDone(const AppExecFwk::ElementName &element,
        const sptr<IRemoteObject> &remoteObject, int resultCode) override;
    void OnAbilityDisconnectDone(const AppExecFwk::ElementName &element, int resultCode) override;
 
    void RemoveConnectionObject();
    void CallJsFailed(int32_t errorCode);
 
private:
    void HandleOnAbilityConnectDone(const AppExecFwk::ElementName &element,
        const sptr<IRemoteObject> &remoteObject, int resultCode);
    void HandleOnAbilityDisconnectDone(const AppExecFwk::ElementName &element, int resultCode);
 
    napi_env env_ { nullptr };
    std::unique_ptr<NativeReference> jsConnectionObject_ { nullptr };
};

class JsAdsServiceExtensionContext final {
public:
    explicit JsAdsServiceExtensionContext(
        const std::shared_ptr<AdsServiceExtensionContext>& context) : context_(context) {}
    ~JsAdsServiceExtensionContext() = default;

    static void Finalizer(napi_env env, void* data, void* hint)
    {
        (void)hint;
        ADS_HILOGI(OHOS::Cloud::ADS_MODULE_JS_NAPI, "JsAdsServiceExtensionContext::Finalizer is called");
        std::unique_ptr<JsAdsServiceExtensionContext>(static_cast<JsAdsServiceExtensionContext*>(data));
    }
 
    napi_value ConnectServiceExtensionAbility(napi_env env, size_t argc, napi_value* argv)
    {
        ADS_HILOGI(OHOS::Cloud::ADS_MODULE_JS_NAPI, "JsAdsServiceExtensionContext::ConnectAbility called");
        if (argc < ARGC_TWO) {
            ADS_HILOGE(OHOS::Cloud::ADS_MODULE_JS_NAPI, "ConnectAbility: not enough params");
            napi_throw(env, CreateJsError(env, ERR_INVALID_VALUE, "ConnectAbility: not enough params"));
            return nullptr;
        }
        auto context = context_.lock();
        if (!context) {
            ADS_HILOGE(OHOS::Cloud::ADS_MODULE_JS_NAPI, "context is null");
            return nullptr;
        }
        AAFwk::Want want;
        if (!AppExecFwk::UnwrapWant(env, argv[0], want)) {
            ADS_HILOGE(OHOS::Cloud::ADS_MODULE_JS_NAPI, "ConnectAbility: parse want failed");
            napi_throw(env, CreateJsError(env, ERR_INVALID_VALUE, "ConnectAbility: parse want failed"));
            return nullptr;
        }
        if (!CheckTypeForNapiValue(env, argv[1], napi_object)) {
            ADS_HILOGE(OHOS::Cloud::ADS_MODULE_JS_NAPI, "ConnectAbility: options is not object");
            napi_throw(env, CreateJsError(env, ERR_INVALID_VALUE, "ConnectAbility: options must be an object"));
            return nullptr;
        }
        sptr<AdsServiceExtensionConnection> connection = new AdsServiceExtensionConnection(env);
        connection->SetJsConnectionObject(argv[1]);
        ErrCode err = context->ConnectServiceExtensionAbility(want, connection);
        if (err != ERR_OK) {
            ADS_HILOGE(OHOS::Cloud::ADS_MODULE_JS_NAPI, "ConnectAbility: connect failed, err=%{public}d", err);
            connection->CallJsFailed(err);
            connection->RemoveConnectionObject();
        }
        return CreateJsValue(env, err);
    }

    napi_value DisconnectServiceExtensionAbility(napi_env env, size_t argc, napi_value* argv)
    {
        ADS_HILOGI(OHOS::Cloud::ADS_MODULE_JS_NAPI,
            "JsAdsServiceExtensionContext::DisconnectServiceExtensionAbility called");
        if (argc < ARGC_ONE) {
            ADS_HILOGE(OHOS::Cloud::ADS_MODULE_JS_NAPI,
                "DisconnectServiceExtensionAbility: not enough params");
            napi_throw(env, CreateJsError(env, ERR_INVALID_VALUE,
                "DisconnectServiceExtensionAbility: not enough params"));
            return nullptr;
        }
        int64_t connectId = -1;
        if (!AppExecFwk::UnwrapInt64FromJS2(env, argv[0], connectId)) {
            ADS_HILOGE(OHOS::Cloud::ADS_MODULE_JS_NAPI,
                "DisconnectServiceExtensionAbility: parse connectId failed");
            napi_throw(env, CreateJsError(env, ERR_INVALID_VALUE,
                "DisconnectServiceExtensionAbility: connectId must be a number"));
            return nullptr;
        }
        AAFwk::Want want;
        sptr<AdsServiceExtensionConnection> connection = TakeConnection(connectId, want);
        auto innerErrCode = std::make_shared<ErrCode>(ERR_OK);
        auto execute = BuildDisconnectExecute(want, connection, innerErrCode);
        auto complete = BuildDisconnectComplete(connection, innerErrCode);
        napi_value lastParam = (argc >= ARGC_TWO) ? argv[1] : nullptr;
        napi_value result = nullptr;
        NapiAsyncTask::Schedule("JsAdsServiceExtensionContext::DisconnectServiceExtensionAbility",
            env, CreateAsyncTaskWithLastParam(env, lastParam, std::move(execute), std::move(complete), &result));
        return result;
    }

private:
    sptr<AdsServiceExtensionConnection> TakeConnection(int64_t connectId, AAFwk::Want& want)
    {
        std::lock_guard<std::recursive_mutex> lock(connectionsLock_);
        auto iter = connections_.find(connectId);
        if (iter == connections_.end()) {
            ADS_HILOGI(OHOS::Cloud::ADS_MODULE_JS_NAPI,
                "DisconnectServiceExtensionAbility: connection not found, id=%{public}" PRId64, connectId);
            return nullptr;
        }
        want = iter->second.first;
        sptr<AdsServiceExtensionConnection> connection = iter->second.second;
        connections_.erase(iter);
        return connection;
    }
 
    NapiAsyncTask::ExecuteCallback BuildDisconnectExecute(const AAFwk::Want& want,
        const sptr<AdsServiceExtensionConnection>& connection, std::shared_ptr<ErrCode> innerErrCode)
    {
        return [weak = context_, want, connection, innerErrCode]() {
            auto ctx = weak.lock();
            if (!ctx || !connection) {
                ADS_HILOGE(OHOS::Cloud::ADS_MODULE_JS_NAPI,
                    "DisconnectServiceExtensionAbility: ctx or connection is null");
                *innerErrCode = ERR_INVALID_VALUE;
                return;
            }
            *innerErrCode = ctx->DisconnectServiceExtensionAbility(want, connection);
        };
    }
 
    NapiAsyncTask::CompleteCallback BuildDisconnectComplete(
        const sptr<AdsServiceExtensionConnection>& connection, std::shared_ptr<ErrCode> innerErrCode)
    {
        return [connection, innerErrCode](napi_env env, NapiAsyncTask& task, int32_t status) {
            HandleScope handleScope(env);
            if (*innerErrCode == ERR_OK) {
                task.ResolveWithNoError(env, CreateJsUndefined(env));
            } else {
                task.Reject(env, CreateJsError(env, *innerErrCode, "disconnect failed"));
            }
            if (connection) {
                connection->RemoveConnectionObject();
            }
        };
    }
 
    std::weak_ptr<AdsServiceExtensionContext> context_;
    std::recursive_mutex connectionsLock_;
    std::map<int64_t, std::pair<AAFwk::Want, sptr<AdsServiceExtensionConnection>>> connections_;
};
 
napi_value JsConnectServiceExtensionAbility(napi_env env, napi_callback_info info)
{
    size_t argc = ARGC_MAX_COUNT;
    napi_value argv[ARGC_MAX_COUNT] = {nullptr};
    void* data = GetCbInfoFromCallbackInfo(env, info, &argc, argv);
    auto me = static_cast<JsAdsServiceExtensionContext*>(data);
    return (me != nullptr) ? me->ConnectServiceExtensionAbility(env, argc, argv) : nullptr;
}

napi_value JsDisconnectServiceExtensionAbility(napi_env env, napi_callback_info info)
{
    size_t argc = ARGC_MAX_COUNT;
    napi_value argv[ARGC_MAX_COUNT] = {nullptr};
    void* data = GetCbInfoFromCallbackInfo(env, info, &argc, argv);
    auto me = static_cast<JsAdsServiceExtensionContext*>(data);
    return (me != nullptr) ? me->DisconnectServiceExtensionAbility(env, argc, argv) : nullptr;
}
} // namespace

napi_value CreateJsAdsServiceExtensionContext(
    napi_env env, std::shared_ptr<AdsServiceExtensionContext> context)
{
    ADS_HILOGI(OHOS::Cloud::ADS_MODULE_JS_NAPI, "CreateJsAdsServiceExtensionContext begin");
    // 可逃逸的scope管理
    napi_escapable_handle_scope scope;
    napi_open_escapable_handle_scope(env, &scope);

    napi_value object = CreateJsExtensionContext(env, context);
    std::unique_ptr<JsAdsServiceExtensionContext> jsContext =
        std::make_unique<JsAdsServiceExtensionContext>(context);
    if (!object) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_JS_NAPI, "object is nullptr.");
        // 关闭 scope
        napi_close_escapable_handle_scope(env, scope);
        return nullptr;
    }
    napi_wrap(env, object, jsContext.release(), JsAdsServiceExtensionContext::Finalizer, nullptr, nullptr);

    // 新增：绑定自定义方法到 JS 对象
    const char *moduleName = "AdsServiceExtensionContext";
    BindNativeFunction(env, object, "connectServiceExtensionAbility",
        moduleName, JsConnectServiceExtensionAbility);
    BindNativeFunction(env, object, "disconnectServiceExtensionAbility",
        moduleName, JsDisconnectServiceExtensionAbility);

    // 将 object 逃逸出当前 scope，使其在父 scope 中可用
    napi_value escapedObject = nullptr;
    napi_escape_handle(env, scope, object, &escapedObject);

    // 关闭 scope
    napi_close_escapable_handle_scope(env, scope);
    ADS_HILOGD(OHOS::Cloud::ADS_MODULE_JS_NAPI, "CreateJsAdsServiceExtensionContext end");
    return escapedObject;
}

AdsServiceExtensionConnection::~AdsServiceExtensionConnection()
{
    if (jsConnectionObject_ == nullptr) {
        return;
    }
 
    uv_loop_t *loop = nullptr;
    napi_get_uv_event_loop(env_, &loop);
    if (loop == nullptr) {
        return;
    }
 
    uv_work_t *work = new (std::nothrow) uv_work_t;
    if (work == nullptr) {
        return;
    }
    work->data = reinterpret_cast<void *>(jsConnectionObject_.release());
    int ret = uv_queue_work(loop, work, [](uv_work_t *work) {},
        [](uv_work_t *work, int status) {
            if (work == nullptr) {
                return;
            }
            if (work->data == nullptr) {
                delete work;
                work = nullptr;
                return;
            }
            delete reinterpret_cast<NativeReference *>(work->data);
            work->data = nullptr;
            delete work;
            work = nullptr;
        });
    if (ret != 0) {
        delete reinterpret_cast<NativeReference *>(work->data);
        work->data = nullptr;
        delete work;
        work = nullptr;
    }
}
 
void AdsServiceExtensionConnection::SetJsConnectionObject(napi_value jsConnectionObject)
{
    napi_ref ref = nullptr;
    napi_create_reference(env_, jsConnectionObject, 1, &ref);
    jsConnectionObject_ = std::unique_ptr<NativeReference>(reinterpret_cast<NativeReference*>(ref));
}
 
void AdsServiceExtensionConnection::RemoveConnectionObject()
{
    jsConnectionObject_.reset();
}
 
void AdsServiceExtensionConnection::OnAbilityConnectDone(const AppExecFwk::ElementName &element,
    const sptr<IRemoteObject> &remoteObject, int resultCode)
{
    ADS_HILOGD(OHOS::Cloud::ADS_MODULE_JS_NAPI, "called, resultCode:%{public}d", resultCode);
    wptr<AdsServiceExtensionConnection> connection = this;
    std::unique_ptr<NapiAsyncTask::CompleteCallback> complete = std::make_unique<NapiAsyncTask::CompleteCallback>(
        [connection, element, remoteObject, resultCode](napi_env env, NapiAsyncTask &task, int32_t status) {
            sptr<AdsServiceExtensionConnection> connectionSptr = connection.promote();
            if (!connectionSptr) {
                ADS_HILOGE(OHOS::Cloud::ADS_MODULE_JS_NAPI, "null connectionSptr");
                return;
            }
            connectionSptr->HandleOnAbilityConnectDone(element, remoteObject, resultCode);
        });
    napi_ref callback = nullptr;
    std::unique_ptr<NapiAsyncTask::ExecuteCallback> execute = nullptr;
    NapiAsyncTask::Schedule("AdsServiceExtensionConnection::OnAbilityConnectDone",
        env_, std::make_unique<NapiAsyncTask>(callback, std::move(execute), std::move(complete)));
}
 
void AdsServiceExtensionConnection::HandleOnAbilityConnectDone(const AppExecFwk::ElementName &element,
    const sptr<IRemoteObject> &remoteObject, int resultCode)
{
    ADS_HILOGD(OHOS::Cloud::ADS_MODULE_JS_NAPI, "resultCode:%{public}d", resultCode);
    HandleScope handleScope(env_);
    napi_value napiElementName = OHOS::AppExecFwk::WrapElementName(env_, element);
    napi_value napiRemoteObject = NAPI_ohos_rpc_CreateJsRemoteObject(env_, remoteObject);
    napi_value argv[] = {napiElementName, napiRemoteObject};
    if (jsConnectionObject_ == nullptr) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_JS_NAPI, "null jsConnectionObject_");
        return;
    }
    napi_value obj = jsConnectionObject_->GetNapiValue();
    if (!CheckTypeForNapiValue(env_, obj, napi_object)) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_JS_NAPI, "get object error");
        return;
    }
    napi_value methodOnConnect = nullptr;
    napi_get_named_property(env_, obj, "onConnect", &methodOnConnect);
    if (methodOnConnect == nullptr) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_JS_NAPI, "null methodOnConnect");
        return;
    }
    ADS_HILOGI(OHOS::Cloud::ADS_MODULE_JS_NAPI, "Call onConnect");
    napi_status status = napi_call_function(env_, obj, methodOnConnect, ARGC_TWO, argv, nullptr);
    if (status != napi_ok) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_JS_NAPI, "call js func failed %{public}d", status);
    }
}
 
void AdsServiceExtensionConnection::OnAbilityDisconnectDone(const AppExecFwk::ElementName &element, int resultCode)
{
    ADS_HILOGD(OHOS::Cloud::ADS_MODULE_JS_NAPI, "called, resultCode:%{public}d", resultCode);
    wptr<AdsServiceExtensionConnection> connection = this;
    std::unique_ptr<NapiAsyncTask::CompleteCallback> complete = std::make_unique<NapiAsyncTask::CompleteCallback>(
        [connection, element, resultCode](napi_env env, NapiAsyncTask &task, int32_t status) {
            sptr<AdsServiceExtensionConnection> connectionSptr = connection.promote();
            if (!connectionSptr) {
                ADS_HILOGI(OHOS::Cloud::ADS_MODULE_JS_NAPI, "null connectionSptr");
                return;
            }
            connectionSptr->HandleOnAbilityDisconnectDone(element, resultCode);
        });
    napi_ref callback = nullptr;
    std::unique_ptr<NapiAsyncTask::ExecuteCallback> execute = nullptr;
    NapiAsyncTask::Schedule("AdsServiceExtensionConnection::OnAbilityDisconnectDone",
        env_, std::make_unique<NapiAsyncTask>(callback, std::move(execute), std::move(complete)));
}
 
void AdsServiceExtensionConnection::HandleOnAbilityDisconnectDone(const AppExecFwk::ElementName &element,
    int resultCode)
{
    ADS_HILOGD(OHOS::Cloud::ADS_MODULE_JS_NAPI, "called, resultCode:%{public}d", resultCode);
    HandleScope handleScope(env_);
    napi_value napiElementName = OHOS::AppExecFwk::WrapElementName(env_, element);
    napi_value argv[] = {napiElementName};
    if (jsConnectionObject_ == nullptr) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_JS_NAPI, "null jsConnectionObject_");
        return;
    }
    napi_value obj = jsConnectionObject_->GetNapiValue();
    if (!CheckTypeForNapiValue(env_, obj, napi_object)) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_JS_NAPI, "get object error");
        return;
    }
    napi_value method = nullptr;
    napi_get_named_property(env_, obj, "onDisconnect", &method);
    if (method == nullptr) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_JS_NAPI, "null method");
        return;
    }
    ADS_HILOGI(OHOS::Cloud::ADS_MODULE_JS_NAPI, "Call onDisconnect");
    napi_status status = napi_call_function(env_, obj, method, ARGC_ONE, argv, nullptr);
    if (status != napi_ok) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_JS_NAPI, "call js func failed %{public}d", status);
    }
}
 
void AdsServiceExtensionConnection::CallJsFailed(int32_t errorCode)
{
    ADS_HILOGD(OHOS::Cloud::ADS_MODULE_JS_NAPI, "called");
    HandleScope handleScope(env_);
    if (jsConnectionObject_ == nullptr) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_JS_NAPI, "null jsConnectionObject_");
        return;
    }
    napi_value obj = jsConnectionObject_->GetNapiValue();
    if (!CheckTypeForNapiValue(env_, obj, napi_object)) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_JS_NAPI, "get obj failed");
        return;
    }
    napi_value method = nullptr;
    napi_get_named_property(env_, obj, "onFailed", &method);
    if (method == nullptr) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_JS_NAPI, "get onFailed failed");
        return;
    }
    napi_value argv[] = {CreateJsValue(env_, errorCode)};
    napi_call_function(env_, obj, method, ARGC_ONE, argv, nullptr);
    ADS_HILOGD(OHOS::Cloud::ADS_MODULE_JS_NAPI, "end");
}
} // namespace AdsExtension
} // namespace OHOS