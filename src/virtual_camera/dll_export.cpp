#ifdef _WIN32

#include <windows.h>
#include <objbase.h>
#include <initguid.h>
#include <strmif.h>
#include <uuids.h>
#include <cguid.h>
#include <olectl.h>
#include <iostream>
#include <string>

#include "virtual_camera/directshow_source_filter.h"

namespace virtual_camera {

// ============================================================================
// DLL 全局变量
// ============================================================================

HMODULE g_hModule = nullptr;
LONG g_cRef = 0;
LONG g_cLocks = 0;

// Filter 模板信息
const AMOVIESETUP_MEDIATYPE sudPinTypes[] = {
    { &MEDIATYPE_Video, &MEDIASUBTYPE_RGB24 },
    { &MEDIATYPE_Video, &MEDIASUBTYPE_RGB32 },
    { &MEDIATYPE_Video, &MEDIASUBTYPE_NV12 },
    { &MEDIATYPE_Video, &MEDIASUBTYPE_YUY2 },
    { &MEDIATYPE_Video, &MEDIASUBTYPE_MJPG }
};

const AMOVIESETUP_PIN sudPins[] = {
    {
        L"Output",              // Pin 名称
        FALSE,                  // 是否渲染
        TRUE,                   // 是否输出
        FALSE,                  // 是否允许零连接
        FALSE,                  // 是否允许多个连接
        &CLSID_NULL,            // Filter CLSID
        nullptr,                // Pin 名称
        sizeof(sudPinTypes) / sizeof(AMOVIESETUP_MEDIATYPE), // 媒体类型数量
        sudPinTypes             // 媒体类型数组
    }
};

const AMOVIESETUP_FILTER sudFilter = {
    &CLSID_PhoneCameraSourceFilter,  // Filter CLSID
    L"Phone Camera Bridge",           // Filter 名称
    MERIT_DO_NOT_USE,                 // 优先级
    1,                                // Pin 数量
    sudPins                           // Pin 数组
};

// ============================================================================
// CFactoryTemplate - Filter 工厂模板
// ============================================================================

class CFactoryTemplate {
public:
    const WCHAR* m_Name;
    const CLSID* m_ClsID;
    LPFNNewCOMObject m_lpfnNew;
    LPFNInitRoutine m_lpfnInit;
    const AMOVIESETUP_FILTER* m_pAMovieSetup_Filter;
    
    HRESULT CreateInstance(LPUNKNOWN pUnkOuter, REFIID riid, void** ppv) {
        if (m_lpfnNew == nullptr) {
            return CLASS_E_NOAGGREGATION;
        }
        
        IUnknown* pObj = (IUnknown*)m_lpfnNew(pUnkOuter, &m_cRef);
        if (pObj == nullptr) {
            return E_OUTOFMEMORY;
        }
        
        HRESULT hr = pObj->QueryInterface(riid, ppv);
        pObj->Release();
        return hr;
    }
};

// 工厂模板数组
CFactoryTemplate g_Templates[] = {
    {
        L"Phone Camera Bridge",
        &CLSID_PhoneCameraSourceFilter,
        CPhoneCameraSourceFilter::CreateInstance,
        nullptr,
        &sudFilter
    }
};

int g_cTemplates = sizeof(g_Templates) / sizeof(CFactoryTemplate);

// ============================================================================
// IClassFactory 实现
// ============================================================================

class CClassFactory : public IClassFactory {
public:
    CClassFactory(CFactoryTemplate* pTemplate)
        : m_pTemplate(pTemplate)
        , m_cRef(1)
    {
        InterlockedIncrement(&g_cLocks);
    }
    
    virtual ~CClassFactory() {
        InterlockedDecrement(&g_cLocks);
    }
    
    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (riid == IID_IUnknown || riid == IID_IClassFactory) {
            *ppv = static_cast<IClassFactory*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    
    STDMETHODIMP_(ULONG) AddRef() override {
        return InterlockedIncrement(&m_cRef);
    }
    
    STDMETHODIMP_(ULONG) Release() override {
        LONG cRef = InterlockedDecrement(&m_cRef);
        if (cRef == 0) {
            delete this;
        }
        return cRef;
    }
    
    // IClassFactory
    STDMETHODIMP CreateInstance(LPUNKNOWN pUnkOuter, REFIID riid, void** ppv) override {
        if (pUnkOuter != nullptr) {
            return CLASS_E_NOAGGREGATION;
        }
        return m_pTemplate->CreateInstance(pUnkOuter, riid, ppv);
    }
    
    STDMETHODIMP LockServer(BOOL fLock) override {
        if (fLock) {
            InterlockedIncrement(&g_cLocks);
        } else {
            InterlockedDecrement(&g_cLocks);
        }
        return S_OK;
    }
    
private:
    CFactoryTemplate* m_pTemplate;
    LONG m_cRef;
};

// ============================================================================
// 辅助函数
// ============================================================================

/**
 * @brief 设置注册表字符串值
 */
BOOL SetRegistryString(HKEY hKey, LPCWSTR lpszSubKey, LPCWSTR lpszValue) {
    HKEY hSubKey;
    LONG lResult = RegCreateKeyExW(
        hKey, lpszSubKey, 0, nullptr,
        REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &hSubKey, nullptr
    );
    
    if (lResult != ERROR_SUCCESS) {
        return FALSE;
    }
    
    lResult = RegSetValueExW(
        hSubKey, nullptr, 0, REG_SZ,
        (const BYTE*)lpszValue,
        (lstrlenW(lpszValue) + 1) * sizeof(WCHAR)
    );
    
    RegCloseKey(hSubKey);
    return lResult == ERROR_SUCCESS;
}

/**
 * @brief 设置注册表 DWORD 值
 */
BOOL SetRegistryDWORD(HKEY hKey, LPCWSTR lpszSubKey, LPCWSTR lpszValueName, DWORD dwValue) {
    HKEY hSubKey;
    LONG lResult = RegCreateKeyExW(
        hKey, lpszSubKey, 0, nullptr,
        REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &hSubKey, nullptr
    );
    
    if (lResult != ERROR_SUCCESS) {
        return FALSE;
    }
    
    lResult = RegSetValueExW(
        hSubKey, lpszValueName, 0, REG_DWORD,
        (const BYTE*)&dwValue, sizeof(DWORD)
    );
    
    RegCloseKey(hSubKey);
    return lResult == ERROR_SUCCESS;
}

/**
 * @brief 删除注册表键
 */
BOOL DeleteRegistryKey(HKEY hKey, LPCWSTR lpszSubKey) {
    return RegDeleteKeyW(hKey, lpszSubKey) == ERROR_SUCCESS;
}

/**
 * @brief CLSID 转字符串
 */
std::wstring CLSIDToString(REFCLSID clsid) {
    WCHAR wszCLSID[64];
    StringFromGUID2(clsid, wszCLSID, 64);
    return std::wstring(wszCLSID);
}

/**
 * @brief 获取 DLL 路径
 */
std::wstring GetDLLPath() {
    WCHAR wszPath[MAX_PATH];
    GetModuleFileNameW(g_hModule, wszPath, MAX_PATH);
    return std::wstring(wszPath);
}

// ============================================================================
// DLL 导出函数
// ============================================================================

/**
 * @brief DLL 入口点
 */
BOOL APIENTRY DllMain(HMODULE hModule, DWORD dwReason, LPVOID lpReserved) {
    switch (dwReason) {
        case DLL_PROCESS_ATTACH:
            g_hModule = hModule;
            DisableThreadLibraryCalls(hModule);
            break;
        case DLL_PROCESS_DETACH:
            break;
    }
    return TRUE;
}

/**
 * @brief 获取类工厂
 */
STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, LPVOID* ppv) {
    for (int i = 0; i < g_cTemplates; i++) {
        if (*g_Templates[i].m_ClsID == rclsid) {
            CClassFactory* pFactory = new CClassFactory(&g_Templates[i]);
            if (pFactory == nullptr) {
                return E_OUTOFMEMORY;
            }
            
            HRESULT hr = pFactory->QueryInterface(riid, ppv);
            pFactory->Release();
            return hr;
        }
    }
    return CLASS_E_CLASSNOTAVAILABLE;
}

/**
 * @brief 检查是否可以卸载
 */
STDAPI DllCanUnloadNow() {
    if (g_cRef == 0 && g_cLocks == 0) {
        return S_OK;
    }
    return S_FALSE;
}

/**
 * @brief 注册服务器
 */
STDAPI DllRegisterServer() {
    std::wstring wsCLSID = CLSIDToString(CLSID_PhoneCameraSourceFilter);
    std::wstring wsDLLPath = GetDLLPath();
    
    // 注册 CLSID
    std::wstring wsKey = L"CLSID\\" + wsCLSID;
    if (!SetRegistryString(HKEY_CLASSES_ROOT, wsKey.c_str(), L"Phone Camera Bridge")) {
        return E_FAIL;
    }
    
    // 注册 InprocServer32
    wsKey += L"\\InprocServer32";
    if (!SetRegistryString(HKEY_CLASSES_ROOT, wsKey.c_str(), wsDLLPath.c_str())) {
        return E_FAIL;
    }
    
    // 设置线程模型
    if (!SetRegistryString(HKEY_CLASSES_ROOT, wsKey.c_str(), L"Both")) {
        // 非致命错误
    }
    
    // 注册 DirectShow Filter
    wsKey = L"CLSID\\" + wsCLSID;
    
    // 注册 Filter 类别
    std::wstring wsCategoryKey = L"CLSID\\{860BB310-5D01-11d0-BD3B-00A0C911CE86}\\Instance\\" + wsCLSID;
    if (!SetRegistryString(HKEY_CLASSES_ROOT, wsCategoryKey.c_str(), L"Phone Camera Bridge")) {
        return E_FAIL;
    }
    
    // 设置 Filter 数据
    if (!SetRegistryString(HKEY_CLASSES_ROOT, wsCategoryKey.c_str(), L"Phone Camera Bridge")) {
        return E_FAIL;
    }
    
    // 设置 FriendlyName
    std::wstring wsFriendlyNameKey = wsCategoryKey + L"\\FriendlyName";
    HKEY hKey;
    if (RegCreateKeyExW(HKEY_CLASSES_ROOT, wsCategoryKey.c_str(), 0, nullptr,
                        REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS) {
        RegSetValueExW(hKey, L"FriendlyName", 0, REG_SZ,
                       (const BYTE*)L"Phone Camera Bridge",
                       sizeof(L"Phone Camera Bridge"));
        RegCloseKey(hKey);
    }
    
    // 设置 CLSID 值
    if (RegCreateKeyExW(HKEY_CLASSES_ROOT, wsCategoryKey.c_str(), 0, nullptr,
                        REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS) {
        RegSetValueExW(hKey, L"CLSID", 0, REG_SZ,
                       (const BYTE*)wsCLSID.c_str(),
                       (wsCLSID.length() + 1) * sizeof(WCHAR));
        RegCloseKey(hKey);
    }
    
    // 设置 Filter 数据（二进制）
    if (RegCreateKeyExW(HKEY_CLASSES_ROOT, wsCategoryKey.c_str(), 0, nullptr,
                        REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS) {
        RegSetValueExW(hKey, L"FilterData", 0, REG_BINARY,
                       (const BYTE*)&sudFilter, sizeof(sudFilter));
        RegCloseKey(hKey);
    }
    
    return S_OK;
}

/**
 * @brief 注销服务器
 */
STDAPI DllUnregisterServer() {
    std::wstring wsCLSID = CLSIDToString(CLSID_PhoneCameraSourceFilter);
    
    // 删除 Filter 类别注册
    std::wstring wsCategoryKey = L"CLSID\\{860BB310-5D01-11d0-BD3B-00A0C911CE86}\\Instance\\" + wsCLSID;
    DeleteRegistryKey(HKEY_CLASSES_ROOT, wsCategoryKey.c_str());
    
    // 删除 CLSID 注册
    std::wstring wsKey = L"CLSID\\" + wsCLSID;
    DeleteRegistryKey(HKEY_CLASSES_ROOT, (wsKey + L"\\InprocServer32").c_str());
    DeleteRegistryKey(HKEY_CLASSES_ROOT, wsKey.c_str());
    
    return S_OK;
}

} // namespace virtual_camera

#endif // _WIN32
