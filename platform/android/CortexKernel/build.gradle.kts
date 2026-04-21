plugins {
    alias(libs.plugins.android.library)
    `maven-publish`
}

group = "com.cortexswarm"
version =
    (rootProject.findProperty("cortexKernelVersion") as String?)
        ?: error("Set cortexKernelVersion in gradle.properties (run: make set-version VERSION=x.y.z)")

android {
    namespace = "com.cortexswarm.cortexkernel"
    compileSdk = 36

    defaultConfig {
        minSdk = 24
        consumerProguardFiles("consumer-rules.pro")

        externalNativeBuild {
            cmake {
                arguments(
                    "-DANDROID_STL=c++_shared",
                    "-DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON",
                    "-DGLUECODIUM_BASE_OUTPUT_DIR_DEFAULT=${layout.buildDirectory.get().asFile}/generated/gluecodium",
                )
                targets("CortexKernel")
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
            // Full Gluecodium Android output: COMMON runtime + Kernel Lime “main” Java.
            java.srcDirs(
                "${layout.buildDirectory.get().asFile}/generated/gluecodium/CortexKernel/android-cpp/common/android",
                "${layout.buildDirectory.get().asFile}/generated/gluecodium/CortexKernel/android-cpp/main/android",
            )
        }
    }

    publishing {
        singleVariant("release")
    }

    packaging {
        jniLibs {
            // CMake output dir can contain other targets’ .so; ship only this module’s library.
            excludes += "**/libCortexKernelGreeter.so"
            excludes += "**/libCortexKernelConnectorsLiteRT.so"
        }
    }
}

tasks.configureEach {
    if (name == "javaPreCompileDebug" || name == "compileDebugJavaWithJavac") {
        dependsOn("externalNativeBuildDebug")
    }
    if (name == "javaPreCompileRelease" || name == "compileReleaseJavaWithJavac") {
        dependsOn("externalNativeBuildRelease")
    }
}

afterEvaluate {
    publishing {
        publications {
            register<MavenPublication>("mavenCortexKernel") {
                groupId = "com.cortexswarm"
                artifactId = "CortexKernel"
                version = project.version.toString()
                from(components["release"])
            }
        }
    }
}

dependencies {
    implementation(libs.androidx.annotation)
}
