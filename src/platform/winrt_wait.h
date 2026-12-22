#pragma once
#include "windows_util.h"
#include <windows.foundation.h>
#include <wrl/client.h>
#include <wrl/event.h>
#include <wrl/wrappers/corewrappers.h>
#include <memory>

namespace dayapp {
// Waits for a Windows Runtime operation and takes its result. It blocks, so call it on a Worker,
// in COM's multithreaded apartment. Gives up, and cancels the operation, after milliseconds.
template <class T, class R> bool waitFor(ABI::Windows::Foundation::IAsyncOperation<T>* operation, R* result, DWORD milliseconds = 10000) {
    namespace Foundation = ABI::Windows::Foundation;
    if (!operation) return false;
    // The handler owns the event too, so an answer after giving up signals nothing freed.
    auto done = std::make_shared<Microsoft::WRL::Wrappers::Event>(CreateEventExW(nullptr, nullptr, CREATE_EVENT_MANUAL_RESET, EVENT_ALL_ACCESS));
    if (!done->IsValid()) return false;
    auto handler = Microsoft::WRL::Callback<Foundation::IAsyncOperationCompletedHandler<T>>(
        [done](Foundation::IAsyncOperation<T>*, Foundation::AsyncStatus) -> HRESULT { SetEvent(done->Get()); return S_OK; });
    if (!handler || FAILED(operation->put_Completed(handler.Get()))) return false;
    if (WaitForSingleObject(done->Get(), milliseconds) != WAIT_OBJECT_0) {
        Microsoft::WRL::ComPtr<Foundation::IAsyncInfo> info;
        if (SUCCEEDED(operation->QueryInterface(IID_PPV_ARGS(&info)))) info->Cancel();
        return false;
    }
    return SUCCEEDED(operation->GetResults(result));
}
inline std::wstring fromHString(HSTRING text) {
    UINT32 length = 0;
    const wchar_t* chars = text ? WindowsGetStringRawBuffer(text, &length) : nullptr;
    return chars ? std::wstring(chars, length) : std::wstring();
}
}
