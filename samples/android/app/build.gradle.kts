plugins {
    alias(libs.plugins.android.application)
    alias(libs.plugins.kotlin.android)
    alias(libs.plugins.kotlin.serialization)
    alias(libs.plugins.compose.compiler)
}

// Sync shared flow definitions and datasets into Android assets before every build.
// shared/ is the single source of truth; assets/flows/ and assets/datasets/ are generated.
tasks.register<Copy>("copySharedFlows") {
    from(rootProject.file("../shared/flows"))
    into(layout.projectDirectory.dir("src/main/assets/flows"))
    duplicatesStrategy = DuplicatesStrategy.INCLUDE
}
tasks.register<Copy>("copySharedDatasets") {
    from(rootProject.file("../shared/datasets"))
    into(layout.projectDirectory.dir("src/main/assets/datasets"))
    duplicatesStrategy = DuplicatesStrategy.INCLUDE
}
tasks.named("preBuild") {
    dependsOn("copySharedFlows", "copySharedDatasets")
}

fun cortexKernelVersion(): String =
    (rootProject.findProperty("cortexKernelVersion") as String?)
        ?: error("Set cortexKernelVersion in gradle.properties (run: make set-version VERSION=x.y.z)")

fun semverToAndroidVersionCode(semver: String): Int {
    val parts = semver.split(".").map { it.toIntOrNull() ?: 0 }
    val major = parts.getOrElse(0) { 0 }.coerceIn(0, 999)
    val minor = parts.getOrElse(1) { 0 }.coerceIn(0, 999)
    val patch = parts.getOrElse(2) { 0 }.coerceIn(0, 999)
    return major * 1_000_000 + minor * 1_000 + patch
}

android {
    namespace = "com.cortexswarm.cortexkernel.bench"
    compileSdk = 36

    defaultConfig {
        val cortexKernelVersion = cortexKernelVersion()
        applicationId = "com.cortexswarm.cortexkernel.bench"
        minSdk = 26
        targetSdk = 36
        versionCode = semverToAndroidVersionCode(cortexKernelVersion)
        versionName = cortexKernelVersion

        testInstrumentationRunner = "androidx.test.runner.AndroidJUnitRunner"
    }

    buildTypes {
        release {
            isMinifyEnabled = false
            proguardFiles(
                getDefaultProguardFile("proguard-android-optimize.txt"),
                "proguard-rules.pro"
            )
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_11
        targetCompatibility = JavaVersion.VERSION_11
    }
    kotlinOptions {
        jvmTarget = "11"
    }
    buildFeatures {
        viewBinding = true
        compose = true
    }
    packaging {
        jniLibs {
            // CortexKernel AARs use c++_static (no packaged libc++_shared from our JNI).
            // Keep pickFirst for other native SDKs that still ship libc++_shared.so.
            pickFirsts += "**/libc++_shared.so"
        }
    }
}

dependencies {
    val cortexKernelVersion = cortexKernelVersion()
    // Resolved from mavenLocal() — publish first: make platform a
    implementation("com.cortexswarm.cortexkernel:CortexKernelCore:$cortexKernelVersion")
    implementation("com.cortexswarm.cortexkernel:CortexKernelMemory:$cortexKernelVersion")
    implementation("com.cortexswarm.cortexkernel:CortexKernelAiLiteRtLm:$cortexKernelVersion")

    implementation(libs.androidx.core.ktx)
    implementation(libs.androidx.appcompat)
    implementation(libs.material)
    implementation(libs.androidx.constraintlayout)
    implementation(libs.androidx.lifecycle.livedata.ktx)
    implementation(libs.androidx.lifecycle.viewmodel.ktx)
    implementation(libs.androidx.navigation.fragment.ktx)
    implementation(libs.androidx.navigation.ui.ktx)
    implementation(libs.kotlinx.serialization.json)
    implementation(platform(libs.androidx.compose.bom))
    implementation(libs.compose.ui)
    implementation(libs.compose.material3)
    implementation(libs.compose.material.icons.extended)
    implementation(libs.compose.ui.tooling.preview)
    implementation(libs.compose.runtime)
    implementation(libs.compose.runtime.livedata)
    implementation(libs.activity.compose)
    implementation(libs.navigation.compose)
    implementation(libs.lifecycle.runtime.compose)
    implementation(libs.lifecycle.viewmodel.compose)
    debugImplementation(libs.compose.ui.tooling)
    testImplementation(libs.junit)
    androidTestImplementation(libs.androidx.junit)
    androidTestImplementation(libs.androidx.espresso.core)
}