package io.github.bgaurav7.edgekernel.bench.harness

import android.content.Context
import java.io.File
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

object ReportStore {

    private const val MAX_TIMESTAMPED = 5
    private val fmt = SimpleDateFormat("yyyyMMdd_HHmmss", Locale.US)

    private fun dir(context: Context): File =
        File(context.getExternalFilesDir(null), "reports").also { it.mkdirs() }

    fun write(json: String, context: Context, timestamped: Boolean) {
        val d = dir(context)
        val name = if (timestamped) "ctrf-${fmt.format(Date())}.json" else "ctrf-report.json"
        File(d, name).writeText(json)
        if (timestamped) prune(d)
    }

    fun list(context: Context): List<File> =
        dir(context).listFiles { f -> f.name.endsWith(".json") }
            ?.sortedByDescending { it.lastModified() }
            ?: emptyList()

    fun delete(file: File) { file.delete() }

    fun deleteAll(context: Context) { dir(context).listFiles()?.forEach { it.delete() } }

    private fun prune(dir: File) {
        val files = dir.listFiles { f -> f.name.startsWith("ctrf-") && f.name != "ctrf-report.json" }
            ?.sortedByDescending { it.lastModified() } ?: return
        files.drop(MAX_TIMESTAMPED).forEach { it.delete() }
    }
}
