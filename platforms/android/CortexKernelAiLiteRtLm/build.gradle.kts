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
    namespace = "com.cortexswarm.cortexkernel.ai.litertlm"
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
                    "-DCK_WITH_LITERTLM=ON",
                )
                targets("CortexKernelAiLiteRtLm")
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
                "${layout.buildDirectory.get().asFile}/generated/gluecodium/CortexKernelAiLiteRtLm/android-kotlin-cpp/main/android-kotlin",
            )
            jniLibs.srcDir(layout.buildDirectory.dir("litert-jni-libs"))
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

val syncLiteRtLmRuntimeDeps by tasks.registering(Sync::class) {
    val liteRtLmRoot = rootProject.file("../../third_party/litert_lm/LiteRT-LM-0.10.2")
    val outRoot = layout.buildDirectory.dir("litert-jni-libs")
    into(outRoot)

    // Constraint provider (required — built by Bazel during setup-deps)
    from(
        liteRtLmRoot.resolve(
            "bazel-out/arm64-v8a-opt/bin/_solib_arm64-v8a/" +
                "_U_S_Sruntime_Scomponents_Sconstrained_Udecoding_Cgemma_Umodel_Uconstraint_Uprovider_Ushared_Ulib___Uprebuilt_Sandroid_Uarm64/" +
                "libGemmaModelConstraintProvider.so",
        ),
    ) {
        into("arm64-v8a")
    }
    from(
        liteRtLmRoot.resolve(
            "bazel-out/x86_64-opt/bin/_solib_x86_64/" +
                "_U_S_Sruntime_Scomponents_Sconstrained_Udecoding_Cgemma_Umodel_Uconstraint_Uprovider_Ushared_Ulib___Uprebuilt_Sandroid_Ux86_U64/" +
                "libGemmaModelConstraintProvider.so",
        ),
    ) {
        into("x86_64")
    }

    // GPU accelerator plugins (optional — present in prebuilt after setup-deps).
    // LiteRT-LM's auto_registration.cc tries dlopen("libLiteRtGpuAccelerator.so")
    // etc. at runtime; packaging them here makes them findable in the APK's
    // extracted lib directory so dlopen succeeds on device.
    val gpuLibs = listOf(
        "libLiteRtGpuAccelerator.so",
        "libLiteRtOpenClAccelerator.so",
        "libLiteRtWebGpuAccelerator.so",
        "libLiteRtTopKOpenClSampler.so",
        "libLiteRtTopKWebGpuSampler.so",
    )
    from(liteRtLmRoot.resolve("prebuilt/android_arm64")) {
        include(gpuLibs)
        into("arm64-v8a")
    }
    from(liteRtLmRoot.resolve("prebuilt/android_x86_64")) {
        include(gpuLibs)
        into("x86_64")
    }

    doFirst {
        val arm64Lib =
            liteRtLmRoot.resolve(
                "bazel-out/arm64-v8a-opt/bin/_solib_arm64-v8a/" +
                    "_U_S_Sruntime_Scomponents_Sconstrained_Udecoding_Cgemma_Umodel_Uconstraint_Uprovider_Ushared_Ulib___Uprebuilt_Sandroid_Uarm64/" +
                    "libGemmaModelConstraintProvider.so",
            )
        val x86Lib =
            liteRtLmRoot.resolve(
                "bazel-out/x86_64-opt/bin/_solib_x86_64/" +
                    "_U_S_Sruntime_Scomponents_Sconstrained_Udecoding_Cgemma_Umodel_Uconstraint_Uprovider_Ushared_Ulib___Uprebuilt_Sandroid_Ux86_U64/" +
                    "libGemmaModelConstraintProvider.so",
            )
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
            register<MavenPublication>("mavenCortexKernelAiLiteRtLm") {
                groupId = "com.cortexswarm.cortexkernel"
                artifactId = "CortexKernelAiLiteRtLm"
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
