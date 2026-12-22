#include "share.h"
#include <shlobj.h>
#include <shobjidl.h>
#include <wrl/client.h>

namespace dayapp {
bool shareFiles(HWND owner, const std::vector<std::wstring>& paths) {
    std::vector<PIDLIST_ABSOLUTE> items;
    for (const auto& path : paths) {
        PIDLIST_ABSOLUTE item = nullptr;
        if (SUCCEEDED(SHParseDisplayName(path.c_str(), nullptr, &item, 0, nullptr)) && item) items.push_back(item);
    }
    bool shared = false;
    Microsoft::WRL::ComPtr<IShellItemArray> array;
    Microsoft::WRL::ComPtr<IContextMenu> menu;
    if (!items.empty() && SUCCEEDED(SHCreateShellItemArrayFromIDLists(static_cast<UINT>(items.size()), const_cast<LPCITEMIDLIST*>(reinterpret_cast<const LPCITEMIDLIST*>(items.data())), &array)) &&
        SUCCEEDED(array->BindToHandler(nullptr, BHID_SFUIObject, IID_PPV_ARGS(&menu)))) {
        // Some handlers answer a verb only after building their menu.
        HMENU popup = CreatePopupMenu();
        if (popup && SUCCEEDED(menu->QueryContextMenu(popup, 0, 1, 0x7FFF, CMF_NORMAL))) {
            CMINVOKECOMMANDINFOEX invoke{}; invoke.cbSize = sizeof(invoke); invoke.fMask = CMIC_MASK_UNICODE; invoke.hwnd = owner;
            invoke.lpVerb = "Windows.ModernShare"; invoke.lpVerbW = L"Windows.ModernShare"; invoke.nShow = SW_SHOWNORMAL;
            shared = SUCCEEDED(menu->InvokeCommand(reinterpret_cast<CMINVOKECOMMANDINFO*>(&invoke)));
        }
        if (popup) DestroyMenu(popup);
    }
    for (auto item : items) CoTaskMemFree(item);
    return shared;
}
}
