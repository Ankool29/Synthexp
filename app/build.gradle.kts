plugins { id("com.android.application") }

android {
    namespace = "com.ankool29.formeetmatiere"
    compileSdk = 35
    defaultConfig {
        applicationId = "com.ankool29.formeetmatiere"
        minSdk = 29
        targetSdk = 35
        versionCode = (project.findProperty("versionCode") as String?)?.toInt() ?: 1
        versionName = "1.0.$versionCode"
    }
    // Clé fixe : les mises à jour s'installent par-dessus sans perdre les réglages.
    signingConfigs { getByName("debug") { storeFile = file("debug.keystore"); storePassword = "android"; keyAlias = "androiddebugkey"; keyPassword = "android" } }
    buildTypes { debug { signingConfig = signingConfigs.getByName("debug") } }
    compileOptions { sourceCompatibility = JavaVersion.VERSION_17; targetCompatibility = JavaVersion.VERSION_17 }
}
