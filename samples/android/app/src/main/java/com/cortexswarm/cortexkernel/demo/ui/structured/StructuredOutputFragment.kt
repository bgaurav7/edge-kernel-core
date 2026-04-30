package com.cortexswarm.cortexkernel.demo.ui.structured

import android.os.Bundle
import android.view.LayoutInflater
import android.view.View
import android.view.ViewGroup
import android.widget.ArrayAdapter
import android.widget.Button
import android.widget.EditText
import android.widget.ScrollView
import android.widget.Spinner
import android.widget.TextView
import androidx.fragment.app.Fragment
import androidx.lifecycle.ViewModelProvider
import com.cortexswarm.cortexkernel.demo.databinding.FragmentStructuredOutputBinding

class StructuredOutputFragment : Fragment() {

    private var _binding: FragmentStructuredOutputBinding? = null
    private val binding get() = _binding!!

    override fun onCreateView(
        inflater: LayoutInflater,
        container: ViewGroup?,
        savedInstanceState: Bundle?,
    ): View {
        val vm = ViewModelProvider(
            this,
            ViewModelProvider.AndroidViewModelFactory.getInstance(requireActivity().application),
        )[StructuredOutputViewModel::class.java]

        _binding = FragmentStructuredOutputBinding.inflate(inflater, container, false)
        val root: View = binding.root

        val spinner: Spinner = binding.spinnerSchemaPreset
        val schemaView: TextView = binding.textSchemaDisplay
        val promptInput: EditText = binding.inputStructuredPrompt
        val runButton: Button = binding.buttonStructuredRun
        val runTestsButton: Button = binding.buttonRunTests
        val outputView: TextView = binding.textStructuredOutput
        val statusView: TextView = binding.textStructuredStatus
        val scroll: ScrollView = binding.scrollStructuredOutput

        // Populate spinner
        val presetNames = SCHEMA_PRESETS.map { it.name }
        val adapter = ArrayAdapter(requireContext(), android.R.layout.simple_spinner_item, presetNames)
        adapter.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item)
        spinner.adapter = adapter

        fun currentPreset() = SCHEMA_PRESETS[spinner.selectedItemPosition]

        // Update schema display and default prompt on selection
        spinner.onItemSelectedListener = object : android.widget.AdapterView.OnItemSelectedListener {
            override fun onItemSelected(parent: android.widget.AdapterView<*>?, view: View?, pos: Int, id: Long) {
                val preset = SCHEMA_PRESETS[pos]
                schemaView.text = preset.schema
                promptInput.setText(preset.examplePrompt)
            }
            override fun onNothingSelected(parent: android.widget.AdapterView<*>?) {}
        }
        // Set initial state
        schemaView.text = currentPreset().schema
        promptInput.setText(currentPreset().examplePrompt)

        vm.output.observe(viewLifecycleOwner) { text ->
            outputView.text = text
            scroll.post { scroll.fullScroll(View.FOCUS_DOWN) }
        }
        vm.testOutput.observe(viewLifecycleOwner) { text ->
            outputView.text = text
            scroll.post { scroll.fullScroll(View.FOCUS_DOWN) }
        }
        vm.status.observe(viewLifecycleOwner) { statusView.text = it }
        vm.isBusy.observe(viewLifecycleOwner) { busy ->
            runButton.isEnabled = busy != true && vm.isTestRunning.value != true
            runTestsButton.isEnabled = busy != true && vm.isTestRunning.value != true
            promptInput.isEnabled = busy != true
            spinner.isEnabled = busy != true
        }
        vm.isTestRunning.observe(viewLifecycleOwner) { running ->
            runTestsButton.isEnabled = running != true && vm.isBusy.value != true
            runButton.isEnabled = running != true && vm.isBusy.value != true
        }

        vm.refreshModelStatus()

        runButton.setOnClickListener {
            vm.run(promptInput.text?.toString().orEmpty(), currentPreset())
        }
        runTestsButton.setOnClickListener {
            vm.runTests()
        }

        return root
    }

    override fun onDestroyView() {
        super.onDestroyView()
        _binding = null
    }
}
