# Phone Camera Bridge - 开发文档

## 项目概述

Phone Camera Bridge 是一个让没有摄像头的电脑设备通过网络连接使用手机/平板摄像头的解决方案。系统由电脑端服务程序和移动端客户端组成。

## 系统架构

```
┌─────────────────┐         网络(USB/WiFi)         ┌─────────────────┐
│     电脑端      │ ◄─────────────────────────────► │   移动设备端    │
│  (虚拟摄像头)   │                                 │  (摄像头服务)   │
└─────────────────┘                                 └─────────────────┘
```

### 数据流架构

```
┌──────────────┐    WiFi/USB    ┌─────────────────┐
│  手机 App    │ ──────────────►│  TCP Server     │
│ (摄像头采集) │   H.264/JPEG   │ (StreamReceiver)│
└──────────────┘                └────────┬────────┘
                                         │
                                         ▼
                                ┌─────────────────┐
                                │  VideoDecoder   │
                                │   (FFmpeg)      │
                                └────────┬────────┘
                                         │
                                         ▼
                                ┌─────────────────┐
                                │  FrameBuffer    │
                                │  (线程安全队列)  │
                                └────────┬────────┘
                                         │
                                         ▼
                                ┌─────────────────┐
                                │ VirtualCamera   │
                                │ (DirectShow)    │
                                └─────────────────┘
                                         │
                                         ▼
                                ┌─────────────────┐
                                │  其他应用程序   │
                                │ (Zoom/Teams等)  │
                                └─────────────────┘
```

## 项目结构

```
g:\Phtone_Video\
├── CMakeLists.txt                    # CMake 构建配置
├── DEVELOPMENT.md                    # 开发文档
├── include/
│   ├── network/
│   │   └── stream_receiver.h         # 网络接收器头文件
│   ├── video/
│   │   ├── video_decoder.h           # 视频解码器头文件
│   │   └── frame_buffer.h            # 帧缓冲区头文件
│   └── virtual_camera/
│       ├── virtual_camera_base.h     # 虚拟摄像头基类
│       └── directshow_source_filter.h # DirectShow Filter 头文件
├── src/
│   ├── main.cpp                      # 主程序入口
│   ├── network/
│   │   └── stream_receiver.cpp       # 网络接收实现
│   ├── video/
│   │   ├── video_decoder.cpp         # FFmpeg 解码实现
│   │   └── frame_buffer.cpp          # 帧缓冲实现
│   └── virtual_camera/
│       ├── virtual_camera_base.cpp   # 虚拟摄像头实现
│       ├── directshow_source_filter.cpp # DirectShow Filter 实现
│       └── dll_export.cpp            # DLL 导出和注册
└── mobile/
    ├── android/
    │   └── PhoneCameraBridge/        # Android 完整项目
    │       ├── app/
    │       │   ├── src/main/
    │       │   │   ├── java/.../
    │       │   │   │   ├── MainActivity.java
    │       │   │   │   ├── ForegroundStreamActivity.java
    │       │   │   │   ├── service/BackgroundCameraService.java
    │       │   │   │   ├── network/StreamSender.java
    │       │   │   │   └── receiver/
    │       │   │   ├── res/
    │       │   │   └── AndroidManifest.xml
    │       │   └── build.gradle
    │       └── settings.gradle
    └── ios/
        └── CameraStreamManager.swift # iOS 客户端
```

## 核心技术组件

### 1. 网络传输模块

**文件**: `include/network/stream_receiver.h`, `src/network/stream_receiver.cpp`

**功能**:
- 使用 TCP Socket 接收视频流
- 自定义协议格式，包含魔数校验、时间戳、分辨率等信息
- 多线程架构：接收线程 + 处理线程分离

**协议格式**:

```c
#pragma pack(push, 1)
struct PacketHeader {
    uint32_t magic;           // 魔数 0x50484341 ("PHCA")
    uint32_t version;         // 协议版本 (当前为 1)
    uint32_t payload_size;    // 负载数据大小
    uint32_t frame_type;      // 帧类型（I帧/P帧等）
    uint64_t timestamp;       // 时间戳
    uint32_t width;           // 视频宽度
    uint32_t height;          // 视频高度
    uint32_t reserved;        // 保留字段
};
#pragma pack(pop)
```

### 2. 视频解码模块

**文件**: `include/video/video_decoder.h`, `src/video/video_decoder.cpp`

**功能**:
- 基于 FFmpeg 解码 H.264/H.265 视频流
- 自动转换像素格式为 RGB24
- 支持回调机制通知解码完成

**依赖**: FFmpeg (libavcodec, libavformat, libavutil, libswscale)

### 3. 帧缓冲模块

**文件**: `include/video/frame_buffer.h`, `src/video/frame_buffer.cpp`

**功能**:
- 线程安全的帧队列
- 支持阻塞/非阻塞获取
- 自动丢弃过期帧

### 4. 虚拟摄像头模块

**文件**: `include/virtual_camera/virtual_camera_base.h`, `src/virtual_camera/virtual_camera_base.cpp`

**功能**:
- 抽象基类设计，支持跨平台扩展
- Windows: DirectShow Source Filter
- Linux: v4l2loopback
- macOS: OBS Virtual Camera

## DirectShow 虚拟摄像头实现

### 架构概述

DirectShow 虚拟摄像头由以下核心组件构成：

```
┌────────────────────────────────────────────────────────────┐
│                    CPhoneCameraSourceFilter                │
│                    (DirectShow Source Filter)              │
├────────────────────────────────────────────────────────────┤
│  ┌──────────────────┐    ┌──────────────────────────────┐ │
│  │ CPhoneCamera     │    │      Frame Thread            │ │
│  │ OutputPin        │◄───┤  (从 FrameBuffer 获取帧)     │ │
│  │                  │    └──────────────────────────────┘ │
│  │ - GetMediaType() │                                     │
│  │ - CheckMediaType()│                                    │
│  │ - DeliverFrame() │                                     │
│  └──────────────────┘                                     │
└────────────────────────────────────────────────────────────┘
```

### 核心类说明

#### CPhoneCameraSourceFilter

继承自 `CBaseFilter`，实现 DirectShow Source Filter：

```cpp
class CPhoneCameraSourceFilter : public CBaseFilter {
public:
    // 创建实例
    static CUnknown* WINAPI CreateInstance(LPUNKNOWN pUnk, HRESULT* phr);
    
    // 生命周期管理
    STDMETHODIMP Pause() override;
    STDMETHODIMP Stop() override;
    STDMETHODIMP Run(REFERENCE_TIME tStart) override;
    
    // 视频帧推送
    HRESULT PushFrame(const VideoFrameData& frame);
    
    // 配置
    void SetVideoFormat(const VideoFormatConfig& config);
    void SetFrameBuffer(std::shared_ptr<video::FrameBuffer> buffer);
};
```

#### CPhoneCameraOutputPin

继承自 `CBaseOutputPin`，负责媒体类型协商和帧输出：

```cpp
class CPhoneCameraOutputPin : public CBaseOutputPin {
public:
    // 媒体类型协商
    HRESULT GetMediaType(int iPosition, CMediaType* pMediaType) override;
    HRESULT CheckMediaType(const CMediaType* pMediaType) override;
    HRESULT SetMediaType(const CMediaType* pMediaType) override;
    
    // 缓冲区管理
    HRESULT DecideBufferSize(IMemAllocator* pAlloc, 
                            ALLOCATOR_PROPERTIES* ppropInputRequest) override;
    
    // 帧输出
    HRESULT DeliverFrame(const VideoFrameData& frame);
};
```

### 支持的媒体类型

| 类型 | 格式 | 说明 |
|------|------|------|
| RGB24 | MEDIASUBTYPE_RGB24 | 24位 RGB，默认格式 |
| RGB32 | MEDIASUBTYPE_RGB32 | 32位 RGB |
| NV12 | MEDIASUBTYPE_NV12 | YUV 4:2:0 |
| YUY2 | MEDIASUBTYPE_YUY2 | YUV 4:2:2 |
| MJPEG | MEDIASUBTYPE_MJPG | Motion JPEG |

### DLL 注册

Filter 作为 DLL (.ax 文件) 注册到系统：

```cpp
// 导出函数
STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, LPVOID* ppv);
STDAPI DllCanUnloadNow();
STDAPI DllRegisterServer();
STDAPI DllUnregisterServer();
```

## 构建步骤

### 环境要求

| 依赖 | 版本要求 | 说明 |
|------|----------|------|
| CMake | >= 3.15 | 构建系统 |
| FFmpeg | >= 4.0 | 视频解码库 |
| Windows SDK | >= 10.0 | DirectShow 开发 |
| C++ 编译器 | C++17 | MSVC / GCC / Clang |

### Windows 构建步骤

```powershell
# 1. 设置 FFmpeg 路径
$env:FFMPEG_PATH = "C:\ffmpeg"

# 2. 创建构建目录
mkdir build
cd build

# 3. 生成项目
cmake ..

# 4. 编译
cmake --build . --config Release
```

### 构建产物

| 文件 | 类型 | 说明 |
|------|------|------|
| `phone_camera_bridge.exe` | 可执行文件 | 主程序 |
| `phone_camera_filter.ax` | DLL | DirectShow Filter |

### 注册 DirectShow Filter

```powershell
# 以管理员身份运行
regsvr32 phone_camera_filter.ax

# 注销
regsvr32 /u phone_camera_filter.ax
```

## 运行指南

### 电脑端运行

```powershell
# 默认端口 8888
.\phone_camera_bridge.exe

# 指定端口
.\phone_camera_bridge.exe 9999
```

### 移动端使用

#### Android 端

Android 应用支持两种连接模式：

**模式一：后台服务模式**
- 应用可在后台运行，电脑端可随时调用摄像头
- 支持开机自启动
- 低功耗持续监听连接
- 通过前台服务通知显示状态

**模式二：前台预览模式**
- 必须保持应用在前台运行
- 实时预览摄像头画面
- 支持分辨率切换（720p/1080p）
- 支持前后摄像头切换
- 显示实时统计信息（FPS、码率等）

**构建步骤**:

```bash
# 使用 Android Studio 打开项目
# 项目路径: mobile/android/PhoneCameraBridge

# 或使用 Gradle 命令行构建
cd mobile/android/PhoneCameraBridge
./gradlew assembleDebug
```

**项目结构**:

```
mobile/android/PhoneCameraBridge/
├── app/
│   ├── src/main/
│   │   ├── java/com/example/phonecamerabridge/
│   │   │   ├── MainActivity.java           # 主界面，模式选择
│   │   │   ├── ForegroundStreamActivity.java # 前台预览模式
│   │   │   ├── service/
│   │   │   │   └── BackgroundCameraService.java # 后台服务
│   │   │   ├── network/
│   │   │   │   └── StreamSender.java       # 网络发送模块
│   │   │   └── receiver/
│   │   │       ├── BootReceiver.java       # 开机自启动
│   │   │       └── ConnectionReceiver.java # 网络状态监听
│   │   ├── res/
│   │   │   ├── layout/
│   │   │   │   ├── activity_main.xml
│   │   │   │   └── activity_foreground_stream.xml
│   │   │   └── values/
│   │   └── AndroidManifest.xml
│   └── build.gradle
└── settings.gradle
```

**权限说明**:

| 权限 | 用途 |
|------|------|
| CAMERA | 访问摄像头 |
| INTERNET | 网络通信 |
| FOREGROUND_SERVICE | 后台服务 |
| FOREGROUND_SERVICE_CAMERA | Android 14+ 摄像头后台服务 |
| RECEIVE_BOOT_COMPLETED | 开机自启动 |
| POST_NOTIFICATIONS | Android 13+ 通知权限 |

#### iOS 端

1. 将 `mobile/ios/CameraStreamManager.swift` 添加到 iOS 项目
2. 在 `Info.plist` 添加权限:

```xml
<key>NSCameraUsageDescription</key>
<string>需要摄像头权限进行视频传输</string>
```

3. 在 SwiftUI 视图中使用 `CameraStreamManager`

## 连接方式对比

| 方式 | 延迟 | 带宽 | 稳定性 | 实现难度 |
|------|------|------|--------|----------|
| WiFi | 50-200ms | 高 | 中等 | 简单 |
| USB (ADB) | 10-50ms | 极高 | 高 | 中等 |
| USB (AOA) | 5-20ms | 极高 | 高 | 复杂 |

### USB ADB 转发方式

```bash
# 在电脑端执行，将手机端口转发到电脑
adb forward tcp:8888 tcp:8888

# 然后在手机 App 中连接 localhost:8888
```

## API 参考

### StreamReceiver 类

```cpp
// 构造函数
StreamReceiver(uint16_t port);

// 启动接收器
bool start();

// 停止接收器
void stop();

// 设置帧回调
void setFrameCallback(FrameCallback callback);

// 获取统计信息
Statistics getStatistics() const;
```

### VideoDecoder 类

```cpp
// 初始化解码器
bool initialize(const char* codec_name = "h264");

// 解码视频帧
bool decode(const VideoFrame& frame);

// 设置解码完成回调
void setDecodedCallback(DecodedCallback callback);

// 获取解码后的帧
DecodedFrame getDecodedFrame();
```

### FrameBuffer 类

```cpp
// 构造函数
FrameBuffer(size_t max_size = 3);

// 推入新帧
bool push(const DecodedFrame& frame);

// 获取帧（阻塞）
bool pop(DecodedFrame& frame);

// 获取帧（非阻塞）
bool tryPop(DecodedFrame& frame);

// 等待新帧
bool waitForFrame(DecodedFrame& frame, uint32_t timeout_ms = 0);
```

### VirtualCameraBase 类

```cpp
// 初始化虚拟摄像头
virtual bool initialize() = 0;

// 启动虚拟摄像头
virtual bool start() = 0;

// 停止虚拟摄像头
virtual void stop() = 0;

// 推送视频帧
virtual bool pushFrame(const DecodedFrame& frame) = 0;
```

### DirectShowVirtualCamera 类

```cpp
// 初始化
bool initialize() override;

// 启动/停止
bool start() override;
void stop() override;

// 推送帧
bool pushFrame(const DecodedFrame& frame) override;

// 静态注册方法
static bool RegisterFilter();
static bool UnregisterFilter();
```

## 常见问题

### Q: FFmpeg 找不到怎么办?

**A**: 设置环境变量 `FFMPEG_PATH` 指向 FFmpeg 安装目录，确保目录结构如下:

```
C:\ffmpeg\
├── include\
│   └── libavcodec\
│   └── libavformat\
│   └── ...
└── lib\
    ├── avcodec.lib
    ├── avformat.lib
    └── ...
```

### Q: DirectShow Filter 注册失败怎么办?

**A**: 检查以下项:
1. 以管理员身份运行命令提示符
2. 确保 Visual C++ Redistributable 已安装
3. 检查 Windows SDK 版本兼容性

### Q: 虚拟摄像头不显示怎么办?

**A**: 检查以下项:
1. 确认 Filter 已成功注册 (`regsvr32 phone_camera_filter.ax`)
2. 重启应用程序（Zoom/Teams 等）
3. 检查 Filter 是否出现在设备列表中

### Q: 延迟太高怎么办?

**A**: 尝试以下优化:
1. 使用 USB ADB 转发代替 WiFi
2. 降低视频分辨率
3. 提高视频压缩率
4. 减少帧缓冲区大小

### Q: Android 连接失败怎么办?

**A**: 检查以下项:
1. 手机和电脑在同一局域网
2. 电脑防火墙允许端口 8888
3. 手机 App 获得摄像头权限

## 开发路线图

- [x] 基础网络传输模块
- [x] FFmpeg 视频解码
- [x] 帧缓冲管理
- [x] DirectShow 虚拟摄像头完整实现
- [x] Android 双模式实现（后台服务 + 前台预览）
- [ ] H.265 编码支持
- [ ] 音频传输支持
- [ ] 加密传输
- [ ] 自动设备发现

## 许可证

MIT License

## 联系方式

如有问题请提交 Issue 或 Pull Request。
