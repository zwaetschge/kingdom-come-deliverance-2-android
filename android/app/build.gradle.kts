plugins { id("com.android.application") }

android {
    namespace = "ch.plum.kcd2"
    compileSdk = 35
    ndkVersion = "27.3.13750724"
    buildToolsVersion = "35.0.0"
    defaultConfig {
        applicationId = "ch.plum.kcd2"
        minSdk = 29
        targetSdk = 35
        versionCode = 32
        val isLazy = System.getenv("KCD2_LAZY_JIT") != "0"
        versionName = if (isLazy) "0.3.2-lazy" else "0.3.2-aot"
        ndk { abiFilters += "arm64-v8a" }
        buildConfigField("boolean", "LAZY_JIT", isLazy.toString())
    }
    buildFeatures { buildConfig = true }
    androidResources { noCompress += listOf("bin") }
    packaging {
        jniLibs {
            useLegacyPackaging = false
        }
    }
    val ks = System.getenv("KCD2_KEYSTORE")
    signingConfigs {
        if (ks != null) create("own") {
            storeFile = file(ks)
            storePassword = System.getenv("KCD2_KEYSTORE_PASSWORD")
            keyAlias = System.getenv("KCD2_KEY_ALIAS")
            keyPassword = System.getenv("KCD2_KEY_PASSWORD")
            enableV4Signing = false
        }
    }
    buildTypes {
        getByName("debug") { isDebuggable = true }
        getByName("release") {
            isMinifyEnabled = false
            signingConfig = signingConfigs.getByName(if (ks != null) "own" else "debug")
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}
