package io.github.bgaurav7.edgekernel.bench.harness

import android.content.Context

class AppSettings(context: Context) {

    private val prefs = context.getSharedPreferences("edgekernel_sample_prefs", Context.MODE_PRIVATE)

    var timestampedReports: Boolean
        get()      = prefs.getBoolean("timestamped_reports", false)
        set(value) { prefs.edit().putBoolean("timestamped_reports", value).apply() }
}
