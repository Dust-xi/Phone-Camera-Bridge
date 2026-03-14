package com.example.phonecamerabridge;

import android.graphics.ImageFormat;
import android.graphics.Rect;
import android.graphics.SurfaceTexture;
import android.graphics.YuvImage;
import android.hardware.camera2.CameraAccessException;
import android.hardware.camera2.CameraCaptureSession;
import android.hardware.camera2.CameraDevice;
import android.hardware.camera2.CameraManager;
import android.hardware.camera2.CaptureRequest;
import android.hardware.camera2.params.StreamConfigurationMap;
import android.media.Image;
import android.media.ImageReader;
import android.os.Bundle;
import android.os.Handler;
import android.os.HandlerThread;
import android.util.Log;
import android.util.Size;
import android.view.Surface;
import android.view.TextureView;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.Toast;

import androidx.annotation.NonNull;
import androidx.appcompat.app.AppCompatActivity;

import com.example.phonecamerabridge.network.StreamSender;
import com.google.android.material.chip.Chip;
import com.google.android.material.chip.ChipGroup;

import java.io.ByteArrayOutputStream;
import java.nio.ByteBuffer;
import java.util.Arrays;
import java.util.Comparator;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicLong;

/**
 * 前台预览模式 Activity
 * 
 * 提供实时摄像头预览和视频流传输功能。
 * 用户必须保持应用在前台才能维持连接。
 */
public class ForegroundStreamActivity extends AppCompatActivity {

    private static final String TAG = "ForegroundStream";

    private TextureView previewView;
    private LinearLayout statusOverlay;
    private TextView statusMessage;
    private TextView fpsText;
    private TextView bitrateText;
    private TextView framesSentText;
    private TextView serverInfoText;
    private TextView connectionStatusText;
    private ChipGroup resolutionChipGroup;
    private Button connectButton;
    private Button disconnectButton;
    private Button switchCameraButton;

    private CameraManager cameraManager;
    private CameraDevice cameraDevice;
    private CameraCaptureSession captureSession;
    private ImageReader imageReader;
    private HandlerThread cameraThread;
    private Handler cameraHandler;
    private SurfaceTexture previewSurfaceTexture;

    private StreamSender streamSender;
    private String serverIp;
    private int serverPort = 8888;

    private String currentCameraId;
    private String[] cameraIds;
    private int currentCameraIndex = 0;

    private int videoWidth = 1280;
    private int videoHeight = 720;

    private final AtomicBoolean isStreaming = new AtomicBoolean(false);
    private final AtomicBoolean isConnected = new AtomicBoolean(false);

    private final AtomicLong framesSent = new AtomicLong(0);
    private final AtomicLong bytesSent = new AtomicLong(0);
    private long lastFpsUpdateTime = 0;
    private int fpsFrameCount = 0;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_foreground_stream);

        initViews();
        getIntentData();
        initCamera();
        setupListeners();
    }

    /**
     * 初始化视图组件
     */
    private void initViews() {
        previewView = findViewById(R.id.previewView);
        statusOverlay = findViewById(R.id.statusOverlay);
        statusMessage = findViewById(R.id.statusMessage);
        fpsText = findViewById(R.id.fpsText);
        bitrateText = findViewById(R.id.bitrateText);
        framesSentText = findViewById(R.id.framesSentText);
        serverInfoText = findViewById(R.id.serverInfoText);
        connectionStatusText = findViewById(R.id.connectionStatusText);
        resolutionChipGroup = findViewById(R.id.resolutionChipGroup);
        connectButton = findViewById(R.id.connectButton);
        disconnectButton = findViewById(R.id.disconnectButton);
        switchCameraButton = findViewById(R.id.switchCameraButton);
    }

    /**
     * 获取 Intent 数据
     */
    private void getIntentData() {
        serverIp = getIntent().getStringExtra(MainActivity.EXTRA_SERVER_IP);
        serverPort = getIntent().getIntExtra(MainActivity.EXTRA_SERVER_PORT, 8888);
        
        if (serverIp != null) {
            serverInfoText.setText("服务器: " + serverIp + ":" + serverPort);
        }
    }

    /**
     * 初始化摄像头
     */
    private void initCamera() {
        cameraManager = (CameraManager) getSystemService(CAMERA_SERVICE);
        
        try {
            cameraIds = cameraManager.getCameraIdList();
            if (cameraIds.length > 0) {
                currentCameraId = cameraIds[0];
            }
        } catch (CameraAccessException e) {
            Log.e(TAG, "无法获取摄像头列表: " + e.getMessage());
        }
        
        cameraThread = new HandlerThread("CameraForeground");
        cameraThread.start();
        cameraHandler = new Handler(cameraThread.getLooper());
        
        previewView.setSurfaceTextureListener(new TextureView.SurfaceTextureListener() {
            @Override
            public void onSurfaceTextureAvailable(@NonNull SurfaceTexture surface, int width, int height) {
                previewSurfaceTexture = surface;
                openCamera();
            }

            @Override
            public void onSurfaceTextureSizeChanged(@NonNull SurfaceTexture surface, int width, int height) {
            }

            @Override
            public boolean onSurfaceTextureDestroyed(@NonNull SurfaceTexture surface) {
                return true;
            }

            @Override
            public void onSurfaceTextureUpdated(@NonNull SurfaceTexture surface) {
            }
        });
    }

    /**
     * 设置监听器
     */
    private void setupListeners() {
        connectButton.setOnClickListener(v -> connectToServer());
        disconnectButton.setOnClickListener(v -> disconnectFromServer());
        switchCameraButton.setOnClickListener(v -> switchCamera());
        
        resolutionChipGroup.setOnCheckedChangeListener((group, checkedId) -> {
            Chip chip = findViewById(checkedId);
            if (chip != null) {
                String text = chip.getText().toString();
                if ("720p".equals(text)) {
                    videoWidth = 1280;
                    videoHeight = 720;
                } else if ("1080p".equals(text)) {
                    videoWidth = 1920;
                    videoHeight = 1080;
                }
                
                if (isStreaming.get()) {
                    restartCamera();
                }
            }
        });
    }

    /**
     * 连接到服务器
     */
    private void connectToServer() {
        statusOverlay.setVisibility(View.VISIBLE);
        statusMessage.setText("正在连接...");
        
        new Thread(() -> {
            streamSender = new StreamSender();
            boolean success = streamSender.connect(serverIp, serverPort);
            
            runOnUiThread(() -> {
                if (success) {
                    isConnected.set(true);
                    statusOverlay.setVisibility(View.GONE);
                    connectionStatusText.setText("已连接");
                    connectionStatusText.setTextColor(getColor(R.color.connected));
                    connectButton.setEnabled(false);
                    disconnectButton.setEnabled(true);
                    
                    startStreaming();
                    Toast.makeText(this, "已连接到服务器", Toast.LENGTH_SHORT).show();
                } else {
                    statusMessage.setText("连接失败，点击重试");
                    Toast.makeText(this, "连接失败", Toast.LENGTH_SHORT).show();
                }
            });
        }).start();
    }

    /**
     * 断开服务器连接
     */
    private void disconnectFromServer() {
        stopStreaming();
        
        if (streamSender != null) {
            streamSender.disconnect();
            streamSender = null;
        }
        
        isConnected.set(false);
        connectionStatusText.setText("未连接");
        connectionStatusText.setTextColor(getColor(R.color.disconnected));
        connectButton.setEnabled(true);
        disconnectButton.setEnabled(false);
        statusOverlay.setVisibility(View.GONE);
        
        framesSent.set(0);
        bytesSent.set(0);
        updateStats();
    }

    /**
     * 开始视频流传输
     */
    private void startStreaming() {
        if (isStreaming.getAndSet(true)) {
            return;
        }
        
        restartCamera();
        startStatsUpdate();
    }

    /**
     * 停止视频流传输
     */
    private void stopStreaming() {
        isStreaming.set(false);
        closeCamera();
    }

    /**
     * 切换摄像头
     */
    private void switchCamera() {
        if (cameraIds == null || cameraIds.length <= 1) {
            Toast.makeText(this, "只有一个摄像头可用", Toast.LENGTH_SHORT).show();
            return;
        }
        
        currentCameraIndex = (currentCameraIndex + 1) % cameraIds.length;
        currentCameraId = cameraIds[currentCameraIndex];
        
        restartCamera();
        
        String cameraName = currentCameraIndex == 0 ? "后置" : "前置";
        Toast.makeText(this, "已切换到" + cameraName + "摄像头", Toast.LENGTH_SHORT).show();
    }

    /**
     * 重启摄像头
     */
    private void restartCamera() {
        closeCamera();
        if (previewSurfaceTexture != null) {
            openCamera();
        }
    }

    /**
     * 打开摄像头
     */
    private void openCamera() {
        if (currentCameraId == null) {
            return;
        }
        
        try {
            // 获取支持的分辨率
            StreamConfigurationMap map = cameraManager.getCameraCharacteristics(currentCameraId)
                    .get(android.hardware.camera2.CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP);
            
            if (map != null) {
                Size[] sizes = map.getOutputSizes(ImageFormat.YUV_420_888);
                Size optimalSize = chooseOptimalSize(sizes, videoWidth, videoHeight);
                if (optimalSize != null) {
                    videoWidth = optimalSize.getWidth();
                    videoHeight = optimalSize.getHeight();
                }
            }
            
            imageReader = ImageReader.newInstance(
                    videoWidth, videoHeight,
                    ImageFormat.YUV_420_888, 2
            );
            imageReader.setOnImageAvailableListener(
                    this::processImage,
                    cameraHandler
            );
            
            cameraManager.openCamera(currentCameraId, new CameraDevice.StateCallback() {
                @Override
                public void onOpened(@NonNull CameraDevice camera) {
                    cameraDevice = camera;
                    createCaptureSession();
                    Log.d(TAG, "摄像头已打开: " + videoWidth + "x" + videoHeight);
                }
                
                @Override
                public void onDisconnected(@NonNull CameraDevice camera) {
                    camera.close();
                    cameraDevice = null;
                }
                
                @Override
                public void onError(@NonNull CameraDevice camera, int error) {
                    camera.close();
                    cameraDevice = null;
                    Log.e(TAG, "摄像头错误: " + error);
                }
            }, cameraHandler);
            
        } catch (CameraAccessException e) {
            Log.e(TAG, "无法访问摄像头: " + e.getMessage());
        } catch (SecurityException e) {
            Log.e(TAG, "摄像头权限被拒绝: " + e.getMessage());
        }
    }

    /**
     * 选择最佳分辨率
     */
    private Size chooseOptimalSize(Size[] sizes, int targetWidth, int targetHeight) {
        if (sizes == null || sizes.length == 0) {
            return null;
        }
        
        // 按面积排序，选择最接近目标大小的
        Arrays.sort(sizes, (a, b) -> {
            long areaA = (long) a.getWidth() * a.getHeight();
            long areaB = (long) b.getWidth() * b.getHeight();
            return Long.compare(areaA, areaB);
        });
        
        Size best = null;
        long minDiff = Long.MAX_VALUE;
        long targetArea = (long) targetWidth * targetHeight;
        
        for (Size size : sizes) {
            long area = (long) size.getWidth() * size.getHeight();
            long diff = Math.abs(area - targetArea);
            if (diff < minDiff) {
                minDiff = diff;
                best = size;
            }
        }
        
        return best;
    }

    /**
     * 创建捕获会话
     */
    private void createCaptureSession() {
        if (cameraDevice == null || imageReader == null) {
            return;
        }
        
        try {
            Surface previewSurface = new Surface(previewSurfaceTexture);
            Surface readerSurface = imageReader.getSurface();
            
            CaptureRequest.Builder builder = cameraDevice.createCaptureRequest(
                    CameraDevice.TEMPLATE_RECORD
            );
            builder.addTarget(previewSurface);
            builder.addTarget(readerSurface);
            
            cameraDevice.createCaptureSession(
                    Arrays.asList(previewSurface, readerSurface),
                    new CameraCaptureSession.StateCallback() {
                        @Override
                        public void onConfigured(@NonNull CameraCaptureSession session) {
                            captureSession = session;
                            try {
                                session.setRepeatingRequest(
                                        builder.build(),
                                        null,
                                        cameraHandler
                                );
                            } catch (CameraAccessException e) {
                                Log.e(TAG, "启动捕获失败: " + e.getMessage());
                            }
                        }
                        
                        @Override
                        public void onConfigureFailed(@NonNull CameraCaptureSession session) {
                            Log.e(TAG, "配置捕获会话失败");
                        }
                    },
                    cameraHandler
            );
        } catch (CameraAccessException e) {
            Log.e(TAG, "创建捕获会话失败: " + e.getMessage());
        }
    }

    /**
     * 关闭摄像头
     */
    private void closeCamera() {
        if (captureSession != null) {
            captureSession.close();
            captureSession = null;
        }
        
        if (cameraDevice != null) {
            cameraDevice.close();
            cameraDevice = null;
        }
        
        if (imageReader != null) {
            imageReader.close();
            imageReader = null;
        }
    }

    /**
     * 处理摄像头图像
     */
    private void processImage(ImageReader reader) {
        if (!isStreaming.get() || !isConnected.get()) {
            return;
        }
        
        Image image = reader.acquireLatestImage();
        if (image == null) {
            return;
        }
        
        try {
            byte[] jpegData = imageToJpeg(image);
            if (jpegData != null && streamSender != null && streamSender.isConnected()) {
                boolean sent = streamSender.sendFrame(
                        jpegData,
                        image.getWidth(),
                        image.getHeight()
                );
                
                if (sent) {
                    framesSent.incrementAndGet();
                    bytesSent.addAndGet(jpegData.length);
                }
            }
        } catch (Exception e) {
            Log.e(TAG, "处理图像失败: " + e.getMessage());
        } finally {
            image.close();
        }
    }

    /**
     * 将 YUV 图像转换为 JPEG
     */
    private byte[] imageToJpeg(Image image) {
        Image.Plane[] planes = image.getPlanes();
        ByteBuffer yBuffer = planes[0].getBuffer();
        ByteBuffer uBuffer = planes[1].getBuffer();
        ByteBuffer vBuffer = planes[2].getBuffer();
        
        int ySize = yBuffer.remaining();
        int uSize = uBuffer.remaining();
        int vSize = vBuffer.remaining();
        
        byte[] nv21 = new byte[ySize + uSize + vSize];
        
        yBuffer.get(nv21, 0, ySize);
        vBuffer.get(nv21, ySize, vSize);
        uBuffer.get(nv21, ySize + vSize, uSize);
        
        YuvImage yuvImage = new YuvImage(
                nv21, ImageFormat.NV21,
                image.getWidth(), image.getHeight(), null
        );
        
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        yuvImage.compressToJpeg(
                new Rect(0, 0, image.getWidth(), image.getHeight()),
                80, out
        );
        return out.toByteArray();
    }

    /**
     * 开始统计信息更新
     */
    private void startStatsUpdate() {
        Handler mainHandler = new Handler(getMainLooper());
        Runnable updateRunnable = new Runnable() {
            @Override
            public void run() {
                if (isStreaming.get()) {
                    updateStats();
                    mainHandler.postDelayed(this, 1000);
                }
            }
        };
        mainHandler.post(updateRunnable);
    }

    /**
     * 更新统计信息显示
     */
    private void updateStats() {
        long currentFrames = framesSent.get();
        long currentBytes = bytesSent.get();
        
        long now = System.currentTimeMillis();
        if (lastFpsUpdateTime > 0) {
            long elapsed = now - lastFpsUpdateTime;
            if (elapsed > 0) {
                int fps = (int) (fpsFrameCount * 1000 / elapsed);
                fpsText.setText("FPS: " + fps);
            }
        }
        fpsFrameCount = (int) (currentFrames - framesSent.get() + fpsFrameCount);
        lastFpsUpdateTime = now;
        
        bitrateText.setText("码率: " + (currentBytes / 1024) + " KB/s");
        framesSentText.setText("已发送: " + currentFrames + " 帧");
    }

    @Override
    protected void onPause() {
        super.onPause();
        // 前台模式下，Activity 暂停时停止传输
        if (isStreaming.get()) {
            disconnectFromServer();
            Toast.makeText(this, "应用进入后台，已断开连接", Toast.LENGTH_SHORT).show();
        }
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        disconnectFromServer();
        closeCamera();
        
        if (cameraThread != null) {
            cameraThread.quitSafely();
        }
    }
}
