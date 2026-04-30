package com.cortexswarm.cortexkernel.demo

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.navigation.compose.NavHost
import androidx.navigation.compose.composable
import androidx.navigation.compose.rememberNavController
import com.cortexswarm.cortexkernel.demo.harness.FlowRegistry
import com.cortexswarm.cortexkernel.demo.harness.FlowReport
import com.cortexswarm.cortexkernel.demo.harness.ResolvedConfig
import com.cortexswarm.cortexkernel.demo.ui.FlowStatusScreen
import com.cortexswarm.cortexkernel.demo.ui.MainScreen
import com.cortexswarm.cortexkernel.demo.ui.ReportScreen
import com.cortexswarm.cortexkernel.demo.ui.TestRegistry

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        FlowRegistry.registerAll()
        setContent {
            MaterialTheme {
                Surface {
                    val navController = rememberNavController()
                    // Shared state passed via savedStateHandle pattern — simplified with mutable refs
                    var lastReport: FlowReport? = null
                    var lastConfig = ResolvedConfig("default")

                    NavHost(navController, startDestination = "main") {
                        composable("main") {
                            MainScreen(
                                onNavigateToTest = { testId, config ->
                                    lastConfig = config
                                    navController.navigate("manual/$testId")
                                },
                                onNavigateToStatus = { flows, config ->
                                    lastConfig = config
                                    navController.navigate("status")
                                }
                            )
                        }
                        composable("manual/{testId}") { back ->
                            val testId = back.arguments?.getString("testId") ?: return@composable
                            val test = runCatching { TestRegistry.find(testId) }.getOrNull()
                            test?.ManualScreen(config = lastConfig)
                        }
                        composable("status") {
                            FlowStatusScreen(
                                flows = emptyList(),
                                config = lastConfig,
                                onNavigateToReport = { report ->
                                    lastReport = report
                                    navController.navigate("report")
                                }
                            )
                        }
                        composable("report") {
                            ReportScreen(
                                report = lastReport ?: FlowReport("", "auto", emptyList(), 0.0, 0.0),
                                config = lastConfig
                            )
                        }
                    }
                }
            }
        }
    }
}
