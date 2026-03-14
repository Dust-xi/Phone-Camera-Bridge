package com.example.phonecamerabridge.receiver;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.os.Build;

import com.example.phonecamerabridge.service.BackgroundCameraService;

/**
 * 开机自启动接收器
 * 
 * 当设备启动完成后，自动启动后台摄像头服务
 */
public class BootReceiver extends BroadcastReceiver {

    private static final String PREFS_NAME = "phone_camera_bridge_prefs";
    private static final String KEY_AUTO_START = "auto_start";
    private static final String KEY_SERVER_IP = "server_ip";
    private static final String KEY_SERVER_PORT = "server_port";

    @Override
    public void onReceive(Context context, Intent intent) {
        if (intent == null || intent.getAction() == null) {
            return;
        }
        
        String action = intent.getAction();
        if (!action.equals(Intent.ACTION_BOOT_COMPLETED) &&
            !action.equals("android.intent.action.QUICKBOOT_POWERON")) {
            return;
        }
        
        // 检查是否启用了开机自启动
        SharedPreferences prefs = context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE);
        boolean autoStart = prefs.getBoolean(KEY_AUTO_START, false);
        
        if (!autoStart) {
            return;
        }
        
        String serverIp = prefs.getString(KEY_SERVER_IP, null);
        int serverPort = prefs.getInt(KEY_SERVER_PORT, 8888);
        
        if (serverIp == null || serverIp.isEmpty()) {
            return;
        }
        
        // 启动后台服务
        Intent serviceIntent = new Intent(context, BackgroundCameraService.class);
        serviceIntent.putExtra("server_ip", serverIp);
        serviceIntent.putExtra("server_port", serverPort);
        
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            context.startForegroundService(serviceIntent);
        } else {
            context.startService(serviceIntent);
        }
    }
}
