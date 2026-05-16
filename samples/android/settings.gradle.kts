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

dependencyResolutionManagement {
    repositoriesMode.set(RepositoriesMode.FAIL_ON_PROJECT_REPOS)
    repositories {
        // CortexKernel AARs from platforms/android (make platform a → publishToMavenLocal).
        mavenLocal()
        google()
        mavenCentral()
    }
}

rootProject.name = "CortexKernelBench"
include(":app")
