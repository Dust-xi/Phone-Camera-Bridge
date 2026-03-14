package com.example.phonecamerabridge.service;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.ImageFormat;
import android.graphics.Rect;
import android.graphics.YuvImage;
import android.hardware.camera2.CameraAccessException;
import android.hardware.camera2.CameraCaptureSession;
import android.hardware.camera2.CameraDevice;
import android.hardware.camera2.CameraManager;
import android.hardware.camera2.CaptureRequest;
import android.media.Image;
import android.media.ImageReader;
import android.os.Binder;
import android.os.Build;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.IBinder;
import android.os.Looper;
import android.util.Log;
import android.util.Size;
import android.view.Surface;

import androidx.annotation.NonNull;
import androidx.core.app.NotificationCompat;

import com.example.phonecamerabridge.MainActivity;
import com.example.phonecamerabridge.R;
import com.example.phonecamerabridge.network.StreamSender;

import java.io.ByteArrayOutputStream;
import java.nio.ByteBuffer;
import java.util.Arrays;
import java.util.concurrent.atomic.AtomicBoolean;

/**
 * 后台摄像头服务
 * 
 * 作为前台服务运行，在后台持续监听电脑端的连接请求。
 * 当电脑端请求连接时，自动开启摄像头并传输视频流。
 */
public class BackgroundCameraService extends Service {

    private static final String TAG = "BackgroundCameraService";
    private static final String CHANNEL_ID = "phone_camera_bridge_channel";
    private static final int NOTIFICATION_ID = 1001;
    
    private static final int VIDEO_WIDTH = 1280;
    private static final int VIDEO_HEIGHT = 720;

    private CameraManager cameraManager;
    private CameraDevice cameraDevice;
    private CameraCaptureSession captureSession;
    private ImageReader imageReader;
    private HandlerThread cameraThread;
    private Handler cameraHandler;
    
    private StreamSender streamSender;
    private String serverIp;
    private int serverPort;
    
    private final AtomicBoolean isRunning = new AtomicBoolean(false);
    private final AtomicBoolean isStreaming = new AtomicBoolean(false);
    private final AtomicBoolean isWaitingForConnection = new AtomicBoolean(false);
    
    private final IBinder binder = new LocalBinder();

    /**
     * 本地 Binder，允许 Activity 绑定服务
     */
    public class LocalBinder extends Binder {
        public BackgroundCameraService getService() {
            return BackgroundCameraService.this;
        }
    }

    @Override
    public void onCreate() {
        super.onCreate();
        
        createNotificationChannel();
        cameraManager = (CameraManager) getSystemService(Context.CAMERA_SERVICE);
        
        // 启动相机处理线程
        cameraThread = new HandlerThread("CameraBackground");
        cameraThread.start();
        cameraHandler = new Handler(cameraThread.getLooper());
        
        Log.d(TAG, "后台服务已创建");
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        if (intent != null) {
            serverIp = intent.getStringExtra(MainActivity.EXTRA_SERVER_IP);
            serverPort = intent.getIntExtra(MainActivity.EXTRA_SERVER_PORT, 8888);
        }
        
        // 启动前台服务
        startForeground(NOTIFICATION_ID, createNotification("等待电脑端连接...", false));
        
        if (!isRunning.getAndSet(true)) {
            startWaitingForConnection();
        }
        
        // 服务被杀死后自动重启
        return START_STICKY;
    }

    @Override
    public IBinder onBind(Intent intent) {
        return binder;
    }

    @Override
    public void onDestroy() {
        Log.d(TAG, "后台服务正在销毁");
        
        isRunning.set(false);
        isStreaming.set(false);
        isWaitingForConnection.set(false);
        
        stopStreaming();
        closeCamera();
        
        if (streamSender != null) {
            streamSender.disconnect();
            streamSender = null;
        }
        
        if (cameraThread != null) {
            cameraThread.quitSafely();
            cameraThread = null;
        }
        
        super.onDestroy();
    }

    /**
     * 创建通知渠道
     */
    private void createNotificationChannel() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            NotificationChannel channel = new NotificationChannel(
                CHANNEL_ID,
                "手机摄像头桥接服务",
                NotificationManager.IMPORTANCE_LOW
            );
            channel.setDescription("后台摄像头服务运行状态");
            channel.setShowBadge(false);
            
            NotificationManager manager = getSystemService(NotificationManager.class);
            if (manager != null) {
                manager.createNotificationChannel(channel);
            }
        }
    }

    /**
     * 创建前台服务通知
     */
    private Notification createNotification(String status, boolean showStopButton) {
        Intent notificationIntent = new Intent(this, MainActivity.class);
        PendingIntent pendingIntent = PendingIntent.getActivity(
            this, 0, notificationIntent,
            PendingIntent.FLAG_IMMUTABLE
        );
        
        NotificationCompat.Builder builder = new NotificationCompat.Builder(this, CHANNEL_ID)
            .setContentTitle("手机摄像头桥接")
            .setContentText(status)
            .setSmallIcon(R.drawable.ic_notification)
            .setContentIntent(pendingIntent)
            .setOngoing(true)
            .setPriority(NotificationCompat.PRIORITY_LOW);
        
        if (showStopButton) {
            Intent stopIntent = new Intent(this, BackgroundCameraService.class);
            stopIntent.setAction("STOP");
            PendingIntent stopPendingIntent = PendingIntent.getService(
                this, 1, stopIntent,
                PendingIntent.FLAG_IMMUTABLE
            );
            builder.addAction(R.drawable.ic_stop, "停止", stopPendingIntent);
        }
        
        return builder.build();
    }

    /**
     * 更新通知状态
     */
    private void updateNotification(String status, boolean showStopButton) {
        NotificationManager manager = (NotificationManager) getSystemService(NOTIFICATION_SERVICE);
        if (manager != null) {
            manager.notify(NOTIFICATION_ID, createNotification(status, showStopButton));
        }
    }

    /**
     * 开始等待电脑端连接
     */
    private void startWaitingForConnection() {
        isWaitingForConnection.set(true);
        
        new Thread(() -> {
            while (isRunning.get() && isWaitingForConnection.get()) {
                try {
                    // 尝试连接到电脑端
                    if (streamSender == null) {
                        streamSender = new StreamSender();
                    }
                    
                    updateNotification("正在连接电脑端...", true);
                    
                    if (streamSender.connect(serverIp, serverPort)) {
                        Log.d(TAG, "已连接到电脑端");
                        updateNotification("已连接，正在传输视频", true);
                        
                        isWaitingForConnection.set(false);
                        startStreaming();
                    } else {
                        // 连接失败，等待重试
                        Thread.sleep(3000);
                    }
                } catch (InterruptedException e) {
                    Log.d(TAG, "等待连接被中断");
                    break;
                } catch (Exception e) {
                    Log.e(TAG, "连接错误: " + e.getMessage());
                }
            }
        }).start();
    }

    /**
     * 开始视频流传输
     */
    private void startStreaming() {
        if (isStreaming.getAndSet(true)) {
            return;
        }
        
        openCamera();
    }

    /**
     * 停止视频流传输
     */
    private void stopStreaming() {
        isStreaming.set(false);
        closeCamera();
        
        if (streamSender != null) {
            streamSender.disconnect();
        }
        
        // 重新开始等待连接
        if (isRunning.get()) {
            new Handler(Looper.getMainLooper()).postDelayed(() -> {
                if (isRunning.get()) {
                    startWaitingForConnection();
                }
            }, 1000);
        }
    }

    /**
     * 打开摄像头
     */
    private void openCamera() {
        try {
            String cameraId = cameraManager.getCameraIdList()[0];
            
            imageReader = ImageReader.newInstance(
                VIDEO_WIDTH, VIDEO_HEIGHT,
                ImageFormat.YUV_420_888, 2
            );
            imageReader.setOnImageAvailableListener(
                this::processImage,
                cameraHandler
            );
            
            cameraManager.openCamera(cameraId, new CameraDevice.StateCallback() {
                @Override
                public void onOpened(@NonNull CameraDevice camera) {
                    cameraDevice = camera;
                    createCaptureSession();
                    Log.d(TAG, "摄像头已打开");
                }
                
                @Override
                public void onDisconnected(@NonNull CameraDevice camera) {
                    camera.close();
                    cameraDevice = null;
                    Log.d(TAG, "摄像头已断开");
                }
                
                @Override
                public void onError(@NonNull CameraDevice camera, int error) {
                    camera.close();
                    cameraDevice = null;
                    Log.e(TAG, "摄像头错误: " + error);
                    stopStreaming();
                }
            }, cameraHandler);
            
        } catch (CameraAccessException e) {
            Log.e(TAG, "无法访问摄像头: " + e.getMessage());
            stopStreaming();
        } catch (SecurityException e) {
            Log.e(TAG, "摄像头权限被拒绝: " + e.getMessage());
            stopStreaming();
        }
    }

    /**
     * 创建捕获会话
     */
    private void createCaptureSession() {
        if (cameraDevice == null || imageReader == null) {
            return;
        }
        
        try {
            Surface surface = imageReader.getSurface();
            
            CaptureRequest.Builder builder = cameraDevice.createCaptureRequest(
                CameraDevice.TEMPLATE_RECORD
            );
            builder.addTarget(surface);
            
            cameraDevice.createCaptureSession(
                Arrays.asList(surface),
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
                            Log.d(TAG, "视频捕获已开始");
                        } catch (CameraAccessException e) {
                            Log.e(TAG, "启动捕获失败: " + e.getMessage());
                        }
                    }
                    
                    @Override
                    public void onConfigureFailed(@NonNull CameraCaptureSession session) {
                        Log.e(TAG, "配置捕获会话失败");
                        stopStreaming();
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
        
        Log.d(TAG, "摄像头已关闭");
    }

    /**
     * 处理摄像头图像
     */
    private void processImage(ImageReader reader) {
        if (!isStreaming.get() || streamSender == null || !streamSender.isConnected()) {
            return;
        }
        
        Image image = reader.acquireLatestImage();
        if (image == null) {
            return;
        }
        
        try {
            byte[] jpegData = imageToJpeg(image);
            if (jpegData != null) {
                streamSender.sendFrame(
                    jpegData,
                    image.getWidth(),
                    image.getHeight()
                );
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
     * 获取服务运行状态
     */
    public boolean isServiceRunning() {
        return isRunning.get();
    }

    /**
     * 获取是否正在传输
     */
    public boolean isStreaming() {
        return isStreaming.get();
    }

    /**
     * 手动停止服务
     */
    public void stopService() {
        isRunning.set(false);
        stopStreaming();
        stopForeground(true);
        stopSelf();
    }
}
