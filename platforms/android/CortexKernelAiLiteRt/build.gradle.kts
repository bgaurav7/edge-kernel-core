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
    namespace = "com.cortexswarm.cortexkernel.ai.litert"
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
                    "-DCORTEX_KERNEL_WITH_LITERT_LM=ON",
                )
                targets("CortexKernelAiLiteRt")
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
            kotlin.srcDirs(
                "${layout.buildDirectory.get().asFile}/generated/gluecodium/CortexKernelAiLiteRt/android-kotlin-cpp/main/android-kotlin",
            )
            jniLibs.srcDirs(
                "${rootProject.projectDir}/third_party/litert/android_arm64",
                "${rootProject.projectDir}/third_party/litert/android_x86_64",
            )
        }
    }

    publishing {
        singleVariant("release")
    }

    packaging {
        jniLibs {
            // Connector links libCortexKernelCore.so; ship it only from :CortexKernelCore.
            excludes += "**/libCortexKernelCore.so"
            excludes += "**/libCortexKernelMemory.so"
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
            register<MavenPublication>("mavenCortexKernelAiLiteRt") {
                groupId = "com.cortexswarm.cortexkernel"
                artifactId = "CortexKernelAiLiteRt"
                version = project.version.toString()
                from(components["release"])
            }
        }
    }
}

dependencies {
    compileOnly(project(":CortexKernelCore"))
    implementation(libs.androidx.annotation)
}
