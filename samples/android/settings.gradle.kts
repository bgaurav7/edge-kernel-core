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

// Build the Greeter AAR from ../../platform/android (debug/release variants) instead of a hardcoded AAR path.
includeBuild("../../platform/android") {
    dependencySubstitution {
        substitute(module("com.cortexswarm.cortexkernel:CortexKernelGreeter")).using(project(":CortexKernelGreeter"))
        substitute(module("com.cortexswarm:CortexKernel")).using(project(":CortexKernel"))
        substitute(module("com.cortexswarm:CortexKernel.Connectors.LiteRT")).using(
            project(":CortexKernelConnectorsLiteRT"),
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

rootProject.name = "CortexKernelDemo"
include(":app")
