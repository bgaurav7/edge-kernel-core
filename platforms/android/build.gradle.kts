// Top-level build file where you can add configuration options common to all sub-projects/modules.
//
// Publish all Android libraries to the local Maven repository (~/.m2/repository):
//   ./gradlew publishToMavenLocal
//   make platform a   (from repo root; same task via ANDROID_GRADLE_TASK)
//
// Artifacts: io.github.bgaurav7.edgekernel:{edge-kernel-core,edge-kernel-memory,edge-kernel-ai}:<version>
//
// Maven Central bundle (signed; needs ORG_GRADLE_PROJECT_signingKey, see gradle/central-publishing.gradle.kts):
//   ./gradlew centralBundle   ->   build/edgekernel-<version>-central-bundle.zip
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

val bundleVersion = (findProperty("edgeKernelVersion") as String?) ?: ""

// Runs before any build work, so a missing key or a SNAPSHOT fails in seconds, not after the native builds.
val verifyBundleInputs =
    tasks.register("verifyBundleInputs") {
        doFirst {
            require(bundleVersion.isNotEmpty() && !bundleVersion.endsWith("-SNAPSHOT")) {
                "edgeKernelVersion must be a release version, got '$bundleVersion'"
            }
            require(!(findProperty("signingKey") as String?).isNullOrBlank()) {
                "signingKey is not set: refusing to build an unsigned bundle (set ORG_GRADLE_PROJECT_signingKey)"
            }
        }
    }

val cleanCentralBundle =
    tasks.register<Delete>("cleanCentralBundle") {
        mustRunAfter(verifyBundleInputs)
        delete(layout.buildDirectory.dir("central-bundle"))
    }

// Everything Maven Central needs in one zip: three libraries with sources, javadoc, POM, signatures
// and checksums, in Maven repository layout. Never built unsigned and never for a SNAPSHOT.
tasks.register<Zip>("centralBundle") {
    group = "publishing"
    description = "Builds the signed Maven Central bundle zip for the three Android libraries"
    dependsOn(verifyBundleInputs, cleanCentralBundle)
    subprojects.forEach { sub ->
        val publish = sub.tasks.matching { it.name == "publishAllPublicationsToCentralBundleRepository" }
        dependsOn(publish)
        publish.configureEach { mustRunAfter(verifyBundleInputs, cleanCentralBundle) }
    }
    from(layout.buildDirectory.dir("central-bundle"))
    destinationDirectory.set(layout.buildDirectory)
    archiveFileName.set("edgekernel-$bundleVersion-central-bundle.zip")
}
