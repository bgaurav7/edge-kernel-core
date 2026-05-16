// Top-level build file where you can add configuration options common to all sub-projects/modules.
//
// Publish all Android libraries to the local Maven repository (~/.m2/repository):
//   ./gradlew publishToMavenLocal
//   make platform a   (from repo root; same task via ANDROID_GRADLE_TASK)
//
// Artifacts: com.cortexswarm.cortexkernel:{CortexKernelCore,CortexKernelMemory,CortexKernelAiLiteRtLm}:<version>
plugins {
    alias(libs.plugins.android.library) apply false
    alias(libs.plugins.kotlin.android) apply false
}

tasks.register("publishAllToMavenLocal") {
    group = "publishing"
    description =
        "Publishes CortexKernelCore, CortexKernelMemory, and CortexKernelAiLiteRtLm to Maven Local"
    dependsOn(
        ":CortexKernelCore:publishToMavenLocal",
        ":CortexKernelMemory:publishToMavenLocal",
        ":CortexKernelAiLiteRtLm:publishToMavenLocal",
    )
}