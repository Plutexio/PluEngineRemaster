package com.plutex.pluwatch

import com.intellij.notification.NotificationGroupManager
import com.intellij.notification.NotificationType
import com.intellij.openapi.diagnostic.logger
import com.intellij.openapi.project.Project
import com.intellij.openapi.startup.ProjectActivity
import java.nio.file.Files
import java.nio.file.Path
import kotlin.time.Duration.Companion.milliseconds
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.withContext

private val LOG = logger<PluWatchStartup>()
private val POLL_INTERVAL = 500.milliseconds

/** Refreshes the generated code and runs CLion's CMake reload when PluWatch announces them. */
class PluWatchStartup : ProjectActivity {
    override suspend fun execute(project: Project) {
        val root = Path.of(project.basePath ?: return)
        if (!withContext(Dispatchers.IO) { Files.exists(root.resolve("PythonTools/PluWatch.py")) }) return

        val cacheDir = root.resolve("ReflectionCache")
        val request = cacheDir.resolve(".pluwatch/reload-request")
        val generated = withContext(Dispatchers.IO) {
            TokenWatch { readRequestToken(cacheDir.resolve(".pluwatch/generated")) }
        }
        // A request that keeps being rejected must not save the user's documents twice a second.
        var firstAttempt = true
        val handler = withContext(Dispatchers.IO) {
            RequestHandler(
                readToken = { readRequestToken(request) },
                reload = {
                    // Also here: the two tokens may have been written between the two reads of a poll.
                    if (firstAttempt) refreshGeneratedFiles(cacheDir)
                    triggerReload(project, firstAttempt).also { firstAttempt = it != ReloadOutcome.Rejected }
                },
                onError = { LOG.warn("PluWatch: reload failed", it) },
            )
        }
        while (true) {
            withContext(Dispatchers.IO) {
                if (generated.hasNewToken()) refreshGeneratedFiles(cacheDir)
            }
            when (withContext(Dispatchers.IO) { handler.poll() }) {
                PollResult.Idle, PollResult.Retry -> {}
                PollResult.Reloaded -> LOG.info("PluWatch: CMake reload requested")
                PollResult.Stop -> return notifyError(
                    project,
                    "PluWatch: this CLion has no CMake reload action (CMake.ReloadCMakeProject). Automatic reload is off.",
                )
                PollResult.Failed -> return notifyError(
                    project,
                    "PluWatch: CLion could not reload the CMake project. Restart CLion: until then reloads may be skipped, also manual ones.",
                )
            }
            delay(POLL_INTERVAL)
        }
    }

    private fun notifyError(project: Project, text: String) {
        NotificationGroupManager.getInstance().getNotificationGroup("PluWatch")
            .createNotification(text, NotificationType.ERROR).notify(project)
    }
}
