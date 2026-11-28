package com.plutex.pluwatch

import java.nio.file.Files
import java.nio.file.Path
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class RequestHandlerTest {
    @get:Rule
    val folder = TemporaryFolder()

    private var token: String? = "token-1"
    private var reloads = 0

    private fun handler(vararg outcomes: ReloadOutcome) =
        RequestHandler({ token }, { outcomes[reloads++] }, { throw it })

    private fun RequestHandler.pollNow() = runBlocking { poll() }

    @Test
    fun tokenWaitingAtStartIsIgnored() {
        val handler = handler()
        assertEquals(PollResult.Idle, handler.pollNow())
        assertEquals(0, reloads)
    }

    @Test
    fun newTokenReloadsOnce() {
        val handler = handler(ReloadOutcome.Accepted)
        token = "token-2"
        assertEquals(PollResult.Reloaded, handler.pollNow())
        assertEquals(PollResult.Idle, handler.pollNow())
        assertEquals(1, reloads)
    }

    @Test
    fun eachNewTokenReloads() {
        val handler = handler(ReloadOutcome.Accepted, ReloadOutcome.Accepted)
        token = "token-2"
        handler.pollNow()
        token = "token-3"
        assertEquals(PollResult.Reloaded, handler.pollNow())
    }

    @Test
    fun firstTokenEverReloads() {
        token = null
        val handler = handler(ReloadOutcome.Accepted)
        assertEquals(PollResult.Idle, handler.pollNow())
        token = "token-1"
        assertEquals(PollResult.Reloaded, handler.pollNow())
    }

    @Test
    fun rejectedTokenIsRetried() {
        val handler = handler(ReloadOutcome.Rejected, ReloadOutcome.Accepted)
        token = "token-2"
        assertEquals(PollResult.Retry, handler.pollNow())
        assertEquals(PollResult.Reloaded, handler.pollNow())
    }

    @Test
    fun missingActionStops() {
        val handler = handler(ReloadOutcome.MissingAction)
        token = "token-2"
        assertEquals(PollResult.Stop, handler.pollNow())
    }

    @Test
    fun failedReloadIsReportedAndNotRetried() {
        val failure = IllegalStateException("CMakeWorkspace is not initialized.")
        val errors = mutableListOf<Throwable>()
        val handler = RequestHandler({ token }, { reloads++; throw failure }, { errors.add(it) })
        token = "token-2"
        assertEquals(PollResult.Failed, handler.pollNow())
        assertEquals(listOf<Throwable>(failure), errors)
        // Every further call would push CLion's count of waiting reloads up again.
        assertEquals(PollResult.Failed, handler.pollNow())
        assertEquals(1, reloads)
        assertEquals(listOf<Throwable>(failure), errors)
    }

    @Test
    fun cancellationIsNotSwallowed() {
        val handler = RequestHandler({ token }, { throw CancellationException("closing") }, {})
        token = "token-2"
        assertThrows(CancellationException::class.java) { handler.pollNow() }
    }

    @Test
    fun missingTokenIsIdle() {
        token = null
        assertEquals(PollResult.Idle, handler().pollNow())
        assertEquals(0, reloads)
    }

    @Test
    fun missingOrEmptyFileHasNoToken() {
        assertNull(readRequestToken(folder.root.toPath().resolve("missing")))
        assertNull(readRequestToken(folder.newFolder("directory").toPath()))
        assertNull(readRequestToken(write("")))
        assertNull(readRequestToken(write(" \n")))
    }

    @Test
    fun tokenIsTrimmed() {
        assertEquals("abc", readRequestToken(write("abc\n")))
    }

    private fun write(text: String): Path = Files.writeString(folder.newFile().toPath(), text)
}
