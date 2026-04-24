package com.cortexswarm.cortexkernel.demo.ui.home

// Three dependencies (Memory / Kernel / CortexKernelAILiteRT) match iOS SwiftPM products and imports.

import androidx.lifecycle.LiveData
import androidx.lifecycle.MutableLiveData
import androidx.lifecycle.ViewModel
import com.cortexswarm.cortexkernel.connectors.ai.litert.LiteRTConnector
import com.cortexswarm.cortexkernel.connectors.memory.inmemory.LanguageCode
import com.cortexswarm.cortexkernel.connectors.memory.inmemory.Memory
import com.cortexswarm.cortexkernel.core.kernel.Kernel

class HomeViewModel : ViewModel() {

    private val _text = MutableLiveData<String>().apply {
        val memory = Memory("Demo")
        val memoryBlock =
            listOf(
                    LanguageCode.EN,
                    LanguageCode.DE,
                    LanguageCode.ES,
                    LanguageCode.FR,
                )
                .joinToString("\n\n") { lang -> memory.greet(lang) }
        val kernel = Kernel()
        val litert = LiteRTConnector()
        value =
            listOf(memoryBlock, kernel.helloWorld(), litert.helloWorld())
                .joinToString("\n\n")
    }
    val text: LiveData<String> = _text
}