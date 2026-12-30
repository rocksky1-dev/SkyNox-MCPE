package com.rocksky.skynox.launcher

import android.opengl.GLES30
import android.opengl.GLSurfaceView
import android.util.Log
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10

/**
 * Real OpenGL ES 3 scene renderer for the SkyNox Preview Host.
 *
 * The preview host cannot run Minecraft itself (Android isolates every package in its own
 * process and libminecraftpe.so is PairIP protected), so it renders this animated brand scene
 * into its own EGL surface instead. The SkyNox native stack is fully live underneath: the hooked
 * eglSwapBuffers ticks the module manager, runs the GLES3 post-processing chain over THIS frame
 * (motion blur, bloom, colour grading, sharpen, vignette, chromatic aberration all genuinely
 * apply to it) and draws the HUD, the floating chip and the whole ClickGUI on top.
 *
 * This is a real renderer, not a mock: every draw call, shader and uniform below executes on the
 * GPU each frame.
 */
class PreviewScene : GLSurfaceView.Renderer {

    private var program = 0
    private var uTime = 0
    private var uRes = 0
    private var startNs = 0L
    private var frames = 0L

    val frameCount: Long get() = frames

    private val vertexSource = """
        #version 300 es
        void main() {
            // Fullscreen triangle generated from gl_VertexID (no vertex buffer needed).
            vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
            gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
        }
    """.trimIndent()

    private val fragmentSource = """
        #version 300 es
        precision highp float;
        out vec4 FragColor;
        uniform float uTime;
        uniform vec2 uRes;

        void main() {
            vec2 uv = gl_FragCoord.xy / uRes;
            vec2 p = uv - 0.5;
            float t = uTime * 0.06;

            // Obsidian base with a slow radial breathing tone.
            vec3 base = mix(vec3(0.043, 0.039, 0.063), vec3(0.110, 0.075, 0.145),
                            smoothstep(0.0, 1.1, length(p) * (1.5 + 0.2 * sin(t * 3.0))));

            // Drifting diagonal grid, like far-off chunk borders.
            vec2 g = fract(uv * 26.0 + vec2(t * 5.0, t * 4.0));
            float edge = min(min(g.x, g.y), 1.0 - max(g.x, g.y));
            float grid = 1.0 - smoothstep(0.0, 0.05, edge);
            base += grid * (0.045 + 0.03 * sin(uTime * 0.7));

            // SkyNox brand glows orbiting the frame.
            vec2 c1 = vec2(0.16 + 0.05 * sin(t * 2.0), 0.12 + 0.03 * cos(t));
            vec2 c2 = vec2(0.86 - 0.05 * cos(t * 1.5), 0.90 + 0.04 * sin(t * 1.2));
            float glow1 = exp(-7.0 * length(uv - c1));
            float glow2 = exp(-6.0 * length(uv - c2));
            base += vec3(1.0, 0.376, 0.424) * glow1 * 0.34;
            base += vec3(0.698, 0.322, 1.0) * glow2 * 0.38;

            // A few drifting "particles" so motion blur has something real to smear.
            for (int i = 0; i < 5; ++i) {
                float fi = float(i);
                vec2 pos = vec2(fract(0.13 * fi + uTime * (0.020 + 0.006 * fi)),
                                fract(0.21 * fi + uTime * (0.013 + 0.004 * fi)));
                float d = length(uv - pos);
                base += vec3(0.949, 0.282, 0.596) * exp(-90.0 * d * d) * 0.55;
            }

            FragColor = vec4(base, 1.0);
        }
    """.trimIndent()

    override fun onSurfaceCreated(unused: GL10?, config: EGLConfig?) {
        val vs = compile(GLES30.GL_VERTEX_SHADER, vertexSource, "preview.vert")
        val fs = compile(GLES30.GL_FRAGMENT_SHADER, fragmentSource, "preview.frag")
        program = GLES30.glCreateProgram().also {
            GLES30.glAttachShader(it, vs)
            GLES30.glAttachShader(it, fs)
            GLES30.glLinkProgram(it)
        }
        val status = IntArray(1)
        GLES30.glGetProgramiv(program, GLES30.GL_LINK_STATUS, status, 0)
        if (status[0] == 0) {
            Log.e(TAG, "Preview scene link failed: ${GLES30.glGetProgramInfoLog(program)}")
            program = 0
            return
        }
        GLES30.glDeleteShader(vs)
        GLES30.glDeleteShader(fs)
        uTime = GLES30.glGetUniformLocation(program, "uTime")
        uRes = GLES30.glGetUniformLocation(program, "uRes")
        GLES30.glDisable(GLES30.GL_DEPTH_TEST)
        GLES30.glDisable(GLES30.GL_CULL_FACE)
        startNs = System.nanoTime()
        Log.i(TAG, "Preview scene ready (GLES ${GLES30.glGetString(GLES30.GL_VERSION)})")
    }

    override fun onSurfaceChanged(unused: GL10?, width: Int, height: Int) {
        GLES30.glViewport(0, 0, width, height)
    }

    override fun onDrawFrame(unused: GL10?) {
        if (program == 0) {
            GLES30.glClearColor(0.043f, 0.039f, 0.063f, 1f)
            GLES30.glClear(GLES30.GL_COLOR_BUFFER_BIT)
            return
        }
        val t = (System.nanoTime() - startNs) / 1_000_000_000.0
        GLES30.glClearColor(0.043f, 0.039f, 0.063f, 1f)
        GLES30.glClear(GLES30.GL_COLOR_BUFFER_BIT)
        GLES30.glUseProgram(program)
        GLES30.glUniform1f(uTime, t.toFloat())
        GLES30.glUniform2f(uRes, surfaceWidth, surfaceHeight)
        GLES30.glDrawArrays(GLES30.GL_TRIANGLES, 0, 3)
        frames++
    }

    fun surfaceSize(width: Int, height: Int) {
        surfaceWidth = width.toFloat()
        surfaceHeight = height.toFloat()
    }

    private var surfaceWidth = 1f
    private var surfaceHeight = 1f

    private fun compile(type: Int, source: String, label: String): Int {
        val shader = GLES30.glCreateShader(type)
        GLES30.glShaderSource(shader, source)
        GLES30.glCompileShader(shader)
        val ok = IntArray(1)
        GLES30.glGetShaderiv(shader, GLES30.GL_COMPILE_STATUS, ok, 0)
        if (ok[0] == 0) {
            Log.e(TAG, "$label compile failed: ${GLES30.glGetShaderInfoLog(shader)}")
        }
        return shader
    }

    companion object {
        private const val TAG = "SkyNoxPreview"
    }
}
