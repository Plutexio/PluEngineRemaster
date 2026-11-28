package com.plutex.pluwatch

import java.io.IOException
import java.nio.file.Files
import java.nio.file.Path
import kotlinx.coroutines.CancellationException

enum class PollResult { Idle, Reloaded, Retry, Stop, Failed }

/**
 * Decides what a poll of the request file means. Knows nothing about the IDE.
 *
 * A request already there when the handler is created is ignored. It would be acted on while the
 * project is still opening, and a reload asked for before CLion's CMake workspace is ready makes
 * CLion skip every later reload until it is restarted.
 */
class RequestHandler(
    private val readToken: () -> String?,
    private val reload: suspend () -> ReloadOutcome,
    private val onError: (Throwable) -> Unit,
) {
    private var handled = readToken()
    private var failed = false

    suspend fun poll(): PollResult {
        if (failed) return PollResult.Failed
        val token = readToken()
        if (token == null || token == handled) return PollResult.Idle
        val outcome = try {
            reload()
        } catch (e: CancellationException) {
            throw e
        } catch (e: Exception) {
            failed = true
            onError(e)
            return PollResult.Failed
        }
        return when (outcome) {
            ReloadOutcome.Accepted -> {
                handled = token
                PollResult.Reloaded
            }
            ReloadOutcome.Rejected -> PollResult.Retry
            ReloadOutcome.MissingAction -> PollResult.Stop
        }
    }
}

/** The token in the request file, or null when there is none to read yet. */
fun readRequestToken(path: Path): String? =
    try {
        Files.readString(path).trim().ifEmpty { null }
    } catch (_: IOException) {
        null
    }
