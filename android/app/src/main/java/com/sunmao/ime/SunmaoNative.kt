package com.sunmao.ime

object SunmaoNative {
    init {
        System.loadLibrary("sunmao_android")
    }

    external fun init(modelDir: String, scheme: Int, threads: Int): Boolean
    external fun setScheme(scheme: Int)
    external fun toggleMode(): String
    external fun handleChar(ch: Char): String
    external fun handleBackspace(): String
    external fun handleTab(shift: Boolean): String
    external fun pickCandidate(index: Int): String
    external fun handleSpace(): String
    external fun handleEnter(): String
    external fun snapshot(): String
    external fun reset()
}
