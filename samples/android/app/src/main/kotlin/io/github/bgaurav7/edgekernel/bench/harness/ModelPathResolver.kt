package io.github.bgaurav7.edgekernel.bench.harness

import android.content.Context
import java.io.File

object ModelPathResolver {

    fun resolve(context: Context, relativePath: String): String =
        File(context.filesDir, relativePath).absolutePath

    fun exists(context: Context, relativePath: String): Boolean =
        File(context.filesDir, relativePath).isFile

    fun listModels(context: Context): List<String> {
        val dir = File(context.filesDir, "litertlm")
        val found = dir.listFiles { f -> f.isFile && f.name.endsWith(".litertlm") }
            ?.map { "litertlm/${it.name}" }
            ?.sorted()
            ?: emptyList()
        return found.ifEmpty { listOf("litertlm/gemma-4-E2B-it.litertlm") }
    }
}
