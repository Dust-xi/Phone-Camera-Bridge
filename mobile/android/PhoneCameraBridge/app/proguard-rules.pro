# Add project specific ProGuard rules here.

# Keep native methods
-keepclasseswithmembernames class * {
    native <methods>;
}

# Keep camera related classes
-keep class com.example.phonecamerabridge.service.** { *; }
-keep class com.example.phonecamerabridge.network.** { *; }
