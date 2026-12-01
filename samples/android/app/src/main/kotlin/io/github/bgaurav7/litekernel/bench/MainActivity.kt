package io.github.bgaurav7.litekernel.bench

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.consumeWindowInsets
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material.icons.automirrored.filled.List
import androidx.compose.material.icons.filled.Code
import androidx.compose.material.icons.filled.Message
import androidx.compose.material.icons.filled.Mic
import androidx.compose.material.icons.filled.RemoveRedEye
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import io.github.bgaurav7.litekernel.bench.ui.LiteKernelTheme
import androidx.compose.material3.NavigationBar
import androidx.compose.material3.NavigationBarItem
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.navigation.compose.NavHost
import androidx.navigation.compose.composable
import androidx.navigation.compose.rememberNavController
import io.github.bgaurav7.litekernel.bench.harness.AppContextHolder
import io.github.bgaurav7.litekernel.bench.harness.FlowRegistry
import io.github.bgaurav7.litekernel.bench.harness.ResolvedConfig
import io.github.bgaurav7.litekernel.bench.ui.FlowStatusScreen
import io.github.bgaurav7.litekernel.bench.ui.MainScreen
import io.github.bgaurav7.litekernel.bench.ui.ReportScreen
import io.github.bgaurav7.litekernel.bench.ui.StructuredOutputScreen
import io.github.bgaurav7.litekernel.bench.ui.TestRegistry
import io.github.bgaurav7.litekernel.bench.ui.ChatScreen
import io.github.bgaurav7.litekernel.bench.ui.audio.AudioScreen
import io.github.bgaurav7.litekernel.bench.ui.vision.VisionScreen

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        AppContextHolder.init(application)
        FlowRegistry.registerAll()
        setContent {
            LiteKernelTheme {
                RootScreen()
            }
        }
    }
}

@Composable
private fun RootScreen() {
    var selectedTab by remember { mutableIntStateOf(0) }

    Scaffold(
        bottomBar = {
            NavigationBar {
                NavigationBarItem(
                    selected = selectedTab == 0,
                    onClick = { selectedTab = 0 },
                    icon = { Icon(Icons.AutoMirrored.Filled.List, contentDescription = null) },
                    label = { Text("Tests") }
                )
                NavigationBarItem(
                    selected = selectedTab == 1,
                    onClick = { selectedTab = 1 },
                    icon = { Icon(Icons.Default.Message, contentDescription = null) },
                    label = { Text("Chat") }
                )
                NavigationBarItem(
                    selected = selectedTab == 2,
                    onClick = { selectedTab = 2 },
                    icon = { Icon(Icons.Default.Code, contentDescription = null) },
                    label = { Text("Structured") }
                )
                NavigationBarItem(
                    selected = selectedTab == 3,
                    onClick = { selectedTab = 3 },
                    icon = { Icon(Icons.Default.RemoveRedEye, contentDescription = null) },
                    label = { Text("Vision") }
                )
                NavigationBarItem(
                    selected = selectedTab == 4,
                    onClick = { selectedTab = 4 },
                    icon = { Icon(Icons.Default.Mic, contentDescription = null) },
                    label = { Text("Audio") }
                )
            }
        }
    ) { paddingValues ->
        // padding() shifts content; consumeWindowInsets() marks those insets as consumed so inner
        // Scaffolds don't double-apply them (e.g. status bar in TopAppBar).
        val tabModifier = Modifier
            .padding(paddingValues)
            .consumeWindowInsets(paddingValues)
        when (selectedTab) {
            0 -> TestsTab(paddingValues)
            1 -> ChatScreen(modifier = tabModifier)
            2 -> StructuredOutputScreen(modifier = tabModifier)
            3 -> VisionScreen(modifier = tabModifier)
            4 -> AudioScreen(modifier = tabModifier)
        }
    }
}

@Composable
private fun TestsTab(paddingValues: PaddingValues) {
    val navController = rememberNavController()
    var lastConfig by remember { mutableStateOf(ResolvedConfig("default")) }
    var lastFlowFiles by remember { mutableStateOf<List<String>>(emptyList()) }

    NavHost(
        navController = navController,
        startDestination = "main",
        modifier = Modifier
            .padding(paddingValues)
            .consumeWindowInsets(paddingValues)
    ) {
        composable("main") {
            MainScreen(
                onNavigateToTest = { testId, config ->
                    lastConfig = config
                    navController.navigate("manual/$testId")
                },
                onNavigateToStatus = { flowFiles, config ->
                    lastFlowFiles = flowFiles
                    lastConfig = config
                    navController.navigate("status")
                }
            )
        }
        composable("manual/{testId}") { back ->
            val testId = back.arguments?.getString("testId") ?: return@composable
            val test = runCatching { TestRegistry.find(testId) }.getOrNull()
            @OptIn(ExperimentalMaterial3Api::class)
            Scaffold(
                topBar = {
                    TopAppBar(
                        title = { Text(test?.name ?: testId) },
                        navigationIcon = {
                            IconButton(onClick = { navController.navigateUp() }) {
                                Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back")
                            }
                        }
                    )
                }
            ) { innerPadding ->
                Box(modifier = Modifier.fillMaxSize().padding(innerPadding)) {
                    test?.ManualScreen(config = lastConfig)
                }
            }
        }
        composable("status") {
            FlowStatusScreen(
                flowFiles = lastFlowFiles,
                config = lastConfig,
                onBack = { navController.navigateUp() },
                onNavigateToReport = { navController.navigate("report") }
            )
        }
        composable("report") {
            ReportScreen(onBack = { navController.navigateUp() })
        }
    }
}
