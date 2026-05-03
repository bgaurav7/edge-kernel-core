package com.cortexswarm.cortexkernel.bench.harness

import android.content.Context
import java.io.File

object ModelPathResolver {

    fun resolve(context: Context, relativePath: String): String =
        File(context.filesDir, relativePath).absolutePath

    fun exists(context: Context, relativePath: String): Boolean =
        File(context.filesDir, relativePath).isFile
}
