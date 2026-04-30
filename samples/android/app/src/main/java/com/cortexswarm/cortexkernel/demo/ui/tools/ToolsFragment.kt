package com.cortexswarm.cortexkernel.demo.ui.tools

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
import com.cortexswarm.cortexkernel.demo.databinding.FragmentToolsBinding

class ToolsFragment : Fragment() {

    private var _binding: FragmentToolsBinding? = null
    private val binding get() = _binding!!

    override fun onCreateView(
        inflater: LayoutInflater,
        container: ViewGroup?,
        savedInstanceState: Bundle?,
    ): View {
        val vm = ViewModelProvider(
            this,
            ViewModelProvider.AndroidViewModelFactory.getInstance(requireActivity().application),
        )[ToolsViewModel::class.java]

        _binding = FragmentToolsBinding.inflate(inflater, container, false)
        val root: View = binding.root

        val transcriptView: TextView = binding.textToolsTranscript
        val statusView: TextView = binding.textToolsStatus
        val input: EditText = binding.inputToolsMessage
        val send: Button = binding.buttonToolsSend
        val scroll: ScrollView = binding.scrollToolsTranscript

        vm.transcript.observe(viewLifecycleOwner) { text ->
            transcriptView.text = text
            scroll.post { scroll.fullScroll(View.FOCUS_DOWN) }
        }
        vm.status.observe(viewLifecycleOwner) { statusView.text = it }
        vm.isBusy.observe(viewLifecycleOwner) { busy ->
            send.isEnabled = busy != true
            input.isEnabled = busy != true
        }

        vm.refreshModelStatus()

        fun submit() {
            val t = input.text?.toString().orEmpty()
            if (t.isNotBlank()) {
                vm.sendUserMessage(t)
                input.text = null
            }
        }

        send.setOnClickListener { submit() }
        input.setOnEditorActionListener { _, actionId, _ ->
            if (actionId == EditorInfo.IME_ACTION_SEND) { submit(); true } else false
        }

        return root
    }

    override fun onDestroyView() {
        super.onDestroyView()
        _binding = null
    }
}
