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
        // Release artifacts only: no local repositories, so a passing build
        // proves the published release exists on Maven Central.
        google()
        mavenCentral()
    }
}

rootProject.name = "EdgeKernelReleaseCheck"
include(":app")
