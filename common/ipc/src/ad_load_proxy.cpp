/*
 * Copyright (c) 2023 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "ad_load_proxy.h"
#include "ad_inner_error_code.h"
#include "ad_constant.h"
#include "ad_hilog_wreapper.h"
#include "errors.h"
#include "iad_load_callback.h"

namespace OHOS {
namespace Cloud {
const std::u16string AD_LOAD_INTERFACE_TOKEN = u"com.ohos.AdsCoreService";
const std::u16string API_SERVICE_INTERFACE_TOKEN = u"com.ohos.AdsApiService";

// UTF-8 encoding rules, reference to RFC 3629
constexpr uint32_t UTF8_ONE_BYTE_MAX = 0x7F; // 0xxxxxxx: ASCII
constexpr unsigned char UTF8_TWO_BYTE_LEAD_MASK = 0xE0; // 110xxxxx: 2-byte sequence
constexpr unsigned char UTF8_TWO_BYTE_LEAD_MARK = 0xC0;
constexpr uint32_t UTF8_TWO_BYTE_MIN_CODE_POINT = 0x80;
constexpr size_t UTF8_TWO_BYTE_FOLLOW_NUM = 1;
constexpr unsigned char UTF8_THREE_BYTE_LEAD_MASK = 0xF0; // 1110xxxx: 3-byte sequence
constexpr unsigned char UTF8_THREE_BYTE_LEAD_MARK = 0xE0;
constexpr uint32_t UTF8_THREE_BYTE_MIN_CODE_POINT = 0x800;
constexpr size_t UTF8_THREE_BYTE_FOLLOW_NUM = 2;
constexpr unsigned char UTF8_FOUR_BYTE_LEAD_MASK = 0xF8; // 11110xxx: 4-byte sequence
constexpr unsigned char UTF8_FOUR_BYTE_LEAD_MARK = 0xF0;
constexpr uint32_t UTF8_FOUR_BYTE_MIN_CODE_POINT = 0x10000;
constexpr size_t UTF8_FOUR_BYTE_FOLLOW_NUM = 3;
constexpr unsigned char UTF8_CONTINUATION_MASK = 0xC0; // 10xxxxxx: continuation byte
constexpr unsigned char UTF8_CONTINUATION_MARK = 0x80;
constexpr uint32_t UTF8_CODE_POINT_MASK = 0x3F; // payload bits of a lead byte
constexpr uint32_t UTF8_CONTINUATION_BITS = 6; // payload bits of a continuation byte
constexpr uint32_t UTF8_MAX_CODE_POINT = 0x10FFFF; // max code point of Unicode
constexpr uint32_t UTF16_SURROGATE_MIN = 0xD800; // reserved for UTF-16 surrogate pairs
constexpr uint32_t UTF16_SURROGATE_MAX = 0xDFFF;

static bool IsValidUtf8(const std::string &str)
{
    size_t index = 0;
    size_t length = str.length();
    while (index < length) {
        unsigned char ch = static_cast<unsigned char>(str[index]);
        size_t followCount = 0;
        uint32_t minCodePoint = 0;
        if (ch <= UTF8_ONE_BYTE_MAX) { // 0xxxxxxx: ASCII
            index++;
            continue;
        } else if ((ch & UTF8_TWO_BYTE_LEAD_MASK) == UTF8_TWO_BYTE_LEAD_MARK) {
            followCount = UTF8_TWO_BYTE_FOLLOW_NUM;
            minCodePoint = UTF8_TWO_BYTE_MIN_CODE_POINT;
        } else if ((ch & UTF8_THREE_BYTE_LEAD_MASK) == UTF8_THREE_BYTE_LEAD_MARK) {
            followCount = UTF8_THREE_BYTE_FOLLOW_NUM;
            minCodePoint = UTF8_THREE_BYTE_MIN_CODE_POINT;
        } else if ((ch & UTF8_FOUR_BYTE_LEAD_MASK) == UTF8_FOUR_BYTE_LEAD_MARK) {
            followCount = UTF8_FOUR_BYTE_FOLLOW_NUM;
            minCodePoint = UTF8_FOUR_BYTE_MIN_CODE_POINT;
        } else {
            return false; // invalid lead byte, e.g. truncated continuation byte
        }
        if (index + followCount >= length) {
            return false; // sequence truncated at end of string
        }
        uint32_t codePoint = ch & (UTF8_CODE_POINT_MASK >> followCount);
        for (size_t i = 1; i <= followCount; i++) {
            unsigned char follow = static_cast<unsigned char>(str[index + i]);
            if ((follow & UTF8_CONTINUATION_MASK) != UTF8_CONTINUATION_MARK) {
                return false; // not a 10xxxxxx continuation byte
            }
            codePoint = (codePoint << UTF8_CONTINUATION_BITS) + (follow & UTF8_CODE_POINT_MASK);
        }
        if (codePoint < minCodePoint || codePoint > UTF8_MAX_CODE_POINT ||
            (codePoint >= UTF16_SURROGATE_MIN && codePoint <= UTF16_SURROGATE_MAX)) {
            return false; // overlong encoding / out of Unicode range / UTF-16 surrogate
        }
        index += followCount + 1;
    }
    return true;
}

inline std::u16string Str8ToStr16(const std::string &str)
{
    ADS_HILOGI(OHOS::Cloud::ADS_MODULE_SERVICE, "Str8ToStr16");
    if (!IsValidUtf8(str)) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_SERVICE, "Invalid UTF-8 input, conversion failed");
        return u"";
    }
    std::wstring_convert<std::codecvt_utf8_utf16<char16_t>, char16_t> convert;
    std::u16string result = convert.from_bytes(str);
    return result;
}

ErrCode AdLoadSendRequestProxy::SendAdLoadRequest(const sptr<AdRequestData> &requestData,
    const sptr<IAdLoadCallback> &callback, int32_t loadAdType)
{
    if (callback == nullptr) {
        ADS_HILOGI(OHOS::Cloud::ADS_MODULE_SERVICE, "callback is null");
        return ERR_AD_COMMON_NAPI_CALLBACK_NULL_ERROR;
    }
    MessageParcel data;
    if (!data.WriteInterfaceToken(AD_LOAD_INTERFACE_TOKEN)) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_SERVICE, "failed to WriteInterfaceToken");
        return ERR_AD_COMMON_AD_WRITE_PARCEL_ERROR;
    }
    if (!data.WriteRemoteObject(callback->AsObject())) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_SERVICE, "failed to WriteRemoteObject");
        return ERR_AD_COMMON_AD_WRITE_PARCEL_ERROR;
    }
    if (!data.WriteString16(Str8ToStr16(requestData->adRequest))) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_SERVICE, "failed to adRequest");
        return ERR_AD_COMMON_AD_WRITE_PARCEL_ERROR;
    }
    if (!data.WriteString16(Str8ToStr16(requestData->adOption))) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_SERVICE, "failed to adOption");
        return ERR_AD_COMMON_AD_WRITE_PARCEL_ERROR;
    }
    if (!data.WriteString16(Str8ToStr16(requestData->collection))) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_SERVICE, "failed to collection");
        return ERR_AD_COMMON_AD_WRITE_PARCEL_ERROR;
    }
    return SendAdLoadIpcRequest(loadAdType, data);
}

ErrCode AdLoadSendRequestProxy::SendAdLoadIpcRequest(int32_t code, MessageParcel &data)
{
    MessageParcel reply;
    MessageOption option(MessageOption::TF_SYNC);
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_SERVICE, "remote is nullptr");
        return ERR_AD_COMMON_AD_SA_REMOTE_OBJECT_ERROR;
    }
    ErrCode result = remote->SendRequest(static_cast<uint32_t>(code), data, reply, option);
    ADS_HILOGI(OHOS::Cloud::ADS_MODULE_SERVICE, "AdLoadSendRequestProxy SendRequest result = %{public}d", result);
    if (result != ERR_OK) {
        ADS_HILOGW(OHOS::Cloud::ADS_MODULE_SERVICE, "failed to SendRequest, code = %{public}d, result = %{public}d",
            code, result);
        return ERR_AD_COMMON_SEND_REQUEST_ERROR;
    }
    return result;
}

void AdRequestBodySendProxy::SendAdBodyRequest(const sptr<AdRequestData> &data, const sptr<IAdRequestBody> &callback)
{
    if (callback == nullptr) {
        ADS_HILOGW(OHOS::Cloud::ADS_MODULE_SERVICE, "callback is null");
        return;
    }
    MessageParcel dataParcel;
    if (!dataParcel.WriteInterfaceToken(API_SERVICE_INTERFACE_TOKEN)) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_SERVICE, "failed to WriteInterfaceToken");
        return;
    }
    if (!dataParcel.WriteRemoteObject(callback->AsObject())) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_SERVICE, "failed to WriteRemoteObject");
        return;
    }
    if (!dataParcel.WriteString16(Str8ToStr16(data->adRequest))) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_SERVICE, "failed to adRequest");
        return;
    }
    if (!dataParcel.WriteString16(Str8ToStr16(data->adOption))) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_SERVICE, "failed to adOption");
        return;
    }
    MessageParcel reply;
    MessageOption option(MessageOption::TF_SYNC);
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        ADS_HILOGE(OHOS::Cloud::ADS_MODULE_SERVICE, "remote is nullptr");
        return;
    }
    ErrCode result = remote->SendRequest(static_cast<uint32_t>(IAdRequestBody::Message::REQUEST_BODY_CODE), dataParcel,
        reply, option);
    ADS_HILOGD(OHOS::Cloud::ADS_MODULE_SERVICE, "AdRequestBodySendProxy SendRequest result = %{public}d", result);
}
} // namespace Cloud
} // namespace OHOS