// Shared publishing setup for the three Android libraries, applied from each module:
//   apply(from = rootProject.file("gradle/central-publishing.gradle.kts"))
//
// It adds the POM fields Maven Central requires, a local "CentralBundle" repository
// (build/central-bundle, Maven layout) and PGP signing of every publication.
// Signing runs only when a key is supplied as a Gradle property, so ordinary
// builds and publishToMavenLocal need no secrets:
//   ORG_GRADLE_PROJECT_signingKey       ASCII-armored private key
//   ORG_GRADLE_PROJECT_signingPassword  its passphrase (may be empty)
// The root task `centralBundle` zips the repository for upload and refuses to run unsigned.

apply(plugin = "signing")

val moduleDescriptions =
    mapOf(
        "EdgeKernelCore" to "EdgeKernel core runtime for on-device AI on Android: sessions, scheduling and bindings.",
        "EdgeKernelMemory" to "EdgeKernel in-memory store for on-device AI on Android.",
        "EdgeKernelAI" to "EdgeKernel LiteRT-LM inference connectors for on-device AI on Android.",
    )
val repoUrl = "https://github.com/bgaurav7/edge-kernel-core"

afterEvaluate {
    extensions.configure<PublishingExtension> {
        publications.withType<MavenPublication>().configureEach {
            pom {
                name.set(artifactId)
                description.set(moduleDescriptions.getValue(project.name))
                url.set(repoUrl)
                licenses {
                    license {
                        name.set("The Apache License, Version 2.0")
                        url.set("https://www.apache.org/licenses/LICENSE-2.0.txt")
                    }
                }
                developers {
                    developer {
                        id.set("bgaurav7")
                        name.set("Gaurav Bansal")
                        url.set("https://github.com/bgaurav7")
                    }
                }
                scm {
                    connection.set("scm:git:$repoUrl.git")
                    developerConnection.set("scm:git:ssh://git@github.com/bgaurav7/edge-kernel-core.git")
                    url.set(repoUrl)
                }
            }
        }
        repositories {
            maven {
                name = "CentralBundle"
                url = uri(rootProject.layout.buildDirectory.dir("central-bundle"))
            }
        }
    }

    val signingKey = findProperty("signingKey") as String?
    if (!signingKey.isNullOrBlank()) {
        extensions.configure<SigningExtension> {
            useInMemoryPgpKeys(signingKey, (findProperty("signingPassword") as String?) ?: "")
            sign(extensions.getByType<PublishingExtension>().publications)
        }
    }
}
