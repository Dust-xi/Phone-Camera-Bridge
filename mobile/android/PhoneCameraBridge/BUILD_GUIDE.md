# Android 项目构建指南

## 项目信息

- **项目路径**: `G:\Phtone_Video\mobile\android\PhoneCameraBridge`
- **应用包名**: `com.example.phonecamerabridge`
- **目标 SDK**: 34
- **最低 SDK**: 24

---

## 前置条件

### 1. 安装 Android Studio

确保已安装 Android Studio，您的安装路径：
```
C:\Users\xiyue\AppData\Local\Programs\Android Studio
```

### 2. 安装必要的 SDK 组件

打开 Android Studio，进入 SDK Manager：

1. 启动 Android Studio
2. 点击 **File** → **Settings** (或 **Ctrl + Alt + S**)
3. 左侧选择 **Appearance & Behavior** → **System Settings** → **Android SDK**
4. 在 **SDK Platforms** 标签页中，勾选 **Android 14.0 (API 34)**
5. 在 **SDK Tools** 标签页中，勾选以下组件：
   - **Android SDK Build-Tools 34**
   - **Android SDK Platform-Tools**
   - **Android SDK Command-line Tools**
6. 点击 **Apply** 或 **OK** 开始下载安装

---

## 构建步骤

### 方法一：使用 Android Studio 图形界面构建

1. **打开项目**
   - 启动 Android Studio
   - 点击 **File** → **Open**
   - 选择项目目录：`G:\Phtone_Video\mobile\android\PhoneCameraBridge`
   - 点击 **OK**

2. **等待 Gradle 同步**
   - 首次打开项目会自动进行 Gradle 同步
   - 如果同步失败，点击 **File** → **Sync Project with Gradle Files**

3. **构建 APK**
   - 点击菜单 **Build** → **Make Project** (或按 **Ctrl + F9**)
   - 或点击 **Build** → **Build Bundle(s) / APK(s)** → **Build APK(s)**

4. **获取 APK 文件**
   - 构建成功后，APK 文件位于：
     ```
     G:\Phtone_Video\mobile\android\PhoneCameraBridge\app\build\outputs\apk\debug\app-debug.apk
     ```

### 方法二：使用命令行构建

1. **打开 PowerShell**

2. **设置环境变量**
   ```powershell
   $env:JAVA_HOME = "C:\Users\xiyue\AppData\Local\Programs\Android Studio\jbr"
   $env:ANDROID_HOME = "C:\Users\xiyue\AppData\Local\Android\Sdk"
   ```

3. **进入项目目录**
   ```powershell
   cd "G:\Phtone_Video\mobile\android\PhoneCameraBridge"
   ```

4. **执行构建命令**
   ```powershell
   .\gradlew.bat assembleDebug
   ```

   或者使用已安装的 Gradle：
   ```powershell
   & "C:\Users\xiyue\.gradle\wrapper\dists\gradle-9.2.1-bin\2t0n5ozlw9xmuyvbp7dnzaxug\gradle-9.2.1\bin\gradle.bat" assembleDebug
   ```

---

## 项目文件结构

```
PhoneCameraBridge/
├── app/
│   ├── src/
│   │   └── main/
│   │       ├── java/com/example/phonecamerabridge/
│   │       │   ├── MainActivity.java
│   │       │   ├── ForegroundStreamActivity.java
│   │       │   ├── network/StreamSender.java
│   │       │   ├── receiver/BootReceiver.java
│   │       │   ├── receiver/ConnectionReceiver.java
│   │       │   └── service/BackgroundCameraService.java
│   │       ├── res/
│   │       └── AndroidManifest.xml
│   ├── build.gradle          # 模块级构建配置
│   └── proguard-rules.pro
├── gradle/
│   └── wrapper/
│       └── gradle-wrapper.properties
├── build.gradle              # 项目级构建配置
├── settings.gradle           # 项目设置
├── local.properties          # 本地 SDK 配置
├── gradlew.bat               # Windows Gradle Wrapper 脚本
└── gradlew                   # Linux/Mac Gradle Wrapper 脚本
```

---

## 常见问题排查

### 1. SDK 位置未找到

**错误信息**: `SDK location not found`

**解决方案**: 确保 `local.properties` 文件存在且内容正确：
```properties
sdk.dir=C\:\\Users\\xiyue\\AppData\\Local\\Android\\Sdk
```

### 2. Gradle 下载失败

**错误信息**: `SSLHandshakeException` 或下载超时

**解决方案**:
- 使用已下载的 Gradle（见方法二命令）
- 或在 Android Studio 中构建（会自动处理）

### 3. 缺少 SDK 组件

**错误信息**: `Failed to install the following SDK components`

**解决方案**: 在 Android Studio SDK Manager 中安装缺失组件

### 4. Gradle 版本不兼容

**解决方案**: 修改 `gradle/wrapper/gradle-wrapper.properties` 中的版本：
```properties
distributionUrl=https\://services.gradle.org/distributions/gradle-8.2-bin.zip
```

---

## 构建输出

构建成功后，输出文件位置：

| 文件类型 | 路径 |
|---------|------|
| Debug APK | `app/build/outputs/apk/debug/app-debug.apk` |
| Release APK | `app/build/outputs/apk/release/app-release.apk` |
| 构建报告 | `app/build/reports/` |

---

## 安装到设备

### 使用 ADB 安装

```powershell
adb install "G:\Phtone_Video\mobile\android\PhoneCameraBridge\app\build\outputs\apk\debug\app-debug.apk"
```

### 使用 Android Studio 安装

1. 连接 Android 设备或启动模拟器
2. 点击工具栏的 **Run** 按钮（绿色三角形）或按 **Shift + F10**

---

## 相关命令参考

| 命令 | 说明 |
|------|------|
| `gradlew assembleDebug` | 构建 Debug APK |
| `gradlew assembleRelease` | 构建 Release APK |
| `gradlew clean` | 清理构建输出 |
| `gradlew installDebug` | 构建并安装 Debug APK 到设备 |
| `gradlew tasks` | 列出所有可用任务 |
