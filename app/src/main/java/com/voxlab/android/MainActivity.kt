package com.voxlab.android

import android.media.MediaPlayer
import android.net.Uri
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.util.Locale
import kotlin.math.round

private val lime = Color(0xFFD8FB8A)
private val ink = Color(0xFF131713)
private val panel = Color(0xFF222923)
private val muted = Color(0xFFB8C5B7)

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        val schema = assets.open("schema.json").bufferedReader().use { Schema(JSONObject(it.readText())) }
        setContent {
            MaterialTheme(colorScheme = darkColorScheme(
                primary = lime, onPrimary = ink, background = ink,
                surface = panel, onSurface = Color(0xFFF0F4E9),
                surfaceVariant = Color(0xFF303A30), onSurfaceVariant = muted,
                secondaryContainer = Color(0xFF34442B), onSecondaryContainer = lime,
            )) {
                LabScreen(schema)
            }
        }
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun LabScreen(schema: Schema) {
    val context = LocalContext.current
    val storage = remember { context.getSharedPreferences("vox-lab", 0) }
    val scope = rememberCoroutineScope()
    val snackbar = remember { SnackbarHostState() }
    var preset by remember {
        mutableStateOf(runCatching { schema.parse(JSONObject(storage.getString("draft", null)!!)) }
            .getOrElse { schema.fresh() })
    }
    var saved by remember {
        mutableStateOf(runCatching { JSONArray(storage.getString("presets", "[]")).objects().map(schema::parse) }
            .getOrDefault(emptyList()))
    }
    var audio by remember { mutableStateOf<Rendered?>(null) }
    var renderedPreset by remember { mutableStateOf<Preset?>(null) }
    var busy by remember { mutableStateOf(false) }
    var section by remember { mutableIntStateOf(0) }
    var showPresets by remember { mutableStateOf(false) }
    var pendingExport by remember { mutableStateOf<Preset?>(null) }
    var player by remember { mutableStateOf<MediaPlayer?>(null) }
    var playing by remember { mutableStateOf<String?>(null) }
    var editingPhones by remember { mutableStateOf<List<String>?>(null) }

    fun message(text: String) { scope.launch { snackbar.showSnackbar(text) } }

    fun stop() {
        player?.release()
        player = null
        playing = null
    }

    DisposableEffect(Unit) { onDispose { player?.release() } }
    LaunchedEffect(preset) { storage.edit().putString("draft", preset.json().toString()).apply() }

    fun play(label: String, data: ByteArray) {
        val seek = if (playing == label) {
            stop()
            return
        } else player?.currentPosition ?: 0
        stop()
        var next: MediaPlayer? = null
        try {
            val file = File(context.cacheDir, "preview.wav")
            file.writeBytes(data)
            val preview = MediaPlayer().also { next = it }.apply {
                setDataSource(file.path)
                prepare()
                if (seek in 1 until duration) seekTo(seek)
                setOnCompletionListener { if (player === it) stop() }
                setOnErrorListener { failed, _, _ ->
                    if (player === failed) stop()
                    message("Could not play the preview.")
                    true
                }
            }
            player = preview
            playing = label
            preview.start()
        } catch (error: Exception) {
            if (player === next) stop() else next?.release()
            message(error.message ?: "Could not play the preview.")
        }
    }

    val importPreset = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri: Uri? ->
        if (uri != null) scope.launch {
            try {
                val imported = withContext(Dispatchers.IO) {
                    val bytes = context.contentResolver.openInputStream(uri)?.use { stream ->
                        val output = java.io.ByteArrayOutputStream()
                        val buffer = ByteArray(4096)
                        while (true) {
                            val count = stream.read(buffer)
                            if (count < 0) break
                            require(output.size() + count <= 1024 * 1024) { "Preset file is too large." }
                            output.write(buffer, 0, count)
                        }
                        output.toByteArray()
                    } ?: error("Could not open preset.")
                    schema.parse(JSONObject(bytes.toString(Charsets.UTF_8)))
                }
                preset = imported
                showPresets = false
                message("Preset imported.")
            } catch (error: CancellationException) {
                throw error
            } catch (error: Exception) {
                message(error.message ?: "Could not import preset.")
            }
        }
    }
    val exportPreset = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("application/json")) { uri ->
        val snapshot = pendingExport
        pendingExport = null
        if (uri != null && snapshot != null) scope.launch {
            try {
                withContext(Dispatchers.IO) {
                    val output = context.contentResolver.openOutputStream(uri) ?: error("Could not open destination.")
                    output.bufferedWriter().use { it.write(snapshot.json().toString(2) + "\n") }
                }
                message("Preset exported.")
            } catch (error: CancellationException) {
                throw error
            } catch (error: Exception) {
                message(error.message ?: "Could not export preset.")
            }
        }
    }

    editingPhones?.let { phones ->
        var index by remember(phones) { mutableIntStateOf(0) }
        val selection = index.toString()
        val overrides = preset.phones[selection].orEmpty()
        AlertDialog(
            onDismissRequest = { editingPhones = null },
            title = { Text("Phoneme controls") },
            text = {
                Column(Modifier.verticalScroll(rememberScrollState())) {
                    Picker("Phoneme ${index + 1} · ${phones[index]}",
                        phones.indices.associateWith { "${it + 1} · ${phones[it]}" }) { index = it }
                    ControlsEditor(schema.phone, preset.controls + overrides, schema, preset) { key, value ->
                        val values = overrides + (key to value)
                        preset = preset.copy(phones = preset.phones + (selection to values))
                    }
                    TextButton(onClick = {
                        preset = preset.copy(phones = preset.phones - selection)
                    }, enabled = overrides.isNotEmpty()) { Text("Reset phoneme") }
                }
            },
            confirmButton = { TextButton(onClick = { editingPhones = null }) { Text("Done") } },
        )
    }

    if (showPresets) {
        AlertDialog(
            onDismissRequest = { showPresets = false },
            title = { Text("Presets") },
            text = {
                Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    OutlinedTextField(
                        value = preset.name, onValueChange = { preset = preset.copy(name = it.take(80)) },
                        label = { Text("Preset name") }, singleLine = true,
                    )
                    FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        Button(onClick = {
                            val snapshot = preset.copy(name = preset.name.trim())
                            saved = (saved.filterNot { it.name == snapshot.name } + snapshot).sortedBy { it.name }
                            storage.edit().putString("presets", JSONArray(saved.map { it.json() }).toString()).apply()
                            preset = snapshot
                            message("Preset saved.")
                        }, enabled = preset.name.isNotBlank()) { Text("Save") }
                        OutlinedButton(onClick = { importPreset.launch(arrayOf("application/json", "text/plain", "application/octet-stream")) }) {
                            Text("Import")
                        }
                        OutlinedButton(onClick = {
                            pendingExport = preset.copy(name = preset.name.trim())
                            val file = preset.name.trim().replace(Regex("[^\\p{L}\\p{N}._-]+"), "-").ifBlank { "voice-preset" }
                            exportPreset.launch("$file.json")
                        }) { Text("Export") }
                    }
                    saved.forEach { item ->
                        ListItem(
                            headlineContent = { Text(item.name) },
                            supportingContent = { Text(engines.getValue(item.engine)) },
                            trailingContent = {
                                TextButton(onClick = {
                                    preset = item
                                    showPresets = false
                                }) { Text("Open") }
                            },
                        )
                    }
                }
            },
            confirmButton = { TextButton(onClick = { showPresets = false }) { Text("Done") } },
        )
    }

    Scaffold(
        snackbarHost = { SnackbarHost(snackbar) },
        topBar = {
            Column {
                TopAppBar(
                    title = { Text("VOX LAB", fontWeight = FontWeight.Black) },
                    actions = { TextButton(onClick = { showPresets = true }) { Text("Presets") } },
                    colors = TopAppBarDefaults.topAppBarColors(containerColor = ink),
                )
                PrimaryTabRow(selectedTabIndex = section, containerColor = ink) {
                    Tab(selected = section == 0, onClick = { section = 0 }, text = { Text("Voice") })
                    Tab(selected = section == 1, onClick = { section = 1 }, text = { Text("Effects") })
                }
            }
        },
        bottomBar = {
            Surface(color = panel, tonalElevation = 4.dp) {
                Column(Modifier.navigationBarsPadding().padding(horizontal = 16.dp, vertical = 10.dp)) {
                    val current = renderedPreset?.copy(name = "") == preset.copy(name = "")
                    if (busy) LinearProgressIndicator(Modifier.fillMaxWidth())
                    else if (audio != null && !current)
                        Text("Playing the last render", style = MaterialTheme.typography.labelMedium, color = muted)
                    Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        OutlinedButton(
                            onClick = { audio?.let { play("Dry", it.dry) } }, enabled = audio != null,
                            modifier = Modifier.weight(1f),
                        ) { Text(if (playing == "Dry") "Stop" else "Dry") }
                        OutlinedButton(
                            onClick = { audio?.let { play("Wet", it.wet) } }, enabled = audio != null,
                            modifier = Modifier.weight(1f),
                        ) { Text(if (playing == "Wet") "Stop" else "Wet") }
                        Button(
                            modifier = Modifier.weight(1.45f),
                            enabled = !busy && preset.text.isNotBlank(),
                            onClick = {
                                val snapshot = preset
                                busy = true
                                scope.launch {
                                    try {
                                        val result = withContext(Dispatchers.Default) { render(context, schema, snapshot) }
                                        stop()
                                        audio = result
                                        renderedPreset = snapshot
                                    } catch (error: CancellationException) {
                                        throw error
                                    } catch (error: Exception) {
                                        message(error.message ?: "Render failed.")
                                    } finally { busy = false }
                                }
                            },
                        ) { Text(if (busy) "Rendering" else "Render") }
                    }
                }
            }
        },
    ) { insets ->
        val voiceScroll = rememberScrollState()
        val effectsScroll = rememberScrollState()
        Column(
            Modifier.fillMaxSize().padding(insets).imePadding().verticalScroll(if (section == 0) voiceScroll else effectsScroll)
                .padding(horizontal = 16.dp, vertical = 12.dp),
            verticalArrangement = Arrangement.spacedBy(14.dp),
        ) {
            if (section == 0) {
                Panel(preset.name.ifBlank { "Phrase" }) {
                    val limit = if (preset.engine == "pico") 127 else 511
                    val count = preset.text.toByteArray().size
                    OutlinedTextField(
                        value = preset.text,
                        onValueChange = { preset = preset.copy(text = it.take(511), phones = emptyMap()) },
                        modifier = Modifier.fillMaxWidth(), minLines = 2, maxLines = 5,
                        isError = count > limit,
                        supportingText = { Text("$count / $limit UTF-8 bytes") },
                    )
                }
                Panel("Voice engine") {
                    FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        engines.forEach { (engine, name) ->
                            FilterChip(
                                selected = preset.engine == engine,
                                onClick = {
                                    if (preset.engine != engine) {
                                        preset = schema.fresh(engine, preset.text).copy(name = preset.name, stages = preset.stages)
                                    }
                                }, label = { Text(name) },
                            )
                        }
                    }
                    if (usesRhythm(preset.engine)) {
                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            listOf("free", "rhythm").forEach { mode ->
                                FilterChip(selected = preset.mode == mode, onClick = {
                                    if (preset.mode != mode) {
                                        val allowed = schema.choices("modifier", preset.engine, mode)
                                        val modifier = (preset.controls["modifier"] as? Number)?.toInt()
                                        val controls = if (modifier in allowed) preset.controls else preset.controls + ("modifier" to 0)
                                        preset = preset.copy(mode = mode, controls = controls, phones = emptyMap())
                                    }
                                }, label = { Text(mode.replaceFirstChar(Char::uppercase)) })
                            }
                        }
                    }
                    if (preset.engine == "formant") {
                        Picker("Timbre", schema.formantPresets.mapValues { it.key.substringAfter(' ') }) { name ->
                            preset = preset.copy(controls = preset.controls + schema.formantPresets.getValue(name))
                        }
                    }
                    key(preset.engine) {
                        val fields = schema.engineFields.getValue(preset.engine)
                        val primary = setOf("pitch_hz", "pitch_percent", "rate_percent", "unit_pitch_hz", "speed",
                            "mouthScale", "throatScale", "spectralTilt", "voicing")
                        ControlsEditor(fields.filter { it.key in primary }, preset.controls, schema, preset) { key, value ->
                            preset = preset.copy(controls = preset.controls + (key to value))
                        }
                        Expandable("More voice controls") {
                            ControlsEditor(fields.filterNot { it.key in primary }, preset.controls, schema, preset) { key, value ->
                                preset = preset.copy(controls = preset.controls + (key to value))
                            }
                        }
                        if (preset.mode == "rhythm") Expandable("Rhythm settings") {
                            ControlsEditor(schema.rhythm, preset.rhythm, schema, preset) { key, value ->
                                preset = preset.copy(rhythm = preset.rhythm + (key to value))
                            }
                        }
                        if (usesRhythm(preset.engine)) {
                            TextButton(enabled = !busy && preset.text.isNotBlank(), onClick = {
                                val snapshot = preset
                                scope.launch {
                                    try {
                                        val phones = withContext(Dispatchers.Default) {
                                            NativeAudio.phones(snapshot.text.toByteArray(), snapshot.mode == "rhythm")
                                                .toString(Charsets.UTF_8).lines().filter(String::isNotBlank)
                                        }
                                        if (phones.isEmpty()) message("No phonemes found.")
                                        else if (preset.text == snapshot.text && preset.engine == snapshot.engine &&
                                            preset.mode == snapshot.mode) editingPhones = phones.take(256)
                                    } catch (error: CancellationException) {
                                        throw error
                                    } catch (error: Exception) {
                                        message(error.message ?: "Could not analyze the phrase.")
                                    }
                                }
                            }) { Text("Phonemes · ${preset.phones.size} edited") }
                        }
                    }
                }
            } else Panel("Effect chain") {
                if (preset.stages.isEmpty()) Text("Dry signal", color = muted)
                preset.stages.forEachIndexed { index, stage ->
                    key(index, stage.effect) {
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            Text(effects.getValue(stage.effect), Modifier.weight(1f), fontWeight = FontWeight.SemiBold)
                            Switch(checked = stage.enabled, onCheckedChange = { enabled ->
                                preset = preset.copy(stages = preset.stages.toMutableList().apply { set(index, stage.copy(enabled = enabled)) })
                            }, modifier = Modifier.padding(start = 8.dp))
                        }
                        Expandable("Stage settings") {
                            ControlsEditor(schema.effectFields.getValue(stage.effect), stage.controls, schema, preset) { key, value ->
                                val updated = stage.copy(controls = stage.controls + (key to value))
                                preset = preset.copy(stages = preset.stages.toMutableList().apply { set(index, updated) })
                            }
                            FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                                TextButton(enabled = index > 0, onClick = {
                                    preset = preset.copy(stages = preset.stages.toMutableList().apply { add(index - 1, removeAt(index)) })
                                }) { Text("Move up") }
                                TextButton(enabled = index < preset.stages.lastIndex, onClick = {
                                    preset = preset.copy(stages = preset.stages.toMutableList().apply { add(index + 1, removeAt(index)) })
                                }) { Text("Move down") }
                                TextButton(onClick = {
                                    preset = preset.copy(stages = preset.stages.toMutableList().apply { removeAt(index) })
                                }) { Text("Remove") }
                            }
                        }
                        HorizontalDivider(Modifier.padding(vertical = 4.dp))
                    }
                }
                Picker("Add effect", effects) { effect ->
                    preset = preset.copy(stages = preset.stages + Stage(effect, schema.defaults(schema.effectFields.getValue(effect))))
                }
            }
        }
    }
}

@Composable
private fun Panel(title: String, content: @Composable ColumnScope.() -> Unit) {
    Card(colors = CardDefaults.cardColors(containerColor = panel), modifier = Modifier.fillMaxWidth()) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
            Text(title, style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.Bold)
            content()
        }
    }
}

@Composable
private fun Expandable(title: String, content: @Composable () -> Unit) {
    var expanded by remember { mutableStateOf(false) }
    TextButton(onClick = { expanded = !expanded }) { Text(if (expanded) "−  $title" else "+  $title") }
    if (expanded) content()
}

@Composable
private fun <T> Picker(label: String, options: Map<T, String>, selected: (T) -> Unit) {
    var open by remember { mutableStateOf(false) }
    Box {
        OutlinedButton(onClick = { open = true }) { Text(label) }
        DropdownMenu(expanded = open, onDismissRequest = { open = false }) {
            options.forEach { (value, name) ->
                DropdownMenuItem(text = { Text(name) }, onClick = { open = false; selected(value) })
            }
        }
    }
}

@Composable
private fun ControlsEditor(
    fields: List<Field>, values: Controls, schema: Schema, preset: Preset, change: (String, Any) -> Unit,
) {
    fields.forEach { field ->
        key(field.key) {
            val value = values.getValue(field.key)
            val choices = schema.choices(field.key, preset.engine, preset.mode)
            when {
                value is Boolean -> Row(verticalAlignment = Alignment.CenterVertically) {
                    Text(field.label, Modifier.weight(1f))
                    Switch(value, onCheckedChange = { change(field.key, it) })
                }
                choices.isNotEmpty() -> Picker("${field.label}: ${choices[(value as Number).toInt()] ?: value}", choices) {
                    change(field.key, it)
                }
                value is Number -> {
                    Row {
                        Text(field.label, Modifier.weight(1f))
                        Text(String.format(Locale.ROOT, "%.3f", value.toDouble()).trimEnd('0').trimEnd('.'), color = lime)
                    }
                    Slider(
                        value = value.toFloat(),
                        onValueChange = {
                            val tick = round((it - field.min) / field.step)
                            val snapped = (field.min + tick * field.step).coerceIn(field.min, field.max)
                            val display = round(snapped * 1_000_000) / 1_000_000
                            change(field.key, if (field.integral) display.toInt() else display)
                        },
                        valueRange = field.min.toFloat()..field.max.toFloat(),
                    )
                }
            }
        }
    }
}
