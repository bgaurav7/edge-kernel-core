import org.jetbrains.kotlin.gradle.dsl.JvmTarget

plugins {
    alias(libs.plugins.android.library)
    alias(libs.plugins.kotlin.android)
    `maven-publish`
}

apply(from = rootProject.file("gradle/central-publishing.gradle.kts"))

group = "io.github.bgaurav7.edgekernel"
version =
    (rootProject.findProperty("edgeKernelVersion") as String?)
        ?: error("Set edgeKernelVersion in gradle.properties (run: make set-version VERSION=x.y.z)")

android {
    namespace = "io.github.bgaurav7.edgekernel.core"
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
                    "-DEDGEKERNEL_WITH_LITERTLM=OFF",
                )
                targets("EdgeKernelCore")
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
                "${layout.buildDirectory.get().asFile}/generated/gluecodium/EdgeKernelCore/android-kotlin-cpp/common/android-kotlin",
                "${layout.buildDirectory.get().asFile}/generated/gluecodium/EdgeKernelCore/android-kotlin-cpp/main/android-kotlin",
            )
        }
    }

    publishing {
        singleVariant("release") {
            withSourcesJar()
            withJavadocJar()
        }
    }

    packaging {
        jniLibs {
            // CMake output dir can contain other targets’ .so; ship only this module’s library.
            excludes += "**/libEdgeKernelMemory.so"
            excludes += "**/libEdgeKernelAI.so"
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
            register<MavenPublication>("mavenEdgeKernelCore") {
                groupId = "io.github.bgaurav7.edgekernel"
                artifactId = "edge-kernel-core"
                version = project.version.toString()
                from(components["release"])
            }
        }
    }
}

dependencies {
    implementation(libs.androidx.annotation)
}
