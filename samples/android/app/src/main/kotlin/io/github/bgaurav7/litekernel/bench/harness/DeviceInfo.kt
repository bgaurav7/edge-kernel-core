package io.github.bgaurav7.litekernel.bench.harness

import android.os.Build

object DeviceInfo {

    val manufacturer: String get() = Build.MANUFACTURER
    val model: String        get() = Build.MODEL
    val osVersion: String    get() = "Android ${Build.VERSION.RELEASE} (API ${Build.VERSION.SDK_INT})"
    val socModel: String     get() = runCatching {
        @Suppress("DiscouragedPrivateApi")
        Class.forName("android.os.SystemProperties")
            .getMethod("get", String::class.java, String::class.java)
            .invoke(null, "ro.soc.model", "") as String
    }.getOrNull()?.takeIf { it.isNotEmpty() } ?: Build.HARDWARE

    val cpuAbi: String get() = Build.SUPPORTED_ABIS.firstOrNull() ?: "unknown"

    fun toMap(): Map<String, String> = mapOf(
        "manufacturer" to manufacturer,
        "model"        to model,
        "os_version"   to osVersion,
        "soc_model"    to socModel,
        "cpu_abi"      to cpuAbi,
    )
}
