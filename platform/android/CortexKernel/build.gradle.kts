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

    publishing {
        singleVariant("release")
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
