package com.cortexswarm.cortexkernel.demo.ui.home

// Three dependencies (Greeter / CortexKernel / Connectors.LiteRT) match iOS SwiftPM products and imports.

import androidx.lifecycle.LiveData
import androidx.lifecycle.MutableLiveData
import androidx.lifecycle.ViewModel
import com.cortexswarm.cortexkernel.connectors.litert.LiteRTConnector
import com.cortexswarm.cortexkernel.greeter.Greeter
import com.cortexswarm.cortexkernel.greeter.LanguageCode
import com.cortexswarm.cortexkernel.kernel.Kernel

class HomeViewModel : ViewModel() {

    private val _text = MutableLiveData<String>().apply {
        val greeter = Greeter("Demo")
        val greeterBlock =
            listOf(
                    LanguageCode.EN,
                    LanguageCode.DE,
                    LanguageCode.ES,
                    LanguageCode.FR,
                )
                .joinToString("\n\n") { lang -> greeter.greet(lang) }
        val kernel = Kernel()
        val litert = LiteRTConnector()
        value =
            listOf(greeterBlock, kernel.helloWorld(), litert.helloWorld())
                .joinToString("\n\n")
    }
    val text: LiveData<String> = _text
}