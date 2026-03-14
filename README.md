# Phone Camera Bridge

<p align="center">
  <b>将手机摄像头变成电脑的虚拟摄像头</b>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Platform-Windows%20%7C%20Android%20%7C%20iOS-blue" alt="Platform">
  <img src="https://img.shields.io/badge/Language-C%2B%2B%20%7C%20Java%20%7C%20Swift-orange" alt="Language">
  <img src="https://img.shields.io/badge/License-MIT-green" alt="License">
</p>

---

## 项目简介

Phone Camera Bridge 是一个让没有摄像头的电脑设备通过网络连接使用手机/平板摄像头的解决方案。通过 DirectShow 虚拟摄像头技术，可以在 Zoom、Teams、腾讯会议等视频会议软件中直接使用手机摄像头。

### 核心特性

- **跨平台支持**: Windows 电脑端 + Android/iOS 移动端
- **低延迟传输**: 支持 WiFi 和 USB ADB 转发
- **虚拟摄像头**: DirectShow Source Filter 实现，兼容主流视频软件
- **多编码格式**: 支持 H.264 视频编解码
- **双模式运行**: Android 端支持后台服务和前台预览两种模式

---

## 系统架构

```
┌─────────────────┐         网络(USB/WiFi)         ┌─────────────────┐
│     电脑端      │ ◄─────────────────────────────► │   移动设备端    │
│  (虚拟摄像头)   │                                 │  (摄像头服务)   │
└─────────────────┘                                 └─────────────────┘
```

### 数据流

```
手机摄像头 → H.264编码 → TCP传输 → FFmpeg解码 → DirectShow虚拟摄像头 → 视频会议软件
```

---

## 项目结构

```
Phtone_Video/
├── CMakeLists.txt                    # CMake 构建配置
├── README.md                         # 项目说明文档
├── DEVELOPMENT.md                    # 详细开发文档
├── include/                          # C++ 头文件
│   ├── network/
│   │   └── stream_receiver.h         # 网络接收器
│   ├── video/
│   │   ├── video_decoder.h           # 视频解码器
│   │   └── frame_buffer.h            # 帧缓冲区
│   └── virtual_camera/
│       ├── virtual_camera_base.h     # 虚拟摄像头基类
│       └── directshow_source_filter.h # DirectShow Filter
├── src/                              # C++ 源文件
│   ├── main.cpp                      # 主程序入口
│   ├── network/
│   │   └── stream_receiver.cpp       # 网络接收实现
│   ├── video/
│   │   ├── video_decoder.cpp         # FFmpeg 解码实现
│   │   └── frame_buffer.cpp          # 帧缓冲实现
│   └── virtual_camera/
│       ├── virtual_camera_base.cpp   # 虚拟摄像头实现
│       ├── directshow_source_filter.cpp
│       └── dll_export.cpp            # DLL 导出
└── mobile/                           # 移动端代码
    ├── android/
    │   └── PhoneCameraBridge/        # Android 完整项目
    └── ios/
        └── CameraStreamManager.swift # iOS 客户端
```

---

## 快速开始

### 环境要求

| 依赖 | 版本要求 | 说明 |
|------|----------|------|
| CMake | >= 3.15 | 构建系统 |
| FFmpeg | >= 4.0 | 视频解码库 |
| Windows SDK | >= 10.0 | DirectShow 开发 |
| C++ 编译器 | C++17 | MSVC / GCC / Clang |

### Windows 端构建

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

### 注册 DirectShow Filter

```powershell
# 以管理员身份运行
regsvr32 phone_camera_filter.ax

# 注销
regsvr32 /u phone_camera_filter.ax
```

### Android 端构建

```bash
# 使用 Android Studio 打开项目
# 项目路径: mobile/android/PhoneCameraBridge

# 或使用 Gradle 命令行构建
cd mobile/android/PhoneCameraBridge
./gradlew assembleDebug
```

---

## 使用方法

### 1. 启动电脑端

```powershell
# 默认端口 8888
.\phone_camera_bridge.exe

# 指定端口
.\phone_camera_bridge.exe 9999
```

### 2. 连接方式

#### WiFi 连接
- 确保手机和电脑在同一局域网
- 在手机 App 中输入电脑 IP 地址和端口

#### USB ADB 转发（推荐，低延迟）
```bash
# 在电脑端执行
adb forward tcp:8888 tcp:8888

# 手机 App 连接 localhost:8888
```

### 3. 使用虚拟摄像头

1. 注册 DirectShow Filter 后
2. 在视频会议软件中选择 "Phone Camera Bridge"
3. 即可使用手机摄像头

---

## 核心模块

### 网络传输模块

- TCP Socket 视频流接收
- 自定义协议格式，包含魔数校验、时间戳、分辨率信息
- 多线程架构：接收线程 + 处理线程分离

### 视频解码模块

- 基于 FFmpeg 解码 H.264 视频流
- 自动转换像素格式为 RGB24
- 支持回调机制通知解码完成

### 帧缓冲模块

- 线程安全的帧队列
- 支持阻塞/非阻塞获取
- 自动丢弃过期帧

### 虚拟摄像头模块

- DirectShow Source Filter 实现
- 支持 RGB24、RGB32、NV12、YUY2、MJPEG 格式
- 作为系统虚拟摄像头设备

---

## Android 端功能

| 功能 | 说明 |
|------|------|
| 后台服务模式 | 应用可在后台运行，支持开机自启动 |
| 前台预览模式 | 实时预览摄像头画面，显示 FPS、码率统计 |
| 分辨率切换 | 支持 720p/1080p |
| 前后摄像头切换 | 支持切换前后摄像头 |

---

## 常见问题

### Q: FFmpeg 找不到怎么办?

设置环境变量 `FFMPEG_PATH` 指向 FFmpeg 安装目录。

### Q: DirectShow Filter 注册失败?

1. 以管理员身份运行命令提示符
2. 确保 Visual C++ Redistributable 已安装

### Q: 延迟太高怎么办?

1. 使用 USB ADB 转发代替 WiFi
2. 降低视频分辨率
3. 减少帧缓冲区大小

---

## 开发路线图

- [x] 基础网络传输模块
- [x] FFmpeg 视频解码
- [x] 帧缓冲管理
- [x] DirectShow 虚拟摄像头
- [x] Android 双模式实现
- [ ] H.265 编码支持
- [ ] 音频传输支持
- [ ] 加密传输
- [ ] 自动设备发现

---

## 许可证

[MIT License](LICENSE)

---

## 贡献

欢迎提交 Issue 和 Pull Request！
