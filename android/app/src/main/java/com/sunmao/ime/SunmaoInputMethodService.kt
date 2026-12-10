package com.sunmao.ime

import android.graphics.Color
import android.graphics.Typeface
import android.inputmethodservice.InputMethodService
import android.os.Handler
import android.os.Looper
import android.text.SpannableStringBuilder
import android.text.Spanned
import android.text.style.BackgroundColorSpan
import android.text.style.ForegroundColorSpan
import android.util.TypedValue
import android.view.Gravity
import android.view.View
import android.view.inputmethod.EditorInfo
import android.widget.Button
import android.widget.HorizontalScrollView
import android.widget.LinearLayout
import android.widget.TextView
import org.json.JSONObject
import java.io.File
import java.util.concurrent.Executors

class SunmaoInputMethodService : InputMethodService() {
    private val ioExec = Executors.newSingleThreadExecutor()
    private val mainHandler = Handler(Looper.getMainLooper())

    private lateinit var rootView: LinearLayout
    private lateinit var preeditView: TextView
    private lateinit var candidateBar: LinearLayout
    private lateinit var modeBtn: Button
    private var isShift = false
    private var initialized = false

    override fun onCreate() {
        super.onCreate()
        val prefs = getSharedPreferences("sunmao_prefs", MODE_PRIVATE)
        val scheme = prefs.getInt("scheme", 0)
        ioExec.execute {
            val modelDir = ModelManager.ensureModelsExtracted(this).absolutePath
            SunmaoNative.init(modelDir, scheme, 4)
            initialized = true
            mainHandler.post { refreshFromSnapshot(SunmaoNative.snapshot()) }
        }
    }

    override fun onCreateInputView(): View {
        val dp = { v: Int ->
            TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP, v.toFloat(), resources.displayMetrics
            ).toInt()
        }

        rootView = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(Color.parseColor("#181A1F"))
            setPadding(dp(4), dp(6), dp(4), dp(8))
        }

        // Top preedit + status line
        preeditView = TextView(this).apply {
            setTextColor(Color.parseColor("#E5E7EB"))
            textSize = 14f
            setPadding(dp(8), dp(2), dp(8), dp(4))
            text = "榫卯 AI"
        }
        rootView.addView(preeditView)

        // Scrollable Candidate Bar
        val scroll = HorizontalScrollView(this).apply {
            isHorizontalScrollBarEnabled = false
        }
        candidateBar = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setPadding(dp(4), dp(2), dp(4), dp(6))
        }
        scroll.addView(candidateBar)
        rootView.addView(scroll, LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, dp(42)
        ))

        // QWERTY rows
        val rows = listOf(
            listOf("q", "w", "e", "r", "t", "y", "u", "i", "o", "p"),
            listOf("a", "s", "d", "f", "g", "h", "j", "k", "l"),
            listOf("SHIFT", "z", "x", "c", "v", "b", "n", "m", "DEL")
        )
        for ((rIdx, row) in rows.withIndex()) {
            val rowLayout = LinearLayout(this).apply {
                orientation = LinearLayout.HORIZONTAL
                gravity = Gravity.CENTER
            }
            if (rIdx == 1) {
                rowLayout.setPadding(dp(14), 0, dp(14), 0)
            }
            for (k in row) {
                val btn = makeKeyButton(k, dp)
                val weight = if (k == "SHIFT" || k == "DEL") 1.4f else 1.0f
                val lp = LinearLayout.LayoutParams(0, dp(46), weight).apply {
                    setMargins(dp(2), dp(3), dp(2), dp(3))
                }
                rowLayout.addView(btn, lp)
            }
            rootView.addView(rowLayout)
        }

        // Bottom control row
        val bottom = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER
        }
        modeBtn = makeKeyButton("中/EN", dp)
        bottom.addView(modeBtn, LinearLayout.LayoutParams(0, dp(46), 1.4f).apply {
            setMargins(dp(2), dp(3), dp(2), dp(3))
        })
        bottom.addView(makeKeyButton("Tab", dp), LinearLayout.LayoutParams(0, dp(46), 1.2f).apply {
            setMargins(dp(2), dp(3), dp(2), dp(3))
        })
        bottom.addView(makeKeyButton(",", dp), LinearLayout.LayoutParams(0, dp(46), 0.9f).apply {
            setMargins(dp(2), dp(3), dp(2), dp(3))
        })
        bottom.addView(makeKeyButton("SPACE", dp), LinearLayout.LayoutParams(0, dp(46), 3.4f).apply {
            setMargins(dp(2), dp(3), dp(2), dp(3))
        })
        bottom.addView(makeKeyButton(".", dp), LinearLayout.LayoutParams(0, dp(46), 0.9f).apply {
            setMargins(dp(2), dp(3), dp(2), dp(3))
        })
        bottom.addView(makeKeyButton("ENTER", dp), LinearLayout.LayoutParams(0, dp(46), 1.6f).apply {
            setMargins(dp(2), dp(3), dp(2), dp(3))
        })
        rootView.addView(bottom)

        return rootView
    }

    private fun makeKeyButton(label: String, dp: (Int) -> Int): Button {
        val isFunc = label in setOf("SHIFT", "DEL", "中/EN", "Tab", "ENTER")
        return Button(this).apply {
            text = when (label) {
                "SHIFT" -> "⇧"
                "DEL" -> "⌫"
                "SPACE" -> "空格"
                "ENTER" -> "↵"
                else -> label
            }
            isAllCaps = false
            textSize = if (isFunc) 14f else 17f
            setTextColor(Color.WHITE)
            setBackgroundColor(
                Color.parseColor(if (isFunc) "#2B2F3A" else "#383D4A")
            )
            setPadding(0, 0, 0, 0)
            setOnClickListener { onKeyPressed(label) }
        }
    }

    private fun onKeyPressed(key: String) {
        if (!initialized) return
        val ic = currentInputConnection ?: return

        when (key) {
            "SHIFT" -> {
                isShift = !isShift
            }
            "DEL" -> {
                val json = SunmaoNative.handleBackspace()
                val raw = JSONObject(json).optString("rawInput", "")
                if (raw.isEmpty()) {
                    ic.deleteSurroundingText(1, 0)
                }
                refreshFromSnapshot(json)
            }
            "中/EN" -> {
                val json = SunmaoNative.toggleMode()
                refreshFromSnapshot(json)
            }
            "Tab" -> {
                val json = SunmaoNative.handleTab(isShift)
                refreshFromSnapshot(json)
            }
            "SPACE" -> {
                val snap = JSONObject(SunmaoNative.snapshot())
                if (snap.optString("rawInput", "").isNotEmpty()) {
                    val json = SunmaoNative.handleSpace()
                    val obj = JSONObject(json)
                    val committed = obj.optString("committed", "")
                    if (committed.isNotEmpty()) {
                        ic.commitText(committed, 1)
                    }
                    refreshFromSnapshot(json)
                } else {
                    ic.commitText(" ", 1)
                }
            }
            "ENTER" -> {
                val snap = JSONObject(SunmaoNative.snapshot())
                if (snap.optString("rawInput", "").isNotEmpty()) {
                    val json = SunmaoNative.handleEnter()
                    val obj = JSONObject(json)
                    val committed = obj.optString("committed", "")
                    if (committed.isNotEmpty()) {
                        ic.commitText(committed, 1)
                    }
                    refreshFromSnapshot(json)
                } else {
                    sendDefaultEditorAction(true)
                }
            }
            ",", "." -> {
                val snap = JSONObject(SunmaoNative.snapshot())
                val mode = snap.optInt("mode", 0)
                if (snap.optString("rawInput", "").isNotEmpty()) {
                    val obj = JSONObject(SunmaoNative.handleSpace())
                    val committed = obj.optString("committed", "")
                    if (committed.isNotEmpty()) ic.commitText(committed, 1)
                }
                val punc = if (mode == 0) (if (key == ",") "，" else "。") else key
                ic.commitText(punc, 1)
                refreshFromSnapshot(SunmaoNative.snapshot())
            }
            else -> {
                val ch = if (isShift) key[0].uppercaseChar() else key[0]
                isShift = false
                val json = SunmaoNative.handleChar(ch)
                refreshFromSnapshot(json)
            }
        }
    }

    private fun refreshFromSnapshot(jsonStr: String) {
        if (!::preeditView.isInitialized || jsonStr.isEmpty() || jsonStr == "{}") return
        val obj = JSONObject(jsonStr)
        val mode = obj.optInt("mode", 0)
        val raw = obj.optString("rawInput", "")
        val focus = obj.optInt("focusBlock", -1)
        val lmReady = obj.optBoolean("lmReady", false)
        val enReady = obj.optBoolean("enLmReady", false)
        val lat = obj.optDouble("latencyMs", 0.0)

        modeBtn.text = if (mode == 1) "EN-AI" else "中-AI"

        val blocks = obj.optJSONArray("blocks")
        val ssb = SpannableStringBuilder()
        if (raw.isEmpty()) {
            val status = if (mode == 1) {
                if (enReady) "EN GPT-2 就绪" else "英文模型未加载"
            } else {
                if (lmReady) "中文 GPT-2 就绪" else "中文模型未加载"
            }
            ssb.append("榫卯 · $status")
            currentInputConnection?.setComposingText("", 1)
        } else {
            ssb.append("$raw  →  ")
            if (mode == 0 && blocks != null && blocks.length() > 0) {
                val sentenceSb = StringBuilder()
                for (i in 0 until blocks.length()) {
                    val b = blocks.getJSONObject(i)
                    val txt = b.optString("text", "")
                    sentenceSb.append(txt)
                    val start = ssb.length
                    ssb.append(txt)
                    val end = ssb.length
                    if (i == focus) {
                        ssb.setSpan(BackgroundColorSpan(Color.parseColor("#3B82F6")), start, end, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE)
                        ssb.setSpan(ForegroundColorSpan(Color.WHITE), start, end, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE)
                    } else if (b.optBoolean("uncertain", false)) {
                        ssb.setSpan(ForegroundColorSpan(Color.parseColor("#F59E0B")), start, end, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE)
                    }
                    if (i + 1 < blocks.length()) ssb.append(" ")
                }
                currentInputConnection?.setComposingText(sentenceSb.toString(), 1)
            } else {
                val sent = obj.optString("sentence", raw)
                ssb.append(sent)
                currentInputConnection?.setComposingText(sent, 1)
            }
            if (lat > 0.0) {
                ssb.append("  (${String.format("%.1f", lat)}ms)")
            }
        }
        preeditView.text = ssb

        // Candidate chips
        candidateBar.removeAllViews()
        val cands = obj.optJSONArray("candidates") ?: return
        val dp = { v: Int ->
            TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP, v.toFloat(), resources.displayMetrics
            ).toInt()
        }
        for (i in 0 until cands.length()) {
            val c = cands.getJSONObject(i)
            val txt = c.optString("text", "")
            val cmt = c.optString("comment", "")
            val chip = TextView(this).apply {
                text = if (cmt.isNotEmpty()) "$txt [$cmt]" else txt
                setTextColor(if (i == 0) Color.parseColor("#93C5FD") else Color.WHITE)
                setTypeface(null, if (i == 0) Typeface.BOLD else Typeface.NORMAL)
                textSize = 15f
                setBackgroundColor(Color.parseColor("#262A34"))
                setPadding(dp(12), dp(6), dp(12), dp(6))
                setOnClickListener {
                    val resJson = SunmaoNative.pickCandidate(i)
                    val resObj = JSONObject(resJson)
                    val committed = resObj.optString("committed", "")
                    if (committed.isNotEmpty()) {
                        currentInputConnection?.commitText(committed, 1)
                    }
                    refreshFromSnapshot(resJson)
                }
            }
            val lp = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply {
                setMargins(dp(3), 0, dp(3), 0)
            }
            candidateBar.addView(chip, lp)
        }
    }

    override fun onStartInput(attribute: EditorInfo?, restarting: Boolean) {
        super.onStartInput(attribute, restarting)
        if (initialized) {
            SunmaoNative.reset()
            mainHandler.post { refreshFromSnapshot(SunmaoNative.snapshot()) }
        }
    }
}
