plugins {
    alias(libs.plugins.android.application)
    alias(libs.plugins.kotlin.android)
}

// The release version comes only from -PedgeKernelVersion on the command line.
// There is intentionally no default here: without it the build must fail loudly.
fun edgeKernelVersion(): String =
    (rootProject.findProperty("edgeKernelVersion") as String?)
        ?: error("Set edgeKernelVersion with -PedgeKernelVersion=X.Y.Z (it has no default)")

android {
    namespace = "io.github.bgaurav7.edgekernel.releasecheck"
    compileSdk = 36

    defaultConfig {
        applicationId = "io.github.bgaurav7.edgekernel.releasecheck"
        minSdk = 26
        targetSdk = 36
        versionCode = 1
        versionName = edgeKernelVersion()
        testInstrumentationRunner = "androidx.test.runner.AndroidJUnitRunner"
    }

    buildTypes {
        release {
            isMinifyEnabled = false
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_11
        targetCompatibility = JavaVersion.VERSION_11
    }
    kotlinOptions {
        jvmTarget = "11"
    }
}

dependencies {
    val edgeKernelVersion = edgeKernelVersion()
    implementation("io.github.bgaurav7.edgekernel:edge-kernel-core:$edgeKernelVersion")
    implementation("io.github.bgaurav7.edgekernel:edge-kernel-memory:$edgeKernelVersion")
    implementation("io.github.bgaurav7.edgekernel:edge-kernel-ai:$edgeKernelVersion")
    // Needs a model, so only scripts/smoke-test.sh runs it.
    androidTestImplementation("androidx.test.ext:junit:1.3.0")
    androidTestImplementation("androidx.test:runner:1.7.0")
}
