package com.plutex.pluwatch

import com.intellij.openapi.actionSystem.ActionManager
import com.intellij.openapi.application.EDT
import com.intellij.openapi.fileEditor.FileDocumentManager
import com.intellij.openapi.project.Project
import com.intellij.openapi.wm.WindowManager
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

enum class ReloadOutcome { Accepted, Rejected, MissingAction }

// Looked up by ID because CMakeWorkspace lives in a module the CMake plugin marks as internal.
private const val RELOAD_ACTION_ID = "CMake.ReloadCMakeProject"

suspend fun triggerReload(project: Project, saveDocuments: Boolean): ReloadOutcome {
    val outcome = CompletableDeferred<ReloadOutcome>()
    withContext(Dispatchers.EDT) {
        if (saveDocuments) FileDocumentManager.getInstance().saveAllDocuments()
        val actionManager = ActionManager.getInstance()
        val action = actionManager.getAction(RELOAD_ACTION_ID)
        // The action finds its project through the component's data context.
        val component = WindowManager.getInstance().getFrame(project)?.rootPane
        when {
            action == null -> outcome.complete(ReloadOutcome.MissingAction)
            component == null -> outcome.complete(ReloadOutcome.Rejected)
            else -> actionManager.tryToExecute(action, null, component, "PluWatch", true)
                .doWhenDone(Runnable { outcome.complete(ReloadOutcome.Accepted) })
                .doWhenRejected(Runnable { outcome.complete(ReloadOutcome.Rejected) })
        }
    }
    return outcome.await()
}
