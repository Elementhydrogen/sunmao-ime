package com.sunmao.ime

import android.content.Context
import java.io.File
import java.io.FileOutputStream

object ModelManager {
    private val MODEL_FILES = listOf("charmap.tsv", "gpt2.gguf", "gpt2-en.gguf")
    private val lock = Any()

    fun modelDir(context: Context): File = File(context.filesDir, "models").apply { mkdirs() }

    fun allReady(context: Context): Boolean {
        val dir = modelDir(context)
        return MODEL_FILES.all { name ->
            val f = File(dir, name)
            f.exists() && f.length() > 1024
        }
    }

    fun ensureModelsExtracted(context: Context, onProgress: ((String) -> Unit)? = null): File {
        synchronized(lock) {
            val dir = modelDir(context)
            for (name in MODEL_FILES) {
                val dest = File(dir, name)
                if (dest.exists() && dest.length() > 1024) continue
                onProgress?.invoke("正在释放内置模型: $name ...")
                val tmp = File(dir, "$name.tmp")
                context.assets.open("models/$name").use { input ->
                    FileOutputStream(tmp).use { output ->
                        input.copyTo(output, bufferSize = 65536)
                    }
                }
                if (dest.exists()) dest.delete()
                tmp.renameTo(dest)
            }
            return dir
        }
    }
}
