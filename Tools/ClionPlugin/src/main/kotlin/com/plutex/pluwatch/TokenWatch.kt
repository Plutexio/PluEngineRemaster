package com.plutex.pluwatch

/** Tells when a token file holds something new. What it held at creation is not new. */
class TokenWatch(private val readToken: () -> String?) {
    private var last = readToken()

    fun hasNewToken(): Boolean {
        val token = readToken() ?: return false
        return (token != last).also { last = token }
    }
}
