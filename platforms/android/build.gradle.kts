// Top-level build file where you can add configuration options common to all sub-projects/modules.
//
// Publish all Android libraries to the local Maven repository (~/.m2/repository):
//   ./gradlew publishToMavenLocal
//   make platform a   (from repo root; same task via ANDROID_GRADLE_TASK)
//
// Artifacts: io.github.bgaurav7.edgekernel:{EdgeKernelCore,EdgeKernelMemory,EdgeKernelAI}:<version>
plugins {
    alias(libs.plugins.android.library) apply false
    alias(libs.plugins.kotlin.android) apply false
}

tasks.register("publishAllToMavenLocal") {
    group = "publishing"
    description =
        "Publishes EdgeKernelCore, EdgeKernelMemory, and EdgeKernelAI to Maven Local"
    dependsOn(
        ":EdgeKernelCore:publishToMavenLocal",
        ":EdgeKernelMemory:publishToMavenLocal",
        ":EdgeKernelAI:publishToMavenLocal",
    )
}