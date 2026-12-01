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
    namespace = "io.github.bgaurav7.litekernel.ai.litertlm"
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
                    "-DLITEKERNEL_WITH_LITERTLM=ON",
                )
                targets("LiteKernelAI")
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
                "src/main/kotlin",
                "${layout.buildDirectory.get().asFile}/generated/gluecodium/LiteKernelAI/android-kotlin-cpp/main/android-kotlin",
            )
            jniLibs.srcDir(layout.buildDirectory.dir("litert-jni-libs"))
        }
    }

    publishing {
        singleVariant("release")
    }

    packaging {
        jniLibs {
            // Connector links libLiteKernelCore.so; ship it only from :LiteKernelCore.
            excludes += "**/libLiteKernelCore.so"
            excludes += "**/libLiteKernelMemory.so"
        }
    }
}

val syncLiteRtLmRuntimeDeps by tasks.registering(Sync::class) {
    val liteRtLmRoot = rootProject.file("../../third_party/litert_lm/LiteRT-LM-0.11.0")
    val outRoot = layout.buildDirectory.dir("litert-jni-libs")
    into(outRoot)

    // All runtime libs live in prebuilt/ for 0.11.0+.
    // LiteRT-LM's auto_registration.cc tries dlopen("libLiteRtGpuAccelerator.so") etc.
    // at runtime; packaging them here makes them findable in the APK's extracted lib dir.
    val runtimeLibs = listOf(
        "libGemmaModelConstraintProvider.so",
        "libLiteRtGpuAccelerator.so",
        "libLiteRtOpenClAccelerator.so",
        "libLiteRtTopKOpenClSampler.so",
    )
    from(liteRtLmRoot.resolve("prebuilt/android_arm64")) {
        include(runtimeLibs)
        into("arm64-v8a")
    }
    from(liteRtLmRoot.resolve("prebuilt/android_x86_64")) {
        include(runtimeLibs)
        into("x86_64")
    }

    doFirst {
        val arm64Lib = liteRtLmRoot.resolve("prebuilt/android_arm64/libGemmaModelConstraintProvider.so")
        val x86Lib   = liteRtLmRoot.resolve("prebuilt/android_x86_64/libGemmaModelConstraintProvider.so")
        check(arm64Lib.isFile) {
            "Missing LiteRT runtime dependency: ${arm64Lib}. Run: make setup-deps ai litertlm"
        }
        check(x86Lib.isFile) {
            "Missing LiteRT runtime dependency: ${x86Lib}. Run: make setup-deps ai litertlm"
        }
    }
}

tasks.named("preBuild") {
    dependsOn(syncLiteRtLmRuntimeDeps)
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
            register<MavenPublication>("mavenLiteKernelAI") {
                groupId = "io.github.bgaurav7.litekernel"
                artifactId = "litekernel-ai"
                version = project.version.toString()
                from(components["release"])
            }
        }
    }
}

dependencies {
    api(project(":LiteKernelCore"))
    implementation(libs.androidx.annotation)
}
