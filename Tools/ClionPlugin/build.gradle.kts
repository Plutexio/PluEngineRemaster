import org.jetbrains.intellij.platform.gradle.TestFrameworkType

plugins {
    id("org.jetbrains.kotlin.jvm") version "2.4.0"
    id("org.jetbrains.intellij.platform") version "2.19.0"
}

group = "com.plutex.pluwatch"
version = "0.1.2"

repositories {
    mavenCentral()
    intellijPlatform { defaultRepositories() }
}

// The plugin is built against the CLion that is installed here; override with -PclionPath=<dir>.
val clionPath = providers.gradleProperty("clionPath").orElse(
    providers.systemProperty("user.home").map { "$it/.local/share/JetBrains/Toolbox/apps/clion" }
)

dependencies {
    intellijPlatform {
        local(clionPath)
        testFramework(TestFrameworkType.Platform)
    }
    testImplementation("junit:junit:4.13.2")
}

kotlin { jvmToolchain(25) }

intellijPlatform {
    buildSearchableOptions = false
    pluginConfiguration {
        ideaVersion {
            sinceBuild = "263"
            untilBuild = "263.*"
        }
    }
}
