package com.cortexswarm.cortexengine.ui.home

import androidx.lifecycle.LiveData
import androidx.lifecycle.MutableLiveData
import androidx.lifecycle.ViewModel
import com.cortexswarm.cortexkernel.greeter.Greeter
import com.cortexswarm.cortexkernel.greeter.LanguageCode

class HomeViewModel : ViewModel() {

    private val _text = MutableLiveData<String>().apply {
        val greeter = Greeter("Android")
        value = greeter.greet(LanguageCode.EN)
    }
    val text: LiveData<String> = _text
}
