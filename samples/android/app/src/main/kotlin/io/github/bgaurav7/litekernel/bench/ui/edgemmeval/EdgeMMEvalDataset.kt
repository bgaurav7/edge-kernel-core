package io.github.bgaurav7.litekernel.bench.ui.edgemmeval

class EdgeMMEvalDataset(
    val entries: List<EdgeMMSample>,
    val source:  String = "metadata",
) {
    val size: Int get() = entries.size
    operator fun get(idx: Int): EdgeMMSample = entries[idx]

    fun filterByModalities(modalities: List<String>): EdgeMMEvalDataset =
        if (modalities.isEmpty()) this
        else EdgeMMEvalDataset(
            entries = entries.filter { it.modality in modalities },
            source  = source
        )

    fun validate(): List<String> = entries.mapNotNull { s ->
        when {
            s.test_id.isBlank()                              -> "${s.test_id}: blank test_id"
            s.modality.isBlank()                             -> "${s.test_id}: blank modality"
            s.allRefs.isEmpty() && s.modality != "tool_call" -> "${s.test_id}: no reference"
            else                                             -> null
        }
    }
}
