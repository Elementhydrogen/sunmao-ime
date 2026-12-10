package com.sunmao.ime

import android.content.Intent
import android.graphics.Color
import android.os.Bundle
import android.provider.Settings
import android.view.inputmethod.InputMethodManager
import android.widget.ArrayAdapter
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.Spinner
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity
import java.io.File
import java.util.concurrent.Executors

class MainActivity : AppCompatActivity() {
    private val exec = Executors.newSingleThreadExecutor()
    private lateinit var statusView: TextView
    private lateinit var extractBtn: Button

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        val pad = (16 * resources.displayMetrics.density).toInt()
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(pad, pad, pad, pad)
        }

        val title = TextView(this).apply {
            text = "榫卯输入法 (Android 双模型离线版)"
            textSize = 20f
            setPadding(0, 0, 0, pad / 2)
        }
        root.addView(title)

        statusView = TextView(this).apply {
            textSize = 14f
            setPadding(0, 0, 0, pad)
        }
        root.addView(statusView)

        extractBtn = Button(this).apply {
            text = "验证 / 释放内置模型"
            setOnClickListener { extractModels() }
        }
        root.addView(extractBtn)

        val schemeLabel = TextView(this).apply {
            text = "拼音方案："
            setPadding(0, pad, 0, 4)
        }
        root.addView(schemeLabel)

        val schemes = arrayOf("全拼", "自然码双拼", "小鹤双拼", "微软双拼", "搜狗双拼")
        val prefs = getSharedPreferences("sunmao_prefs", MODE_PRIVATE)
        val spinner = Spinner(this).apply {
            adapter = ArrayAdapter(this@MainActivity, android.R.layout.simple_spinner_dropdown_item, schemes)
            setSelection(prefs.getInt("scheme", 0))
            onItemSelectedListener = object : android.widget.AdapterView.OnItemSelectedListener {
                override fun onItemSelected(parent: android.widget.AdapterView<*>?, v: android.view.View?, pos: Int, id: Long) {
                    prefs.edit().putInt("scheme", pos).apply()
                    SunmaoNative.setScheme(pos)
                }
                override fun onNothingSelected(parent: android.widget.AdapterView<*>?) {}
            }
        }
        root.addView(spinner)

        val enableBtn = Button(this).apply {
            text = "1. 打开系统输入法设置（启用 榫卯 AI）"
            setOnClickListener {
                startActivity(Intent(Settings.ACTION_INPUT_METHOD_SETTINGS))
            }
        }
        root.addView(enableBtn)

        val pickerBtn = Button(this).apply {
            text = "2. 切换当前输入法"
            setOnClickListener {
                val imm = getSystemService(INPUT_METHOD_SERVICE) as InputMethodManager
                imm.showInputMethodPicker()
            }
        }
        root.addView(pickerBtn)

        val testEdit = EditText(this).apply {
            hint = "在这里测试打字（点击左下角 中/EN 切换双模型）..."
            minLines = 3
            setBackgroundColor(Color.parseColor("#22252A"))
            setTextColor(Color.WHITE)
            setHintTextColor(Color.GRAY)
            setPadding(pad / 2, pad / 2, pad / 2, pad / 2)
        }
        root.addView(testEdit, LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT
        ).apply { topMargin = pad })

        setContentView(root)
        refreshStatus()
        if (!ModelManager.allReady(this)) {
            extractModels()
        }
    }

    private fun refreshStatus() {
        val dir = ModelManager.modelDir(this)
        val files = listOf("gpt2.gguf", "charmap.tsv", "gpt2-en.gguf")
        val sb = StringBuilder("已内置离线模型（开箱即用，无需联网）\n")
        for (f in files) {
            val file = File(dir, f)
            val ok = file.exists() && file.length() > 1024
            val sizeMb = if (file.exists()) String.format("%.1f MB", file.length() / 1048576.0) else "待释放"
            sb.append("• $f: ${if (ok) "已就绪" else "待释放"} ($sizeMb)\n")
        }
        statusView.text = sb.toString()
    }

    private fun extractModels() {
        extractBtn.isEnabled = false
        exec.execute {
            try {
                ModelManager.ensureModelsExtracted(this) { msg ->
                    runOnUiThread { statusView.text = msg }
                }
                runOnUiThread {
                    refreshStatus()
                    extractBtn.isEnabled = true
                }
            } catch (e: Exception) {
                runOnUiThread {
                    statusView.text = "释放失败: ${e.message}"
                    extractBtn.isEnabled = true
                }
            }
        }
    }
}
