package io.github.bgaurav7.edgekernel.bench.harness

import android.app.Application
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

private const val CACHE_TTL_MS = 5 * 60 * 1_000L

data class BackendProbeResult(
    val backend: String,
    val available: Boolean,
    val error: String? = null,
    val timestampMs: Long = System.currentTimeMillis()
)

object BackendProber {

    private val cache = mutableMapOf<String, BackendProbeResult>()

    suspend fun probe(app: Application, backend: String): BackendProbeResult {
        cache[backend]?.let { cached ->
            if (System.currentTimeMillis() - cached.timestampMs < CACHE_TTL_MS) return cached
            cache.remove(backend)
        }
        return withContext(Dispatchers.IO) {
            val relativePath = "litertlm/gemma-4-E2B-it.litertlm"
            if (!ModelPathResolver.exists(app, relativePath)) {
                return@withContext BackendProbeResult(
                    backend   = backend,
                    available = false,
                    error     = "Model file not found for probing"
                ).also { cache[backend] = it }
            }
            val path = ModelPathResolver.resolve(app, relativePath)
            val key  = EngineHolder.keyFor(path, backend)
            val result = runCatching {
                EngineHolder.load(path, backend)
                EngineHolder.unload(key)
                BackendProbeResult(backend = backend, available = true)
            }.getOrElse { e ->
                BackendProbeResult(backend = backend, available = false, error = e.message)
            }
            cache[backend] = result
            result
        }
    }

    suspend fun probeAll(app: Application, backends: List<String> = listOf("cpu", "gpu", "npu")): List<BackendProbeResult> =
        backends.map { probe(app, it) }

    fun clearCache() = cache.clear()
}
