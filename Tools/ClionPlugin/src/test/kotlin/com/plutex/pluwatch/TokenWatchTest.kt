package com.plutex.pluwatch

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class TokenWatchTest {
    private var token: String? = "token-1"
    private val watch by lazy { TokenWatch { token } }

    @Test
    fun tokenPresentAtStartIsNotNew() {
        assertFalse(watch.hasNewToken())
    }

    @Test
    fun newTokenIsReportedOnce() {
        watch.hasNewToken()
        token = "token-2"
        assertTrue(watch.hasNewToken())
        assertFalse(watch.hasNewToken())
    }

    @Test
    fun firstTokenEverIsNew() {
        token = null
        assertFalse(watch.hasNewToken())
        token = "token-1"
        assertTrue(watch.hasNewToken())
    }

    @Test
    fun deletedFileIsNotANewToken() {
        watch.hasNewToken()
        token = null
        assertFalse(watch.hasNewToken())
        token = "token-1"
        assertFalse(watch.hasNewToken())
    }
}
