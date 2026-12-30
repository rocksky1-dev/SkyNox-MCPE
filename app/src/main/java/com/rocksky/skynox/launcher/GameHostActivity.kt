package com.rocksky.skynox.launcher

import android.annotation.SuppressLint
import android.content.Context
import android.opengl.GLSurfaceView
import android.os.Bundle
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.WindowManager
import androidx.activity.ComponentActivity
import androidx.activity.compose.BackHandler
import androidx.activity.compose.setContent
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material3.Text
import androidx.compose.material.icons.filled.Bolt
import androidx.compose.material.icons.filled.Info
import androidx.compose.material.icons.filled.PlayArrow
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material.icons.filled.WarningAmber
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.core.view.WindowCompat
import com.rocksky.skynox.bridge.CoreController
import com.rocksky.skynox.bridge.InProcessHost
import com.rocksky.skynox.bridge.SkyNoxBridge
import com.rocksky.skynox.ui.AppState
import com.rocksky.skynox.ui.components.GlassCard
import com.rocksky.skynox.ui.components.GhostButton
import com.rocksky.skynox.ui.components.GradientButton
import com.rocksky.skynox.ui.components.InfoRow
import com.rocksky.skynox.ui.components.SkyNoxBackdrop
import com.rocksky.skynox.ui.components.SectionTitle
import com.rocksky.skynox.ui.components.Tag
import com.rocksky.skynox.ui.theme.SkyNoxColors
import com.rocksky.skynox.ui.theme.SkyNoxTheme
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10

/**
 * Layer 2 of the SkyNox architecture: the in-process game host.
 *
 * Flow on entry:
 *  1. The native core is initialised (module registry, profiles, config).
 *  2. [InProcessHost.attempt] performs the real in-process hosting attempt: it resolves
 *     Minecraft's base + split APKs, builds a merged DexClassLoader across them and tries to
 *     load com.mojang.minecraftpe.MainActivity from it.
 *  3. On any unrooted device that attempt stops at Android's process isolation - activities can
 *     only run inside the process of the app that owns them. The status screen says exactly that
 *     and offers:
 *       * "Open Preview Host" - a real GLES3 surface owned by SkyNox where the complete native
 *         stack (hooked eglSwapBuffers, module ticks, post-FX chain, ImGui ClickGUI, HUD editor,
 *         floating chip) runs live over the animated brand scene.
 *       * "Launch Minecraft" - starts the installed Minecraft normally. No hooks are installed
 *         in this process for that launch: Android runs Minecraft in its own process, so hooks
 *         here could not reach it and would only risk corrupting this app's own UI.
 *
 * Nothing here pretends injection succeeded when it did not; every state line reflects what the
 * code actually did.
 */
class GameHostActivity : ComponentActivity() {

    private var previewActive by mutableStateOf(false)
    private var previewView: GLSurfaceView? = null
    private var attemptResult by mutableStateOf("Checking in-process hosting options...")
    private var attemptDone by mutableStateOf(false)

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        CoreController.bind(this)
        SkyNoxBridge.attachActivity(this)
        WindowCompat.setDecorFitsSystemWindows(window, true)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)

        if (SafeModeGuard.isSafeMode()) {
            attemptResult = "Safe mode is active from the launcher: hooks and post-FX stay off."
            attemptDone = true
        }

        try {
            setContent {
                SkyNoxTheme {
                    if (previewActive) {
                        PreviewHostSurface()
                    } else {
                        HostStatusScreen()
                    }
                }
            }
        } catch (t: Throwable) {
            CrashReporter.saveNow(this, t)
            showErrorScreen(t)
        }

        // PLAY means play: boot straight into the game session (floating mod button + ClickGUI).
        // The status screen stays one back-press away when something needs attention.
        if (!SafeModeGuard.isSafeMode() && CoreController.ensureInitialized(this)) {
            startPreviewHost(this)
        }
    }

    private fun showErrorScreen(t: Throwable) {
        val sw = java.io.StringWriter()
        t.printStackTrace(java.io.PrintWriter(sw))
        val report = "SkyNox Game Host startup error\n${sw}"
        setContent {
            Column(
                Modifier
                    .fillMaxSize()
                    .verticalScroll(rememberScrollState())
                    .padding(16.dp)
            ) {
                Text("SkyNox Game Host could not start", color = androidx.compose.ui.graphics.Color(0xFFFF606C), fontSize = 20.sp, fontWeight = androidx.compose.ui.text.font.FontWeight.Bold)
                Text("Full crash report (also saved to Download/SkyNox-crash.txt):", color = androidx.compose.ui.graphics.Color(0xFFA9A2BE), fontSize = 12.sp)
                Spacer(Modifier.height(8.dp))
                Text(report, color = androidx.compose.ui.graphics.Color(0xFFF8F7FC), fontSize = 11.sp, lineHeight = 15.sp)
            }
        }
    }

    // ---- status screen -------------------------------------------------------------------------

    @Composable
    private fun HostStatusScreen() {
        val scope = rememberCoroutineScope()
        val context = LocalContext.current

        // Run the real in-process hosting attempt once (package queries + merged class loader).
        LaunchedEffect(Unit) {
            if (!attemptDone) {
                attemptResult = withContext(Dispatchers.Default) {
                    try {
                        CoreController.ensureInitialized(context)
                        val hosted = SkyNoxBridge.nativeLaunchInProcess()
                        if (hosted) "Minecraft entry point is running in this process."
                        else InProcessHost.lastDetail
                    } catch (t: Throwable) {
                        "In-process host attempt failed: ${t.message ?: t.javaClass.simpleName}"
                    }
                }
                attemptDone = true
            }
            AppState.refresh()
        }

        Box(Modifier.fillMaxSize()) {
            SkyNoxBackdrop(Modifier.fillMaxSize())
            Column(
                Modifier
                    .fillMaxSize()
                    .verticalScroll(rememberScrollState())
                    .padding(24.dp),
                verticalArrangement = Arrangement.spacedBy(14.dp)
            ) {
                SectionTitle("Game Host", "Layer 2 of the SkyNox engine - in-process hosting status")

                GlassCard(Modifier.fillMaxWidth()) {
                    Column {
                        InfoRow(
                            icon = if (attemptDone) Icons.Filled.Info else Icons.Filled.Refresh,
                            title = if (attemptDone) "Hosting check finished" else "Checking hosting options",
                            detail = attemptResult
                        )
                        if (SafeModeGuard.isSafeMode()) {
                            Spacer(Modifier.height(6.dp))
                            InfoRow(
                                icon = Icons.Filled.WarningAmber,
                                title = "Safe mode",
                                detail = "The last session ended early. Hooks and post-processing stay off until " +
                                    "you disable safe mode in Settings.",
                                tint = SkyNoxColors.Warn
                            )
                        }
                    }
                }

                GlassCard(Modifier.fillMaxWidth()) {
                    Column {
                        InfoRow(
                            icon = Icons.Filled.Bolt,
                            title = "Preview Host",
                            detail = "Runs the full SkyNox stack live in a SkyNox-owned GLES3 surface: module ticks, " +
                                "the post-FX shader chain, the HUD, the floating chip and the whole ClickGUI. " +
                                "The animated brand scene stands in for the game frame.",
                            tint = SkyNoxColors.Magenta
                        )
                        GradientButton(
                            text = if (SafeModeGuard.isSafeMode()) "Preview Host (safe mode blocks hooks)" else "Open Preview Host",
                            icon = Icons.Filled.PlayArrow,
                            enabled = !SafeModeGuard.isSafeMode() && SkyNoxBridge.isLibraryLoaded,
                            modifier = Modifier.fillMaxWidth(),
                            onClick = { startPreviewHost(this@GameHostActivity) }
                        )
                    }
                }

                GlassCard(Modifier.fillMaxWidth()) {
                    Column {
                        InfoRow(
                            icon = Icons.Filled.PlayArrow,
                            title = "Launch Minecraft",
                            detail = "Starts the installed Minecraft Bedrock normally. SkyNox installs no hooks in " +
                                "this process for that launch: Android runs Minecraft in its own process, so hooks " +
                                "here could not reach it.",
                            tint = SkyNoxColors.Good
                        )
                        GhostButton(
                            text = "Launch Minecraft",
                            icon = Icons.Filled.PlayArrow,
                            modifier = Modifier.fillMaxWidth(),
                            onClick = {
                                scope.launch {
                                    SafeModeGuard.beginLaunch(context, "external-minecraft")
                                    val ok = SkyNoxBridge.launchMinecraftIntent(context)
                                    if (ok) SafeModeGuard.markStable(context)
                                    else SkyNoxBridge.toastOnMain(context, "Minecraft Bedrock is not installed")
                                }
                            }
                        )
                    }
                }

                Row(verticalAlignment = Alignment.CenterVertically) {
                    Tag("No root", SkyNoxColors.Good)
                    Spacer(Modifier.size(8.dp))
                    Tag("No overlay permission", SkyNoxColors.Good)
                    Spacer(Modifier.size(8.dp))
                    Tag("Experimental host", SkyNoxColors.Warn)
                }
                Spacer(Modifier.height(12.dp))
            }
        }
    }

    // ---- preview host --------------------------------------------------------------------------

    @Composable
    private fun PreviewHostSurface() {
        val context = LocalContext.current

        // The system back gesture / key exits the preview host.
        BackHandler(enabled = true) {
            stopPreviewHost()
        }

        // While the preview host runs, watch for 100 stable frames -> clear the crash guard.
        LaunchedEffect(Unit) {
            while (previewActive) {
                delay(1500)
                AppState.refresh()
                if (AppState.stats.frames >= 100) {
                    SafeModeGuard.markStable(context)
                }
            }
        }

        Box(Modifier.fillMaxSize()) {
            AndroidView(
                modifier = Modifier.fillMaxSize(),
                factory = { ctx ->
                    createPreviewView(ctx).also { previewView = it }
                }
            )
            DisposableEffect(Unit) {
                onDispose { stopPreviewHost() }
            }
        }
    }

    @SuppressLint("ClickableViewAccessibility")
    private fun createPreviewView(context: Context): GLSurfaceView {
        val scene = PreviewScene()
        val view = GLSurfaceView(context)
        view.setEGLContextClientVersion(3)
        view.setRenderer(object : GLSurfaceView.Renderer {
            override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) {
                // Register THIS thread as the frame host BEFORE the hooks go in, so no other
                // thread's swap (HWUI behind this surface) is ever processed by SkyNox.
                SkyNoxBridge.hostSetForeground(true)
                if (CoreController.ensureInitialized(context)) {
                    CoreController.installHooks()
                }
                scene.onSurfaceCreated(gl, config)
            }

            override fun onSurfaceChanged(gl: GL10?, width: Int, height: Int) {
                scene.surfaceSize(width, height)
                scene.onSurfaceChanged(gl, width, height)
                SkyNoxBridge.onSurfaceResized(width, height)
            }

            override fun onDrawFrame(gl: GL10?) {
                scene.onDrawFrame(gl)
            }
        })
        view.renderMode = GLSurfaceView.RENDERMODE_CONTINUOUSLY
        view.preserveEGLContextOnPause = false
        view.setOnTouchListener { _, event ->
            handlePreviewTouch(event)
            true
        }
        return view
    }

    private fun handlePreviewTouch(event: MotionEvent) {
        // View-local pixel coordinates match the EGL surface pixel-for-pixel, which is what the
        // native side (ImGui display size, chip hit test, quick buttons) works in.
        val action = event.actionMasked
        val phase = when (action) {
            MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN -> 0
            MotionEvent.ACTION_MOVE -> 1
            MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP -> 2
            MotionEvent.ACTION_CANCEL -> 3
            else -> return
        }
        val index = if (action == MotionEvent.ACTION_MOVE) 0 else event.actionIndex
        if (index >= event.pointerCount) return
        SkyNoxBridge.hostPointer(event.getX(index), event.getY(index), phase)
    }

    private fun startPreviewHost(context: Context) {
        if (SafeModeGuard.isSafeMode()) return
        if (!CoreController.ensureInitialized(context)) {
            SkyNoxBridge.toastOnMain(context, "Native core unavailable: ${CoreController.lastInitError}")
            return
        }
        SafeModeGuard.beginLaunch(context, "preview-host")
        previewActive = true
    }

    private fun stopPreviewHost() {
        val view = previewView
        previewView = null
        if (view != null) {
            // Release hooks on the GL thread while its context is still current, then stop it.
            view.queueEvent {
                try {
                    SkyNoxBridge.hostSetForeground(false)
                    SkyNoxBridge.releaseHooks()
                } catch (_: Throwable) {
                }
            }
            view.onPause()
        }
        if (previewActive) {
            previewActive = false
            SafeModeGuard.markStable(this)
            AppState.refresh()
        }
    }

    // ---- keyboard routing ----------------------------------------------------------------------

    override fun dispatchKeyEvent(event: KeyEvent): Boolean {
        if (previewActive) {
            val action = event.action
            val keyCode = event.keyCode
            val systemKeys = keyCode == KeyEvent.KEYCODE_BACK ||
                keyCode == KeyEvent.KEYCODE_VOLUME_UP ||
                keyCode == KeyEvent.KEYCODE_VOLUME_DOWN ||
                keyCode == KeyEvent.KEYCODE_VOLUME_MUTE ||
                keyCode == KeyEvent.KEYCODE_POWER
            if (action == KeyEvent.ACTION_DOWN || action == KeyEvent.ACTION_UP) {
                if (!systemKeys) {
                    val shift = event.isShiftPressed || (event.metaState and KeyEvent.META_SHIFT_ON) != 0
                    SkyNoxBridge.hostKey(keyCode, shift, action == KeyEvent.ACTION_DOWN)
                    return true
                }
            }
        }
        return super.dispatchKeyEvent(event)
    }

    override fun onPause() {
        if (previewActive) stopPreviewHost()
        super.onPause()
    }

    override fun onDestroy() {
        SkyNoxBridge.detachActivity(this)
        super.onDestroy()
    }
}
