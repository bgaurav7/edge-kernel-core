import org.jetbrains.kotlin.gradle.dsl.JvmTarget

plugins {
    alias(libs.plugins.android.library)
    alias(libs.plugins.kotlin.android)
    `maven-publish`
}

group = "io.github.bgaurav7.litekernel"
version =
    (rootProject.findProperty("liteKernelVersion") as String?)
        ?: error("Set liteKernelVersion in gradle.properties (run: make set-version VERSION=x.y.z)")

android {
    namespace = "io.github.bgaurav7.litekernel.memory.inmemory"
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
                    "-DLITEKERNEL_WITH_LITERTLM=OFF",
                )
                targets("LiteKernelMemory")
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
            // MAIN_ONLY: Lime “main” Kotlin only; Gluecodium runtime from :LiteKernelCore (compileOnly).
            kotlin.srcDirs(
                "src/main/kotlin",
                "${layout.buildDirectory.get().asFile}/generated/gluecodium/LiteKernelMemory/android-kotlin-cpp/main/android-kotlin",
            )
        }
    }

    publishing {
        singleVariant("release")
    }

    packaging {
        jniLibs {
            // Memory links libLiteKernelCore.so; ship it only from :LiteKernelCore.
            excludes += "**/libLiteKernelCore.so"
            excludes += "**/libLiteKernelAI.so"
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
            register<MavenPublication>("mavenLiteKernelMemory") {
                groupId = "io.github.bgaurav7.litekernel"
                artifactId = "litekernel-memory"
                version = project.version.toString()
                from(components["release"])
            }
        }
    }
}

dependencies {
    api(project(":LiteKernelCore"))
    implementation(libs.androidx.core.ktx)
    implementation(libs.androidx.annotation)
}
