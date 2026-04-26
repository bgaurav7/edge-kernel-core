package com.cortexswarm.cortexkernel.demo.ui.home

import android.os.Bundle
import android.view.LayoutInflater
import android.view.View
import android.view.ViewGroup
import android.view.inputmethod.EditorInfo
import android.widget.Button
import android.widget.EditText
import android.widget.ScrollView
import android.widget.TextView
import androidx.fragment.app.Fragment
import androidx.lifecycle.ViewModelProvider
import com.cortexswarm.cortexkernel.demo.databinding.FragmentHomeBinding

class HomeFragment : Fragment() {

    private var _binding: FragmentHomeBinding? = null
    private val binding get() = _binding!!

    override fun onCreateView(
        inflater: LayoutInflater,
        container: ViewGroup?,
        savedInstanceState: Bundle?,
    ): View {
        val homeViewModel =
            ViewModelProvider(
                this,
                ViewModelProvider.AndroidViewModelFactory.getInstance(requireActivity().application),
            )[HomeViewModel::class.java]

        _binding = FragmentHomeBinding.inflate(inflater, container, false)
        val root: View = binding.root

        val transcriptView: TextView = binding.textTranscript
        val statusView: TextView = binding.textStatus
        val input: EditText = binding.inputMessage
        val send: Button = binding.buttonSend
        val scroll: ScrollView = binding.scrollTranscript

        homeViewModel.transcript.observe(viewLifecycleOwner) { text ->
            transcriptView.text = text
            scroll.post { scroll.fullScroll(View.FOCUS_DOWN) }
        }
        homeViewModel.status.observe(viewLifecycleOwner) { statusView.text = it }
        homeViewModel.isBusy.observe(viewLifecycleOwner) { busy ->
            send.isEnabled = busy != true
            input.isEnabled = busy != true
        }

        homeViewModel.refreshModelStatus()

        fun submit() {
            val t = input.text?.toString().orEmpty()
            if (t.isNotBlank()) {
                homeViewModel.sendUserMessage(t)
                input.text = null
            }
        }

        send.setOnClickListener { submit() }
        input.setOnEditorActionListener { _, actionId, _ ->
            if (actionId == EditorInfo.IME_ACTION_SEND) {
                submit()
                true
            } else {
                false
            }
        }

        return root
    }

    override fun onDestroyView() {
        super.onDestroyView()
        _binding = null
    }
}
