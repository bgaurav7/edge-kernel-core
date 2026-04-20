package com.cortexswarm.cortexkernel.demo.ui.home

import androidx.lifecycle.LiveData
import androidx.lifecycle.MutableLiveData
import androidx.lifecycle.ViewModel
import com.cortexswarm.cortexkernel.greeter.Greeter
import com.cortexswarm.cortexkernel.greeter.LanguageCode

class HomeViewModel : ViewModel() {

    private val _text = MutableLiveData<String>().apply {
        val greeter = Greeter("Demo")
        value =
            listOf(
                    LanguageCode.EN,
                    LanguageCode.DE,
                    LanguageCode.ES,
                    LanguageCode.FR,
                )
                .joinToString("\n\n") { lang -> greeter.greet(lang) }
    }
    val text: LiveData<String> = _text
}