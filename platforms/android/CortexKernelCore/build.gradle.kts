import org.jetbrains.kotlin.gradle.dsl.JvmTarget

plugins {
    alias(libs.plugins.android.library)
    alias(libs.plugins.kotlin.android)
    `maven-publish`
}

group = "com.cortexswarm.cortexkernel"
version =
    (rootProject.findProperty("cortexKernelVersion") as String?)
        ?: error("Set cortexKernelVersion in gradle.properties (run: make set-version VERSION=x.y.z)")

android {
    namespace = "com.cortexswarm.cortexkernel.core"
    compileSdk = 36
    ndkVersion = libs.versions.ndk.get()

    defaultConfig {
        minSdk = 24
        consumerProguardFiles("consumer-rules.pro")

        externalNativeBuild {
            cmake {
                arguments(
                    "-DANDROID_STL=c++_static",
                    "-DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON",
                    "-DGLUECODIUM_BASE_OUTPUT_DIR_DEFAULT=${layout.buildDirectory.get().asFile}/generated/gluecodium",
                    "-DCK_WITH_LITERTLM=OFF",
                )
                targets("CortexKernelCore")
            }
        }
        ndk {
            abiFilters += listOf("arm64-v8a", "x86_64")
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = false
            proguardFiles(
                getDefaultProguardFile("proguard-android-optimize.txt"),
                "proguard-rules.pro",
            )
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_11
        targetCompatibility = JavaVersion.VERSION_11
    }

    externalNativeBuild {
        cmake {
            path = file("../../../CMakeLists.txt")
            version = "3.22.1"
        }
    }

    sourceSets {
        getByName("main") {
            // Full Gluecodium Android output: COMMON runtime + Kernel Lime “main” Kotlin.
            kotlin.srcDirs(
                "src/main/kotlin",
                "${layout.buildDirectory.get().asFile}/generated/gluecodium/CortexKernelCore/android-kotlin-cpp/common/android-kotlin",
                "${layout.buildDirectory.get().asFile}/generated/gluecodium/CortexKernelCore/android-kotlin-cpp/main/android-kotlin",
            )
        }
    }

    publishing {
        singleVariant("release")
    }

    packaging {
        jniLibs {
            // CMake output dir can contain other targets’ .so; ship only this module’s library.
            excludes += "**/libCortexKernelMemory.so"
            excludes += "**/libCortexKernelAiLiteRtLm.so"
        }
    }
}

kotlin {
    compilerOptions {
        jvmTarget.set(JvmTarget.JVM_11)
    }
}

tasks.configureEach {
    if (name == "compileDebugKotlin") {
        dependsOn("externalNativeBuildDebug")
    }
    if (name == "compileReleaseKotlin") {
        dependsOn("externalNativeBuildRelease")
    }
}

afterEvaluate {
    publishing {
        publications {
            register<MavenPublication>("mavenCortexKernelCore") {
                groupId = "com.cortexswarm.cortexkernel"
                artifactId = "CortexKernelCore"
                version = project.version.toString()
                from(components["release"])
            }
        }
    }
}

dependencies {
    implementation(libs.androidx.annotation)
}
