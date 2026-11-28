package com.plutex.pluwatch

import com.intellij.openapi.diagnostic.logger
import com.intellij.openapi.vfs.VfsUtil
import java.nio.file.Path
import kotlinx.coroutines.CancellationException

private val LOG = logger<PluWatchStartup>()

/**
 * Makes CLion read the generated code from disk now. It is written by another process, and left alone
 * CLion notices that many seconds late, in the meantime not knowing the new REFLECTION_BODY macros.
 *
 * Blocks until CLion has applied the changes, so call it on a background thread and not under a read lock.
 */
fun refreshGeneratedFiles(cacheDir: Path) {
    try {
        VfsUtil.markDirtyAndRefresh(false, true, true, cacheDir)
    } catch (e: CancellationException) {
        throw e
    } catch (e: Exception) {
        LOG.warn("PluWatch: could not refresh $cacheDir", e)
    }
}
