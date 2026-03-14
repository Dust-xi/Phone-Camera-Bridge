#ifdef _WIN32

#include "virtual_camera/directshow_source_filter.h"
#include <initguid.h>
#include <uuids.h>
#include <dvdmedia.h>
#include <iostream>
#include <sstream>

namespace virtual_camera {

// ============================================================================
// CPhoneCameraOutputPin 实现
// ============================================================================

/**
 * @brief 构造函数
 */
CPhoneCameraOutputPin::CPhoneCameraOutputPin(
    CBaseFilter* pFilter,
    CCritSec* pLock,
    HRESULT* phr,
    LPCWSTR pPinName
)
    : CBaseOutputPin(NAME("PhoneCameraOutputPin"), pFilter, pLock, phr, pPinName)
    , m_frameDuration(333333) // 默认 30fps = 33.33ms
    , m_lastFrameTime(0)
{
}

/**
 * @brief 析构函数
 */
CPhoneCameraOutputPin::~CPhoneCameraOutputPin() {
}

/**
 * @brief 获取媒体类型
 * 
 * 提供支持的媒体类型列表，按优先级排序
 */
HRESULT CPhoneCameraOutputPin::GetMediaType(int iPosition, CMediaType* pMediaType) {
    CAutoLock lock(m_pLock);
    
    if (iPosition < 0) {
        return E_INVALIDARG;
    }
    
    if (iPosition > 4) {
        return VFW_S_NO_MORE_ITEMS;
    }
    
    // 设置主要类型为视频
    pMediaType->SetType(&MEDIATYPE_Video);
    pMediaType->SetFormatType(&FORMAT_VideoInfo);
    
    // 根据位置设置不同的子类型
    switch (iPosition) {
        case 0:
            // RGB24
            pMediaType->SetSubtype(&MEDIASUBTYPE_RGB24);
            break;
        case 1:
            // RGB32
            pMediaType->SetSubtype(&MEDIASUBTYPE_RGB32);
            break;
        case 2:
            // NV12
            pMediaType->SetSubtype(&MEDIASUBTYPE_NV12);
            break;
        case 3:
            // YUY2
            pMediaType->SetSubtype(&MEDIASUBTYPE_YUY2);
            break;
        case 4:
            // MJPEG
            pMediaType->SetSubtype(&MEDIASUBTYPE_MJPG);
            break;
        default:
            return VFW_S_NO_MORE_ITEMS;
    }
    
    // 创建 VIDEOINFOHEADER
    VIDEOINFOHEADER* pVih = (VIDEOINFOHEADER*)pMediaType->AllocFormatBuffer(sizeof(VIDEOINFOHEADER));
    if (pVih == nullptr) {
        return E_OUTOFMEMORY;
    }
    
    ZeroMemory(pVih, sizeof(VIDEOINFOHEADER));
    
    // 设置视频信息
    pVih->rcSource.left = 0;
    pVih->rcSource.top = 0;
    pVih->rcSource.right = m_videoFormat.width;
    pVih->rcSource.bottom = m_videoFormat.height;
    pVih->rcTarget = pVih->rcSource;
    
    // 计算帧率
    pVih->AvgTimePerFrame = (REFERENCE_TIME)(10000000.0 / m_videoFormat.fps);
    
    // 设置位图信息
    BITMAPINFOHEADER* pBmi = &pVih->bmiHeader;
    pBmi->biSize = sizeof(BITMAPINFOHEADER);
    pBmi->biWidth = m_videoFormat.width;
    pBmi->biHeight = m_videoFormat.height;
    pBmi->biPlanes = 1;
    pBmi->biBitCount = m_videoFormat.bit_count;
    pBmi->biCompression = BI_RGB;
    pBmi->biSizeImage = DIBSIZE(*pBmi);
    
    // 设置样本大小
    pMediaType->SetSampleSize(pBmi->biSizeImage);
    pMediaType->SetTemporalCompression(FALSE);
    
    return S_OK;
}

/**
 * @brief 检查媒体类型
 */
HRESULT CPhoneCameraOutputPin::CheckMediaType(const CMediaType* pMediaType) {
    CAutoLock lock(m_pLock);
    
    // 检查主要类型
    if (*pMediaType->Type() != MEDIATYPE_Video) {
        return E_INVALIDARG;
    }
    
    // 检查格式类型
    if (*pMediaType->FormatType() != FORMAT_VideoInfo) {
        return E_INVALIDARG;
    }
    
    // 检查子类型
    const GUID* pSubtype = pMediaType->Subtype();
    if (*pSubtype != MEDIASUBTYPE_RGB24 &&
        *pSubtype != MEDIASUBTYPE_RGB32 &&
        *pSubtype != MEDIASUBTYPE_NV12 &&
        *pSubtype != MEDIASUBTYPE_YUY2 &&
        *pSubtype != MEDIASUBTYPE_MJPG) {
        return E_INVALIDARG;
    }
    
    // 检查视频格式
    VIDEOINFOHEADER* pVih = (VIDEOINFOHEADER*)pMediaType->Format();
    if (pVih == nullptr) {
        return E_INVALIDARG;
    }
    
    // 验证分辨率
    if (pVih->bmiHeader.biWidth != (LONG)m_videoFormat.width ||
        abs(pVih->bmiHeader.biHeight) != (LONG)m_videoFormat.height) {
        // 允许不同的分辨率，但记录下来
        m_videoFormat.width = pVih->bmiHeader.biWidth;
        m_videoFormat.height = abs(pVih->bmiHeader.biHeight);
    }
    
    return S_OK;
}

/**
 * @brief 设置媒体类型
 */
HRESULT CPhoneCameraOutputPin::SetMediaType(const CMediaType* pMediaType) {
    HRESULT hr = CBaseOutputPin::SetMediaType(pMediaType);
    if (FAILED(hr)) {
        return hr;
    }
    
    // 更新视频格式
    VIDEOINFOHEADER* pVih = (VIDEOINFOHEADER*)pMediaType->Format();
    if (pVih != nullptr) {
        m_videoFormat.width = pVih->bmiHeader.biWidth;
        m_videoFormat.height = abs(pVih->bmiHeader.biHeight);
        m_frameDuration = pVih->AvgTimePerFrame;
        
        // 根据子类型设置位深
        if (*pMediaType->Subtype() == MEDIASUBTYPE_RGB24) {
            m_videoFormat.bit_count = 24;
        } else if (*pMediaType->Subtype() == MEDIASUBTYPE_RGB32) {
            m_videoFormat.bit_count = 32;
        } else if (*pMediaType->Subtype() == MEDIASUBTYPE_NV12) {
            m_videoFormat.bit_count = 12;
        } else if (*pMediaType->Subtype() == MEDIASUBTYPE_YUY2) {
            m_videoFormat.bit_count = 16;
        }
    }
    
    return S_OK;
}

/**
 * @brief 决定缓冲区大小
 */
HRESULT CPhoneCameraOutputPin::DecideBufferSize(
    IMemAllocator* pAlloc,
    ALLOCATOR_PROPERTIES* ppropInputRequest
) {
    CAutoLock lock(m_pLock);
    
    ALLOCATOR_PROPERTIES actual;
    
    // 计算帧大小
    LONG frameSize = m_videoFormat.width * m_videoFormat.height * (m_videoFormat.bit_count / 8);
    
    // 设置缓冲区属性
    ppropInputRequest->cbBuffer = frameSize;
    ppropInputRequest->cBuffers = 3; // 三缓冲
    ppropInputRequest->cbAlign = 1;
    ppropInputRequest->cbPrefix = 0;
    
    // 提交分配器
    HRESULT hr = pAlloc->SetProperties(ppropInputRequest, &actual);
    if (FAILED(hr)) {
        return hr;
    }
    
    // 验证实际属性
    if (actual.cbBuffer < ppropInputRequest->cbBuffer) {
        return E_FAIL;
    }
    
    return S_OK;
}

/**
 * @brief 通知连接完成
 */
HRESULT CPhoneCameraOutputPin::CompleteConnect(IPin* pReceivePin) {
    return CBaseOutputPin::CompleteConnect(pReceivePin);
}

/**
 * @brief 断开连接
 */
HRESULT CPhoneCameraOutputPin::BreakConnect() {
    return CBaseOutputPin::BreakConnect();
}

/**
 * @brief 激活
 */
HRESULT CPhoneCameraOutputPin::Active() {
    return CBaseOutputPin::Active();
}

/**
 * @brief 停用
 */
HRESULT CPhoneCameraOutputPin::Inactive() {
    return CBaseOutputPin::Inactive();
}

/**
 * @brief 推送视频帧
 */
HRESULT CPhoneCameraOutputPin::DeliverFrame(const VideoFrameData& frame) {
    if (!IsConnected()) {
        return VFW_E_NOT_CONNECTED;
    }
    
    // 获取样本
    IMediaSample* pSample = nullptr;
    HRESULT hr = GetDeliveryBuffer(&pSample, nullptr, nullptr, 0);
    if (FAILED(hr)) {
        return hr;
    }
    
    // 设置样本属性
    BYTE* pBuffer = nullptr;
    hr = pSample->GetPointer(&pBuffer);
    if (FAILED(hr)) {
        pSample->Release();
        return hr;
    }
    
    // 复制帧数据
    LONG bufferSize = pSample->GetSize();
    LONG copySize = min((LONG)frame.data.size(), bufferSize);
    memcpy(pBuffer, frame.data.data(), copySize);
    
    // 设置时间戳
    REFERENCE_TIME startTime = frame.timestamp * 10000; // 转换为 100ns 单位
    REFERENCE_TIME endTime = startTime + m_frameDuration;
    pSample->SetTime(&startTime, &endTime);
    
    // 设置同步点
    pSample->SetSyncPoint(TRUE);
    pSample->SetPreroll(FALSE);
    pSample->SetActualDataLength(copySize);
    
    // 传递样本
    hr = Deliver(pSample);
    
    pSample->Release();
    return hr;
}

/**
 * @brief 设置视频格式
 */
void CPhoneCameraOutputPin::SetVideoFormat(const VideoFormatConfig& config) {
    m_videoFormat = config;
    m_frameDuration = (REFERENCE_TIME)(10000000.0 / config.fps);
}

// ============================================================================
// CPhoneCameraSourceFilter 实现
// ============================================================================

/**
 * @brief 创建实例
 */
CUnknown* WINAPI CPhoneCameraSourceFilter::CreateInstance(LPUNKNOWN pUnk, HRESULT* phr) {
    CPhoneCameraSourceFilter* pFilter = new CPhoneCameraSourceFilter(pUnk, phr);
    if (pFilter == nullptr) {
        *phr = E_OUTOFMEMORY;
    }
    return pFilter;
}

/**
 * @brief 构造函数
 */
CPhoneCameraSourceFilter::CPhoneCameraSourceFilter(LPUNKNOWN pUnk, HRESULT* phr)
    : CBaseFilter(NAME("PhoneCameraSourceFilter"), pUnk, &m_csFilter, CLSID_PhoneCameraSourceFilter)
    , m_pOutputPin(nullptr)
    , m_running(false)
    , m_paused(false)
    , m_startTime(0)
{
    // 创建输出 Pin
    m_pOutputPin = new CPhoneCameraOutputPin(this, &m_csFilter, phr, L"Output");
    if (m_pOutputPin == nullptr) {
        *phr = E_OUTOFMEMORY;
    }
}

/**
 * @brief 析构函数
 */
CPhoneCameraSourceFilter::~CPhoneCameraSourceFilter() {
    Stop();
    
    if (m_pOutputPin != nullptr) {
        delete m_pOutputPin;
        m_pOutputPin = nullptr;
    }
}

/**
 * @brief 获取 Pin 数量
 */
int CPhoneCameraSourceFilter::GetPinCount() {
    return 1;
}

/**
 * @brief 获取 Pin
 */
CBasePin* CPhoneCameraSourceFilter::GetPin(int n) {
    if (n == 0) {
        return m_pOutputPin;
    }
    return nullptr;
}

/**
 * @brief 暂停
 */
STDMETHODIMP CPhoneCameraSourceFilter::Pause() {
    CAutoLock lock(&m_csFilter);
    
    if (m_State == State_Paused) {
        return S_OK;
    }
    
    HRESULT hr = CBaseFilter::Pause();
    if (FAILED(hr)) {
        return hr;
    }
    
    m_paused = true;
    m_frameCV.notify_all();
    
    return S_OK;
}

/**
 * @brief 停止
 */
STDMETHODIMP CPhoneCameraSourceFilter::Stop() {
    CAutoLock lock(&m_csFilter);
    
    m_running = false;
    m_paused = false;
    m_frameCV.notify_all();
    
    if (m_frameThread.joinable()) {
        m_frameThread.join();
    }
    
    // 清空帧队列
    {
        std::lock_guard<std::mutex> frameLock(m_frameMutex);
        while (!m_frameQueue.empty()) {
            m_frameQueue.pop();
        }
    }
    
    return CBaseFilter::Stop();
}

/**
 * @brief 运行
 */
STDMETHODIMP CPhoneCameraSourceFilter::Run(REFERENCE_TIME tStart) {
    CAutoLock lock(&m_csFilter);
    
    if (m_State == State_Running) {
        return S_OK;
    }
    
    m_startTime = tStart;
    m_running = true;
    m_paused = false;
    
    // 启动帧处理线程
    if (!m_frameThread.joinable()) {
        m_frameThread = std::thread(&CPhoneCameraSourceFilter::FrameThread, this);
    }
    
    m_frameCV.notify_all();
    
    return CBaseFilter::Run(tStart);
}

/**
 * @brief 获取状态
 */
STDMETHODIMP CPhoneCameraSourceFilter::GetState(DWORD dwMilliSecsTimeout, FILTER_STATE* pState) {
    *pState = m_State;
    return S_OK;
}

/**
 * @brief 推送视频帧
 */
HRESULT CPhoneCameraSourceFilter::PushFrame(const VideoFrameData& frame) {
    if (!m_running) {
        return VFW_E_WRONG_STATE;
    }
    
    {
        std::lock_guard<std::mutex> lock(m_frameMutex);
        
        // 限制队列大小
        if (m_frameQueue.size() >= 5) {
            m_frameQueue.pop();
        }
        
        m_frameQueue.push(frame);
    }
    
    m_frameCV.notify_one();
    return S_OK;
}

/**
 * @brief 设置帧缓冲区
 */
void CPhoneCameraSourceFilter::SetFrameBuffer(std::shared_ptr<video::FrameBuffer> buffer) {
    m_frameBuffer = buffer;
}

/**
 * @brief 设置视频格式
 */
void CPhoneCameraSourceFilter::SetVideoFormat(const VideoFormatConfig& config) {
    m_videoFormat = config;
    if (m_pOutputPin != nullptr) {
        m_pOutputPin->SetVideoFormat(config);
    }
}

/**
 * @brief 帧处理线程
 */
void CPhoneCameraSourceFilter::FrameThread() {
    while (m_running) {
        VideoFrameData frame;
        
        // 从缓冲区获取帧
        if (m_frameBuffer) {
            video::DecodedFrame decodedFrame;
            if (m_frameBuffer->waitForFrame(decodedFrame, 100)) {
                frame.data = decodedFrame.data;
                frame.width = decodedFrame.width;
                frame.height = decodedFrame.height;
                frame.timestamp = decodedFrame.timestamp;
                frame.stride = decodedFrame.stride;
            }
        } else {
            // 从内部队列获取帧
            std::unique_lock<std::mutex> lock(m_frameMutex);
            m_frameCV.wait_for(lock, std::chrono::milliseconds(100), [this] {
                return !m_frameQueue.empty() || !m_running;
            });
            
            if (!m_running) {
                break;
            }
            
            if (m_frameQueue.empty()) {
                continue;
            }
            
            frame = m_frameQueue.front();
            m_frameQueue.pop();
        }
        
        // 检查暂停状态
        if (m_paused) {
            std::unique_lock<std::mutex> lock(m_frameMutex);
            m_frameCV.wait(lock, [this] { return !m_paused || !m_running; });
            if (!m_running) {
                break;
            }
        }
        
        // 推送帧到输出 Pin
        if (frame.isValid() && m_pOutputPin != nullptr && m_pOutputPin->IsConnected()) {
            m_pOutputPin->DeliverFrame(frame);
        }
    }
}

/**
 * @brief 创建媒体类型
 */
HRESULT CPhoneCameraSourceFilter::CreateMediaType(CMediaType* pMediaType, const VideoFormatConfig& config) {
    if (pMediaType == nullptr) {
        return E_POINTER;
    }
    
    pMediaType->SetType(&MEDIATYPE_Video);
    pMediaType->SetSubtype(&MEDIASUBTYPE_RGB24);
    pMediaType->SetFormatType(&FORMAT_VideoInfo);
    
    VIDEOINFOHEADER* pVih = (VIDEOINFOHEADER*)pMediaType->AllocFormatBuffer(sizeof(VIDEOINFOHEADER));
    if (pVih == nullptr) {
        return E_OUTOFMEMORY;
    }
    
    ZeroMemory(pVih, sizeof(VIDEOINFOHEADER));
    pVih->rcSource.right = config.width;
    pVih->rcSource.bottom = config.height;
    pVih->rcTarget = pVih->rcSource;
    pVih->AvgTimePerFrame = (REFERENCE_TIME)(10000000.0 / config.fps);
    
    BITMAPINFOHEADER* pBmi = &pVih->bmiHeader;
    pBmi->biSize = sizeof(BITMAPINFOHEADER);
    pBmi->biWidth = config.width;
    pBmi->biHeight = config.height;
    pBmi->biPlanes = 1;
    pBmi->biBitCount = config.bit_count;
    pBmi->biCompression = BI_RGB;
    pBmi->biSizeImage = config.width * config.height * (config.bit_count / 8);
    
    pMediaType->SetSampleSize(pBmi->biSizeImage);
    pMediaType->SetTemporalCompression(FALSE);
    
    return S_OK;
}

// ============================================================================
// DirectShowVirtualCamera 实现
// ============================================================================

/**
 * @brief 构造函数
 */
DirectShowVirtualCamera::DirectShowVirtualCamera(const VirtualCameraConfig& config)
    : VirtualCameraBase(config)
    , m_pSourceFilter(nullptr)
    , m_pGraphBuilder(nullptr)
    , m_pMediaControl(nullptr)
    , m_pMediaEvent(nullptr)
    , m_initialized(false)
    , m_running(false)
{
}

/**
 * @brief 析构函数
 */
DirectShowVirtualCamera::~DirectShowVirtualCamera() {
    stop();
    
    if (m_pSourceFilter != nullptr) {
        m_pSourceFilter->Release();
        m_pSourceFilter = nullptr;
    }
    
    DestroyFilterGraph();
}

/**
 * @brief 初始化虚拟摄像头
 */
bool DirectShowVirtualCamera::initialize() {
    if (m_initialized) {
        return true;
    }
    
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) {
        setLastError("COM 初始化失败");
        return false;
    }
    
    // 创建 Source Filter
    HRESULT phr = S_OK;
    m_pSourceFilter = new CPhoneCameraSourceFilter(nullptr, &phr);
    if (FAILED(phr) || m_pSourceFilter == nullptr) {
        setLastError("创建 Source Filter 失败");
        return false;
    }
    
    // 设置视频格式
    VideoFormatConfig videoConfig;
    videoConfig.width = config_.width;
    videoConfig.height = config_.height;
    videoConfig.fps = config_.fps;
    m_pSourceFilter->SetVideoFormat(videoConfig);
    
    // 设置帧缓冲区
    if (frame_buffer_) {
        m_pSourceFilter->SetFrameBuffer(frame_buffer_);
    }
    
    m_initialized = true;
    return true;
}

/**
 * @brief 启动虚拟摄像头
 */
bool DirectShowVirtualCamera::start() {
    if (!m_initialized) {
        if (!initialize()) {
            return false;
        }
    }
    
    if (m_running) {
        return true;
    }
    
    m_running = true;
    return true;
}

/**
 * @brief 停止虚拟摄像头
 */
void DirectShowVirtualCamera::stop() {
    m_running = false;
    
    if (m_pSourceFilter != nullptr) {
        m_pSourceFilter->Stop();
    }
}

/**
 * @brief 推送视频帧
 */
bool DirectShowVirtualCamera::pushFrame(const video::DecodedFrame& frame) {
    if (!m_running || m_pSourceFilter == nullptr) {
        return false;
    }
    
    VideoFrameData frameData;
    frameData.data = frame.data;
    frameData.width = frame.width;
    frameData.height = frame.height;
    frameData.timestamp = frame.timestamp;
    frameData.stride = frame.stride;
    
    HRESULT hr = m_pSourceFilter->PushFrame(frameData);
    return SUCCEEDED(hr);
}

/**
 * @brief 检查是否正在运行
 */
bool DirectShowVirtualCamera::isRunning() const {
    return m_running;
}

/**
 * @brief 获取设备路径
 */
std::string DirectShowVirtualCamera::getDevicePath() const {
    return "@device:sw:" + std::string(CLSID_PhoneCameraSourceFilter.Data1, 
        CLSID_PhoneCameraSourceFilter.Data1 + sizeof(CLSID_PhoneCameraSourceFilter.Data1));
}

/**
 * @brief 创建 Filter 图
 */
bool DirectShowVirtualCamera::CreateFilterGraph() {
    HRESULT hr = CoCreateInstance(
        CLSID_FilterGraph,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_IGraphBuilder,
        (void**)&m_pGraphBuilder
    );
    
    if (FAILED(hr)) {
        setLastError("创建 Filter Graph 失败");
        return false;
    }
    
    // 获取控制接口
    hr = m_pGraphBuilder->QueryInterface(IID_IMediaControl, (void**)&m_pMediaControl);
    if (FAILED(hr)) {
        DestroyFilterGraph();
        setLastError("获取 Media Control 接口失败");
        return false;
    }
    
    hr = m_pGraphBuilder->QueryInterface(IID_IMediaEvent, (void**)&m_pMediaEvent);
    if (FAILED(hr)) {
        DestroyFilterGraph();
        setLastError("获取 Media Event 接口失败");
        return false;
    }
    
    return true;
}

/**
 * @brief 销毁 Filter 图
 */
void DirectShowVirtualCamera::DestroyFilterGraph() {
    if (m_pMediaControl != nullptr) {
        m_pMediaControl->Release();
        m_pMediaControl = nullptr;
    }
    
    if (m_pMediaEvent != nullptr) {
        m_pMediaEvent->Release();
        m_pMediaEvent = nullptr;
    }
    
    if (m_pGraphBuilder != nullptr) {
        m_pGraphBuilder->Release();
        m_pGraphBuilder = nullptr;
    }
}

/**
 * @brief 注册 Filter
 */
bool DirectShowVirtualCamera::RegisterFilter() {
    // 注册逻辑在 DLL 导出中实现
    return true;
}

/**
 * @brief 注销 Filter
 */
bool DirectShowVirtualCamera::UnregisterFilter() {
    // 注销逻辑在 DLL 导出中实现
    return true;
}

} // namespace virtual_camera

#endif // _WIN32
