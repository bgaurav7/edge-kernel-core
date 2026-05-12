pluginManagement {
    repositories {
        google {
            content {
                includeGroupByRegex("com\\.android.*")
                includeGroupByRegex("com\\.google.*")
                includeGroupByRegex("androidx.*")
            }
        }
        mavenCentral()
        gradlePluginPortal()
    }
}

// Build the Memory AAR from ../../platforms/android (debug/release variants) instead of a hardcoded AAR path.
includeBuild("../../platforms/android") {
    dependencySubstitution {
        substitute(module("com.cortexswarm.cortexkernel:CortexKernelCore")).using(project(":CortexKernelCore"))
        substitute(module("com.cortexswarm.cortexkernel:CortexKernelMemory")).using(project(":CortexKernelMemory"))
        substitute(module("com.cortexswarm.cortexkernel:CortexKernelAiLiteRtLm")).using(
            project(":CortexKernelAiLiteRtLm"),
        )
    }
}

dependencyResolutionManagement {
    repositoriesMode.set(RepositoriesMode.FAIL_ON_PROJECT_REPOS)
    repositories {
        google()
        mavenCentral()
    }
}

rootProject.name = "CortexKernelBench"
include(":app")
